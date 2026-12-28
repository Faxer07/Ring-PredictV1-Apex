#include "Odds.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

#include <nlohmann/json.hpp>

#include "DataModels.h"
#include "PoiPage.h"
#include "PoiStats.h"
#include "PredictionEngine.h"
#include "Reading.h"
#include "Session.h"
#include "Words.h"

namespace rp::web {

using nlohmann::json;
using words::say;

namespace {

// There is no data folder in a browser
const std::string kInSettings = ". Settings exports the file and imports it again.";

// ---- Small things on their way to the page

double tenth(double meters) { return std::round(meters * 10) / 10; }

json ringJson(const Session::Ring& r) { return {{"n", r.n}, {"x", r.x}, {"y", r.y}, {"example", r.example}}; }
json ringOrNull(const std::optional<Session::Ring>& r) { return r ? ringJson(*r) : json(); }

json barsJson(const std::vector<Session::Bar>& bars) {
    json out = json::array();
    for (const Session::Bar& b : bars) out.push_back({{"share", b.share}, {"percent", b.percent}, {"label", b.label}});
    return out;
}

// Outlines as [[x, y, x, y, ...], ...], to a tenth of a meter
json outlinesJson(const std::vector<std::vector<Point>>& loops) {
    json out = json::array();
    for (const std::vector<Point>& loop : loops) {
        json flat = json::array();
        for (const Point& p : loop) {
            flat.push_back(tenth(p.x));
            flat.push_back(tenth(p.y));
        }
        out.push_back(std::move(flat));
    }
    return out;
}

// "Energy Bank" -> as it is, "Beside Energy Bank" -> "beside Energy Bank", for the middle of a sentence
std::string within(const std::string& place) {
    return place.starts_with("Beside ") || place.starts_with("Between ") ? "b" + place.substr(1) : "at " + place;
}

// The shares without their sign: a voice says "percent"
std::string spokenPercent(const std::string& percent) { return percent.substr(0, percent.size() - 1) + " percent"; }

// ---- What does not change while the data stays the same

json mapJson(const DataSet& data, int index) {
    const MapInfo& m = data.maps[size_t(index)];
    const MapPage page = mapPage(data, index);
    json pois = json::array();
    for (const Poi& p : m.pois) {
        json outline = json::array();
        for (const Point& q : p.outline) {
            outline.push_back(q.x);
            outline.push_back(q.y);
        }
        pois.push_back({{"name", p.name}, {"x", p.x}, {"y", p.y}, {"outline", std::move(outline)}, {"area", p.area()}, {"placeholder", p.isPlaceholder()}});
    }
    json lines = json::array();
    for (const MapPage::Line& line : page.lines) lines.push_back({{"poi", line.poi}, {"name", line.name}, {"figure", line.figure}, {"fill", line.fill}});
    return {{"name", m.name}, {"words", Session::mapInWords(m.name)}, {"summary", page.summary},
            {"image", m.image}, {"background", m.background}, {"size", m.sizeMeters}, {"radii", m.ringRadii},
            {"view", {{"x", m.viewCenter.x}, {"y", m.viewCenter.y}, {"span", m.viewSpan}}},
            {"pull", {{"x", m.pullCenter.x}, {"y", m.pullCenter.y}}}, {"pois", std::move(pois)}, {"lines", std::move(lines)}};
}

json infoJson(const DataSet& data) {
    json maps = json::array();
    for (int i = 0; i < int(data.maps.size()); i++) maps.push_back(mapJson(data, i));
    json spots, slack;                                           // per ring: radius of a numbered spot, allowance for an inexact tap
    for (int n = 2; n <= 4; n++) {
        spots[std::to_string(n)] = stageTuning(n).spot;
        slack[std::to_string(n)] = stageTuning(n).tap;
    }
    return {{"maps", std::move(maps)}, {"spots", std::move(spots)}, {"slack", std::move(slack)}};
}

// ---- What follows from the rings

json oddsJson(const Session& s) {
    const Session::Results& r = s.results();
    const Prediction& p = s.prediction();
    json spots = json::array();
    for (const Session::SpotLine& spot : r.spots)
        spots.push_back({{"p", spot.p}, {"x", spot.x}, {"y", spot.y}, {"percent", spot.percent}, {"place", spot.location}, {"offset", spot.offset}, {"line", spot.line}});
    const char* kind = r.warning.empty() ? "" : r.hasPrediction ? "rare" : !s.clashText().empty() ? "clash" : "none";
    json out{{"has", r.hasPrediction}, {"ring", r.ring}, {"mapName", r.mapName}, {"warning", r.warning}, {"warningKind", kind},
             {"spots", std::move(spots)}, {"why", r.explanation}, {"basis", r.basis}, {"where", barsJson(r.histogram)},
             {"accuracyHeading", r.accuracyHeading}, {"accuracy", barsJson(r.accuracy)}, {"accuracyNote", r.accuracyNote},
             {"limit", p.limit}, {"most", json::array()}, {"half", json::array()}};
    if (p.hasOdds()) {
        out["most"] = outlinesJson(PredictionEngine::contour(p, p.level80));
        out["half"] = outlinesJson(PredictionEngine::contour(p, p.level50));
    }
    return out;
}

// "Ring 2, E-District. Energy Bank, 43 percent, 60 meters north-west of center. Then City Hall, 25 percent, and Resort, 15 percent."
std::string spoken(const Session& s) {
    const Session::Results& r = s.results();
    if (!r.hasPrediction || r.spots.empty() || !s.map()) return {};
    const auto place = [&](const Session::SpotLine& spot) { return placeName(*s.map(), spot.x, spot.y); };
    std::string offset = words::lower(r.spots[0].offset);        // "60 m north-west of center"
    if (const size_t m = offset.find(" m "); m != std::string::npos) offset.replace(m, 3, " meters ");
    std::string out = say("Ring %1, %2. %3, %4, %5.", r.ring, Session::mapInWords(r.mapName), place(r.spots[0]), spokenPercent(r.spots[0].percent), offset);
    if (r.spots.size() > 1) out += say(" Then %1, %2", place(r.spots[1]), spokenPercent(r.spots[1].percent));
    if (r.spots.size() > 2) out += say(", and %1, %2", place(r.spots[2]), spokenPercent(r.spots[2].percent));
    return r.spots.size() > 1 ? out + "." : out;
}

// "Ring 2 on E-District: 43% Energy Bank (60 m north-west of center), 25% City Hall, 15% Resort"
std::string shared(const Session& s) {
    const Session::Results& r = s.results();
    if (!r.hasPrediction || r.spots.empty() || !s.map()) return {};
    std::string out = say("Ring %1 on %2: ", r.ring, Session::mapInWords(r.mapName));
    for (size_t i = 0; i < r.spots.size(); i++) {
        const Session::SpotLine& spot = r.spots[i];
        out += (i ? ", " : "") + spot.percent + " " + placeName(*s.map(), spot.x, spot.y);
        if (!i) out += " (" + words::lower(spot.offset) + ")";
    }
    return out;
}

json viewJson(const Session& s) {
    json rings = json::array(), captions = json::array();
    for (int n = 2; n <= 4; n++) {
        if (const auto p = s.ring(n)) rings.push_back({{"n", n}, {"x", p->x}, {"y", p->y}});
        captions.push_back(s.ringCaption(n));
    }
    const Session::Ring f = s.focus();
    const std::string where = s.map() ? placeName(*s.map(), f.x, f.y) : std::string();
    return {{"map", s.mapIndex()}, {"stage", s.stage()}, {"rings", std::move(rings)}, {"focus", ringJson(f)}, {"parent", ringOrNull(s.parent())},
            {"adjustable", ringOrNull(s.adjustable())}, {"canUndo", s.canUndo()}, {"captions", std::move(captions)},
            {"far", s.instruction(false)}, {"near", s.instruction(true)},
            {"described", !s.map() ? "Map: none" : say("%1 map. %2%3.", s.mapName(), f.example ? "Example ring" : say("Ring %1", f.n), where.empty() ? "" : " " + within(where))},
            {"odds", oddsJson(s)}, {"spoken", spoken(s)}, {"shared", shared(s)}};
}

// ---- Rings kept while the page is closed

json savedJson(const Session::Snapshot& s) {
    json rings = json::object();
    for (const auto& [map, mine] : s.rings) {
        if (mine.empty()) continue;
        json& these = rings[map] = json::object();
        for (const auto& [n, p] : mine) these[std::to_string(n)] = {p.x, p.y};
    }
    return {{"map", s.map}, {"stage", s.stage}, {"rings", std::move(rings)}};
}

// What the browser kept may be from another version, or cut off: what does not fit the data is left out. Throws when it is
// no session at all.
Session::Snapshot snapshotFrom(const json& saved, const DataSet& data) {
    Session::Snapshot out;
    out.map = saved.at("map").get<std::string>();
    out.stage = saved.at("stage").get<int>();
    for (const auto& [map, mine] : saved.at("rings").get<std::map<std::string, std::map<std::string, std::array<double, 2>>>>()) {
        const int index = data.mapIndex(map);
        if (index < 0) continue;
        const double size = data.maps[size_t(index)].sizeMeters;
        for (const auto& [n, p] : mine) {
            if ((n != "2" && n != "3" && n != "4") || !std::isfinite(p[0]) || !std::isfinite(p[1])) continue;
            out.rings[map][n[0] - '0'] = {std::clamp(p[0], 0.0, size), std::clamp(p[1], 0.0, size)};
        }
    }
    return out;
}

// ---- A picture that has been read

Reading::Source sourceFrom(const std::string& name) {
    return name == "camera" ? Reading::Source::Camera : name == "screen" ? Reading::Source::Screen : Reading::Source::File;
}

Reading readingFrom(const json& said) {
    Reading r;
    r.source = sourceFrom(said.value("source", "file"));
    r.name = said.value("name", "");
    r.askedMap = said.value("asked", -1);
    r.mapIndex = said.value("map", -1);
    r.strength = said.value("strength", 0.0);
    r.hidden = said.value("hidden", 0.0);
    for (const json& ring : said.value("rings", json::array())) {
        const std::string kind = ring.value("kind", "next");
        r.rings.push_back({kind == "closed" ? RingKind::Closed : kind == "revealed" ? RingKind::Revealed : RingKind::Next,
                           ring.at("n").get<int>(), ring.at("u").get<double>(), ring.at("v").get<double>(), ring.value("r", 0.0), ring.value("score", 0.0)});
    }
    return r;
}

json figureJson(const PoiPage::Figure& f) { return {{"figure", f.figure}, {"caption", f.caption}, {"lines", f.lines}, {"placeholder", f.placeholder}}; }

} // namespace

// ---- The engine
//
// The way of a reading is the one of the Windows program (CaptureFlow.cpp): it is put on the map at once and waits for a yes.
// DISCARD brings back what was there before. Naming another map has the picture read again as that one.

struct Odds::Impl {
    std::shared_ptr<const DataSet> data;
    std::unique_ptr<Session> session, preview;                   // the player's, and one for the picture on a location's page

    struct Waiting {
        Reading reading;
        Session::Snapshot before;
        int wanted = -1;                                         // the map the picture is being compared with again
        bool busy = false;                                       // the reader has it
    };
    std::optional<Waiting> waiting;

    json status(const std::string& text, const char* kind) const { return {{"text", text}, {"kind", kind}}; }

    json view() const {
        json out = viewJson(*session);
        out["card"] = json();
        if (!waiting) return out;
        const Reading& r = waiting->reading;
        const int ring = r.newestRing();
        const std::optional<Confidence> sure = r.ringSure();
        json rings = json::array();
        for (const DetectedRing& d : r.rings) rings.push_back({{"n", d.n + r.shift}, {"u", d.u}, {"v", d.v}, {"r", d.r}});
        out["card"] = {{"title", r.title()}, {"map", waiting->wanted >= 0 ? waiting->wanted : r.map()}, {"ring", ring}, {"mapNote", r.mapNote(*data)},
                       {"mapSure", r.found() ? confidenceWord(mapConfidence(r.strength)) : "none"},
                       {"ringNote", r.ringNote()}, {"ringSure", sure ? confidenceWord(*sure) : "none"},
                       {"rings", std::move(rings)}, {"busy", waiting->busy}};
        return out;
    }

    // Puts the reading into the session: the map, and every ring from Ring 2 on, numbered as the user corrected them
    void apply() {
        const Reading& r = waiting->reading;
        if (r.found()) session->applyDetectedRings(r.mapIndex, r.placed(*data));
        else if (r.askedMap >= 0) session->setMap(r.askedMap);
    }

    // ---- The requests

    json setData(const json& in) {
        const auto texts = in.at("texts").get<std::array<std::string, 3>>();
        data = std::make_shared<const DataSet>(parseDataSet(texts[0], texts[1], texts[2]));
        waiting.reset();
        preview.reset();
        if (session) session->setData(data);
        else session = std::make_unique<Session>(data);
        return {{"info", infoJson(*data)}, {"view", view()}};
    }

    json setMap(const json& in) {
        const int index = in.at("index").get<int>();
        session->setMap(index);                                  // the page shows the map that was named, at once
        json out;
        if (waiting && index >= 0 && index < int(data->maps.size())) {
            // while a reading waits, the map chosen on the page says which map the picture shows
            const int now = waiting->wanted >= 0 ? waiting->wanted : waiting->reading.map();
            if (index != now) {
                waiting->wanted = index;
                out["status"] = status(readingAgainAs(*data, index), "busy");
                if (!waiting->busy) out["readAs"] = index;       // else asked for when the comparison that runs is back
                waiting->busy = true;
            }
        }
        out["view"] = view();
        return out;
    }

    json read(const json& in) {
        const Reading r = readingFrom(in);
        json out;
        if (r.askedMap >= 0) {                                   // the same picture again, as the map the user named
            if (waiting && waiting->busy) {
                waiting->busy = false;
                if (waiting->wanted >= 0 && waiting->wanted != r.askedMap) {               // the user has picked another since
                    waiting->busy = true;
                    out["readAs"] = waiting->wanted;
                    out["status"] = status(readingAgainAs(*data, waiting->wanted), "busy");
                } else {
                    waiting->wanted = -1;
                    waiting->reading = r;
                    session->restore(waiting->before);
                    apply();
                    out["status"] = status(r.readAgain(*data), r.found() ? "good" : "bad");
                }
            }
        } else if (!in.value("opened", true)) {
            out["status"] = status(r.notOpened(), "bad");
        } else if (!r.found() || r.mapIndex >= int(data->maps.size())) {
            out["status"] = status(r.noMap(), "bad");
        } else {
            // a map. A reading that was still waiting stands as it is; this one can be discarded back to it.
            waiting = Waiting{r, session->snapshot(), -1, false};
            apply();
            out["status"] = status(r.summary(*data), r.newestRing() && !r.partHidden() ? "good" : r.onlyRing1() ? "info" : "warn");
        }
        out["view"] = view();
        return out;
    }

    json renumber(const json& in) {
        const int ring = in.at("ring").get<int>();
        json out;
        if (waiting && waiting->reading.newestRing() && ring >= 2 && ring <= 4 && ring != waiting->reading.newestRing()) {
            waiting->reading.renumber(ring);
            session->restore(waiting->before);
            apply();
            out["status"] = status(waiting->reading.renumbered(), "good");
        }
        out["view"] = view();
        return out;
    }

    json finish(bool keep) {
        json out;
        if (waiting) {
            const Waiting done = std::move(*waiting);
            waiting.reset();
            if (!keep) session->restore(done.before);
            out["status"] = keep ? status(done.reading.confirmed(*data), "good") : status(kDiscarded, "info");
        }
        out["view"] = view();
        return out;
    }

    json newGame() {
        json out;
        session->newGame();
        if (waiting) {                                           // the reading belongs to the game that is over
            waiting.reset();
            out["status"] = status("", "info");
        }
        out["view"] = view();
        return out;
    }

    json location(const json& in) {
        const int map = in.at("map").get<int>(), poi = in.at("poi").get<int>();
        const PoiPage p = poiPage(*data, map, poi, kInSettings);
        json out{{"exists", p.exists}, {"map", map}, {"poi", poi}, {"title", p.title}, {"view", json()}};
        if (!p.exists) return {{"page", std::move(out)}};
        const MapInfo& m = data->maps[size_t(map)];
        const Poi& place = m.pois[size_t(poi)];
        json zones{{"lead", p.zonesLead}, {"missing", p.zonesMissing}, {"note", ""}};
        if (!place.isPlaceholder()) {
            if (!preview) preview = std::make_unique<Session>(data);
            preview->setMap(map);
            preview->newGame();
            preview->placeRing(2, place.x, place.y);
            out["view"] = viewJson(*preview);
            const Session::Results& r = preview->results();
            out["about"] = say("The white circle is Ring 2, centered on %1.", place.name) + (r.hasPrediction ? " The numbers mark the likeliest spots." : "");
            if (r.hasPrediction) {
                if (!r.warning.empty()) zones["note"] = "A Ring 2 hardly ever lands centered here, so these odds rest on few games.";
            } else if (preview->prediction().gamesOnMap == 0) {
                zones["missing"] = r.warning;                    // no recorded games and no measured shares to go by
            } else {
                zones["lead"] = "";
                zones["note"] = say("No recorded game on %1 ended where a Ring 2 centered on %2 can still close, so there are no odds to show.", Session::mapInWords(m.name), place.name);
            }
        }
        out["zones"] = std::move(zones);
        out["frequency"] = figureJson(p.frequency);
        out["frequency"]["bars"] = barsJson(p.frequencyBars);
        out["pull"] = figureJson(p.pull);
        json steps = json::array();
        for (const PoiPage::Step& s : p.steps) steps.push_back({{"heading", s.heading}, {"lead", s.lead}, {"bars", barsJson(s.bars)}, {"note", s.note}});
        out["steps"] = std::move(steps);
        out["stepsMissing"] = p.transitionsMissing;
        return {{"page", std::move(out)}};
    }

    json import(const json& in) {
        std::vector<DataFile> picked;
        for (const json& file : in.at("files")) picked.push_back({file.at("name").get<std::string>(), file.at("text").get<std::string>()});
        const ImportedData all = importData(picked, in.at("inUse").get<std::array<std::string, 3>>());
        return {{"texts", all.texts}, {"isNew", all.isNew}};
    }

    json restore(const json& in) {
        try {
            const Session::Snapshot kept = snapshotFrom(in.at("saved"), *data);
            waiting.reset();
            session->restore(kept);
        } catch (const json::exception&) {}                      // no session: the page starts as it is
        return {{"view", view()}};
    }

    json answer(const json& in) {
        const std::string what = in.at("do").get<std::string>();
        if (what == "data") return setData(in);
        if (what == "import") return import(in);
        if (!session) throw std::runtime_error("There is no data yet");
        const auto seen = [this] { return json{{"view", view()}}; };
        if (what == "view") return seen();
        if (what == "map") return setMap(in);
        if (what == "stage") { session->setStage(in.at("ring").get<int>()); return seen(); }
        if (what == "tap") { session->placeRing(session->stage(), in.at("x").get<double>(), in.at("y").get<double>()); return seen(); }
        if (what == "drag") {
            const int ring = in.at("ring").get<int>();
            const double x = in.at("x").get<double>(), y = in.at("y").get<double>();
            if (in.value("first", false)) session->beginDrag();
            session->dragRing(ring, x, y);
            return seen();
        }
        if (what == "undo") { session->undo(); return seen(); }
        if (what == "newGame") return newGame();
        if (what == "reading") {
            Reading r;
            r.source = sourceFrom(in.value("source", "file"));
            r.name = in.value("name", "");
            return {{"status", status(r.started(), "busy")}, {"view", view()}};
        }
        if (what == "read") return read(in);
        if (what == "ring") return renumber(in);
        if (what == "confirm") return finish(true);
        if (what == "discard") return finish(false);
        if (what == "page") return location(in);
        if (what == "save") return {{"saved", savedJson(session->snapshot())}};
        if (what == "restore") return restore(in);
        throw std::runtime_error("No such request: " + what);
    }
};

Odds::Odds() : d_(std::make_unique<Impl>()) {}
Odds::~Odds() = default;

std::string Odds::answer(const std::string& request) {
    json out;
    try {
        out = d_->answer(json::parse(request));
    } catch (const DataError& e) {
        out = {{"error", e.what()}, {"file", e.file()}};
    } catch (const std::exception& e) {
        out = {{"error", e.what()}};
    }
    return out.dump(-1, ' ', false, json::error_handler_t::replace);      // a picked file may hold broken UTF-8
}

} // namespace rp::web
