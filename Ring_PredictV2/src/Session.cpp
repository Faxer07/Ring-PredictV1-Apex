#include "Session.h"

#include <algorithm>
#include <cmath>

#include "PoiStats.h"
#include "Words.h"

namespace rp {

using words::lower;
using words::number;
using words::percent;
using words::say;
using words::upper;

namespace {

// A ring may poke this far out of a bigger one before it counts as an overlap: taps are not that exact,
// and rings that touch the edge of the one before are common
const double kClashTolerance = 25.0;
const int kUndoSteps = 40;
const size_t kHistogramBars = 6;

// A point in words, for use inside a sentence: "at Bean", "beside Bean" or "between Bean and The Pylon"
std::string whereabouts(const MapInfo& map, double x, double y) {
    const std::string place = placeName(map, x, y);
    if (place.empty()) return {};
    return place.starts_with("Beside ") || place.starts_with("Between ") ? "b" + place.substr(1) : "at " + place;
}

} // namespace

Session::Session(std::shared_ptr<const DataSet> data) {
    data_ = std::move(data);
    engine_ = std::make_unique<PredictionEngine>(data_);
    map_ = data_->maps.empty() ? -1 : 0;
    solve();
}

void Session::setData(std::shared_ptr<const DataSet> data) {
    const std::string selected = mapName();
    data_ = std::move(data);
    engine_ = std::make_unique<PredictionEngine>(data_);
    map_ = data_->mapIndex(selected);
    if (map_ < 0) {                                              // the selected map is gone: show the first one
        map_ = data_->maps.empty() ? -1 : 0;
        chooseNewestStage();
    }
    // rings on a map that has shrunk stay inside it
    if (const MapInfo* m = map()) for (auto& [n, p] : mine()) { p.x = std::clamp(p.x, 0.0, m->sizeMeters); p.y = std::clamp(p.y, 0.0, m->sizeMeters); }
    solve();
}

const MapInfo* Session::map() const { return map_ >= 0 && map_ < int(data_->maps.size()) ? &data_->maps[size_t(map_)] : nullptr; }
std::string Session::mapName() const { return map() ? map()->name : std::string(); }

// On another map, carry on from its newest ring
void Session::chooseNewestStage() {
    stage_ = 2;
    for (int n : {4, 3, 2}) if (at(n)) { stage_ = n; break; }
}

bool Session::setMap(int index) {
    if (index < 0 || index >= int(data_->maps.size()) || index == map_) return false;
    map_ = index;
    chooseNewestStage();
    solve();
    return true;
}
bool Session::setStage(int ring) {
    if (ring < 2 || ring > 4 || ring == stage_) return false;
    stage_ = ring;
    solve();
    return true;
}

// ---- The player's rings

std::map<int, Point>& Session::mine() { return rings_[map()->name]; }
const std::map<int, Point>* Session::mineOrNull() const {
    if (!map()) return nullptr;
    const auto it = rings_.find(map()->name);
    return it == rings_.end() ? nullptr : &it->second;
}
std::optional<Point> Session::ring(int n) const {
    const auto* placed = mineOrNull();
    if (!placed) return std::nullopt;
    const auto it = placed->find(n);
    return it == placed->end() ? std::nullopt : std::optional<Point>(it->second);
}
std::optional<Session::Ring> Session::at(int n) const {
    const auto p = ring(n);
    return p ? std::optional<Ring>(Ring{n, p->x, p->y, false}) : std::nullopt;
}
bool Session::hasPlacedRings() const {
    const auto* placed = mineOrNull();
    return placed && !placed->empty();
}
// The ring the odds come from: the one being placed, else the nearest ring that is placed, else an example Ring 2
Session::Ring Session::focus() const {
    for (int n : {stage_, stage_ - 1, stage_ - 2, stage_ + 1, stage_ + 2}) if (const auto p = at(n)) return *p;
    const MapInfo* m = map();
    return m ? Ring{2, m->exampleRing.x, m->exampleRing.y, true} : Ring{2, 0, 0, true};
}
std::optional<Session::Ring> Session::parent() const {
    for (int n = stage_ - 1; n >= 2; n--) if (const auto p = at(n)) return p;
    return std::nullopt;
}
std::optional<Session::Ring> Session::adjustable() const {
    if (const auto p = at(stage_)) return p;
    if (stage_ == 2 && map() && isExample()) return focus();
    return std::nullopt;
}

void Session::put(int n, double x, double y) {
    const MapInfo* m = map();
    mine()[n] = {std::clamp(x, 0.0, m->sizeMeters), std::clamp(y, 0.0, m->sizeMeters)};
}
void Session::keep() {
    std::vector<Past>& list = past_[map()->name];
    list.push_back({stage_, mine()});
    if (int(list.size()) > kUndoSteps) list.erase(list.begin());
}

bool Session::placeRing(int n, double x, double y) {
    if (!map() || n < 2 || n > 4 || !std::isfinite(x) || !std::isfinite(y)) return false;
    keep();
    put(n, x, y);
    solve();
    return true;
}
void Session::beginDrag() { if (map()) keep(); }
bool Session::dragRing(int n, double x, double y) {
    if (!map() || n < 2 || n > 4 || !std::isfinite(x) || !std::isfinite(y)) return false;
    put(n, x, y);
    solve();
    return true;
}
bool Session::newGame() {
    if (!map()) return false;
    keep();
    mine().clear();
    stage_ = 2;
    solve();
    return true;
}
bool Session::canUndo() const {
    if (!map()) return false;
    const auto it = past_.find(map()->name);
    return it != past_.end() && !it->second.empty();
}
bool Session::undo() {
    if (!canUndo()) return false;
    std::vector<Past>& list = past_[map()->name];
    stage_ = list.back().stage;
    mine() = list.back().rings;
    list.pop_back();
    solve();
    return true;
}

bool Session::applyDetectedRings(int mapIndex, const std::vector<Ring>& rings) {
    if (mapIndex < 0 || mapIndex >= int(data_->maps.size())) return false;
    std::vector<Ring> use;
    for (const Ring& r : rings) if (r.n >= 2 && r.n <= 4 && std::isfinite(r.x) && std::isfinite(r.y)) use.push_back(r);
    if (mapIndex != map_) { map_ = mapIndex; chooseNewestStage(); }
    if (!use.empty()) {
        const MapInfo& m = *map();
        keep();
        const Ring& first = *std::min_element(use.begin(), use.end(), [](const Ring& a, const Ring& b) { return a.n < b.n; });
        // rings from an earlier game go: those the picture replaces, and bigger ones the detected ring does not fit in
        for (int n = 2; n <= 4; n++) {
            const auto p = at(n);
            if (p && (n >= first.n || std::hypot(p->x - first.x, p->y - first.y) > m.ringRadii[size_t(n) - 1] - m.ringRadii[size_t(first.n) - 1] + kClashTolerance)) mine().erase(n);
        }
        stage_ = first.n;
        for (const Ring& r : use) { put(r.n, r.x, r.y); stage_ = std::max(stage_, r.n); }
    }
    solve();
    return true;
}

Session::Snapshot Session::snapshot() const { return {mapName(), stage_, rings_}; }
void Session::restore(const Snapshot& s) {
    rings_ = s.rings;
    const int index = data_->mapIndex(s.map);
    if (index >= 0) map_ = index;
    stage_ = std::clamp(s.stage, 2, 4);
    solve();
}

// ---- Words

std::string Session::mapInWords(const std::string& name) {
    return name != upper(name) ? name : words::capitalized(name);        // somebody may have written it as a name already
}

std::string Session::offsetText(int ring, double ringX, double ringY, double spotX, double spotY) {
    const double d = std::hypot(spotX - ringX, spotY - ringY);
    if (d < stageTuning(ring).spot * .35) return say("RIGHT IN THE MIDDLE OF RING %1", ring);
    const int by = ring == 4 ? 5 : 10;
    return say("%1 M %2 OF CENTER", int(std::lround(d / by)) * by, compassSide(ringX, ringY, spotX, spotY));
}

// A ring that pokes out of a bigger ring the player placed
std::string Session::clashText() const {
    const MapInfo* m = map();
    if (!m) return {};
    for (int a = 2; a < 4; a++) for (int b = a + 1; b <= 4; b++) {
        const auto p = at(a), q = at(b);
        if (!p || !q) continue;
        const double over = std::hypot(p->x - q->x, p->y - q->y) - (m->ringRadii[size_t(a) - 1] - m->ringRadii[size_t(b) - 1]);
        if (over > kClashTolerance)
            return say("RING %1 STICKS OUT OF YOUR RING %2 BY ABOUT %3 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.", b, a, int(std::lround(over / 5)) * 5);
    }
    return {};
}

std::string Session::instruction(bool zoomedIn) const {
    if (!map()) return "NO MAPS IN MAPS.JSON. ADD ONE, OR RESET THE DATA IN SETTINGS.";
    if (adjustable()) return say(zoomedIn ? "DRAG UNTIL THE CIRCLE MATCHES YOUR RING %1." : "TAP TO MOVE RING %1, OR ZOOM IN TO ADJUST.", stage_);
    if (const auto up = parent()) return say("TAP INSIDE RING %1 TO PLACE RING %2.", up->n, stage_);
    return say("TAP THE MAP TO PLACE RING %1.", stage_);
}

std::string Session::ringCaption(int n) const {
    const MapInfo* m = map();
    if (!m) return {};
    if (const auto p = at(n)) return "Placed " + whereabouts(*m, p->x, p->y);
    if (const RingAccuracy* a = m->accuracyFor(n)) return say("Right %1 of the time", percent(a->top1));
    return "Accuracy: N/A (PLACEHOLDER)";
}

// ---- The odds, and what is said about them

void Session::solve() {
    prediction_ = Prediction{};
    results_ = Results{};
    const MapInfo* m = map();
    if (!m) return;
    const Ring f = focus();
    const std::string& name = m->name;
    Results& r = results_;
    r.ring = f.n;
    r.mapName = name;

    r.accuracyHeading = say("HOW OFTEN IT'S RIGHT FROM RING %1 ON %2", f.n, name);
    const RingAccuracy* tested = m->accuracyFor(f.n);
    if (tested) {
        r.accuracy = {
            {tested->top1, percent(tested->top1), "Spot 1"},
            {tested->top3, percent(tested->top3), "Any of the three spots"},
            {tested->ringCenter, percent(tested->ringCenter), say("Just guessing the middle of Ring %1", f.n)},
        };
        r.accuracyNote = say("Tested on %1 recorded games, predicting each one from the others. Right means the last ring was centered within %2 m of the spot.",
                             number(tested->gamesTested), int(stageTuning(f.n).spot));
        if (!m->note.empty()) r.accuracyNote += " " + m->note;
    } else {
        r.accuracyPlaceholder = true;
        r.accuracyNote = say("N/A (PLACEHOLDER): nothing has been measured for Ring %1 on %2 yet. Add an \"accuracy\" entry to maps.json.", f.n, mapInWords(name));
    }

    prediction_ = engine_->predict(map_, f.n, f.x, f.y);
    Prediction& p = prediction_;
    // recorded rings all but never have this little behind them
    if (tested && p.weight < tested->rareEvidence / 10) { p.heat.clear(); p.spots.clear(); }
    std::erase_if(p.spots, [](const Spot& s) { return s.p < .01; });

    r.warning = clashText();
    if (!r.warning.empty()) {                                    // no prediction until the rings fit inside each other
        p.heat.clear(); p.spots.clear();
        return;
    }
    const double far = std::hypot(f.x - m->pullCenter.x, f.y - m->pullCenter.y);
    if (p.spots.empty()) {
        p.heat.clear();
        r.warning = p.gamesOnMap == 0
            ? say("NO ODDS FOR %1 YET: ITS ZONE STATISTICS ARE PLACEHOLDERS (0.00) AND IT HAS NO RECORDED GAMES. PUT REAL VALUES IN ZONESTATS.JSON.", name)
            : say("NONE OF THE %1 RECORDED GAMES ON %2 HAD A RING %3 LIKE THIS, SO THERE ARE NO ODDS TO SHOW. CHECK THE MAP AND THE CIRCLE.", number(p.gamesOnMap), name, f.n);
        if (far > m->pullInner)
            r.explanation = say("By the pull rule alone, lean %1, away from the pull center.", lower(compassSide(m->pullCenter.x, m->pullCenter.y, f.x, f.y)));
        return;
    }

    r.hasPrediction = true;
    if (tested && p.weight < tested->rareEvidence)
        r.warning = say("RING %1 HARDLY EVER LANDS HERE. CHECK THE MAP AND THE CIRCLE BEFORE YOU TRUST THESE ODDS.", f.n);
    for (const Spot& s : p.spots) {
        SpotLine line;
        line.p = s.p; line.x = s.x; line.y = s.y;
        line.percent = percent(s.p);
        line.location = upper(placeName(*m, s.x, s.y));
        line.offset = offsetText(f.n, f.x, f.y, s.x, s.y);
        line.line = line.percent + " — " + line.location;
        r.spots.push_back(line);
    }
    const std::string out = percent(p.out), distance = number(int(std::lround(far / 10)) * 10);
    const auto lead = [&](const char* only) { return say("The middle of Ring %1 is %2%3 m from the pull center (the cross)", f.n, only, distance); };
    if (f.n > 2) r.explanation = lead("") + say(". These odds lean on what past games did after a Ring %1 like this one.", f.n);
    else if (p.out >= .7) r.explanation = lead("") + say(", so expect the far side: %1 of the odds are on the half facing away from it.", out);
    else if (p.out >= .55) r.explanation = lead("") + say(". The far side is a little likelier, with %1 of the odds on the half facing away from it.", out);
    else if (far < 450) r.explanation = lead("only ") + ". This close, the pull doesn't favor the far side.";
    else r.explanation = lead("") + say(". Rings this far out usually end on the far side, but few past games did here: it holds %1 of the odds.", out);

    r.basis = say("BASED ON THE %1 RECORDED GAMES THAT ENDED WHERE THIS RING CAN STILL CLOSE, OUT OF %2 ON %3", number(p.games), number(p.gamesOnMap), name);

    double shown = 0;
    for (const LocationShare& s : engine_->histogram(map_, p)) {
        if (r.histogram.size() >= kHistogramBars || s.share < .005) break;       // a bar that would read 0% says nothing
        r.histogram.push_back({s.share, percent(s.share), s.name});
        shown += s.share;
    }
    if (1 - shown > .005) r.histogram.push_back({1 - shown, percent(1 - shown), "Elsewhere"});
}

} // namespace rp
