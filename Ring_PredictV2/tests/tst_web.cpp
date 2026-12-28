// What the page in the browser is told (web/engine/Odds.h): it asks in JSON and is answered in JSON. The tests run the same
// C++ the browser runs, and compare it with what the windows of the Windows program show.
#include <QtTest>

#include <fstream>
#include <memory>
#include <sstream>

#include <nlohmann/json.hpp>

#include "GameState.h"
#include "Odds.h"
#include "PoiPage.h"

using namespace rp;
using nlohmann::json;

namespace {

std::string file(const std::string& name) {
    std::ifstream in(RP_DATA_DIR "/" + name, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}
const std::string kMaps = file("maps.json"), kStats = file("zoneStats.json"), kGames = file("recordedGames.json");

std::shared_ptr<const DataSet> shipped() {
    static const auto data = std::make_shared<const DataSet>(parseDataSet(kMaps, kStats, kGames));
    return data;
}

QString q(const json& text) { return text.is_string() ? QString::fromStdString(text.get<std::string>()) : QStringLiteral("(no text: %1)").arg(QString::fromStdString(text.dump())); }

// The engine as the page has it once it is loaded
struct Page {
    web::Odds odds;
    json info, last;
    explicit Page(const json& texts = {kMaps, kStats, kGames}) {
        last = ask({{"do", "data"}, {"texts", texts}});
        info = last.value("info", json());
    }
    json ask(const json& request) { return last = json::parse(odds.answer(request.dump())); }
    json view() { return ask({{"do", "view"}}).at("view"); }
    json tap(double x, double y) { return ask({{"do", "tap"}, {"x", x}, {"y", y}}); }
    json read(int map, std::vector<int> rings, const char* source = "camera", double hidden = 0) {
        json found = json::array();
        for (int n : rings) found.push_back({{"kind", "next"}, {"n", n}, {"u", .4 + .01 * n}, {"v", .45}, {"r", .1}, {"score", 3.0}});
        return ask({{"do", "read"}, {"source", source}, {"name", "IMG_1.jpg"}, {"opened", true}, {"map", map}, {"strength", map < 0 ? 0 : .7}, {"hidden", hidden}, {"rings", found}});
    }
};

} // namespace

class WebTest : public QObject {
    Q_OBJECT

private slots:
    // ---- The data
    void theDataDescribesTheMaps() {
        Page page;
        const json& maps = page.info.at("maps");
        QCOMPARE(maps.size(), size_t(5));
        const json& first = maps[0];
        QCOMPARE(q(first.at("name")), "E-DISTRICT");
        QCOMPARE(q(first.at("words")), "E-District");
        QCOMPARE(q(first.at("image")), "map-e-district.webp");
        QCOMPARE(q(first.at("summary")), "20 locations, 4,022 recorded games");
        QCOMPARE(first.at("radii").size(), size_t(5));
        QCOMPARE(first.at("radii")[1].get<double>(), shipped()->maps[0].ringRadii[1]);
        QCOMPARE(first.at("size").get<double>(), shipped()->maps[0].sizeMeters);
        QCOMPARE(first.at("view").at("span").get<double>(), shipped()->maps[0].viewSpan);
        QCOMPARE(first.at("pois").size(), size_t(20));
        const json& poi = first.at("pois")[0];
        QCOMPARE(q(poi.at("name")), QString::fromStdString(shipped()->maps[0].pois[0].name));
        QCOMPARE(poi.at("outline").size(), 2 * shipped()->maps[0].pois[0].outline.size());
        // the lines of the Maps page, in the order of the alphabet
        const json& lines = first.at("lines");
        QCOMPARE(lines.size(), size_t(20));
        for (size_t i = 1; i < lines.size(); i++) QVERIFY(q(lines[i - 1].at("name")).compare(q(lines[i].at("name")), Qt::CaseInsensitive) < 0);
        double most = 0;
        for (const json& line : lines) most = std::max(most, line.at("fill").get<double>());
        QCOMPARE(most, 1.0);
        QCOMPARE(page.info.at("spots").at("2").get<double>(), stageTuning(2).spot);
    }

    void aBrokenFileIsNamedAndTheOldDataStays() {
        Page page;
        page.tap(1000, 900);
        const json answer = page.ask({{"do", "data"}, {"texts", {"[{\"name\": \"X\"", kStats, kGames}}});
        QVERIFY2(q(answer.at("error")).startsWith("maps.json: "), qPrintable(q(answer.at("error"))));
        QVERIFY(!answer.contains("info"));
        QCOMPARE(page.view().at("rings").size(), size_t(1));
        QCOMPARE(q(page.view().at("odds").at("mapName")), "E-DISTRICT");
    }

    void newDataKeepsTheRings() {
        Page page;
        page.tap(1000, 900);
        const json answer = page.ask({{"do", "data"}, {"texts", {kMaps, "[]", ""}}});
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
        QCOMPARE(answer.at("view").at("odds").at("has").get<bool>(), false);
        QCOMPARE(q(answer.at("view").at("odds").at("warningKind")), "none");
    }

    void withoutMapsThePageSaysSo() {
        Page page({"[]", "[]", ""});
        QCOMPARE(page.info.at("maps").size(), size_t(0));
        QCOMPARE(page.last.at("view").at("map").get<int>(), -1);
        QCOMPARE(q(page.last.at("view").at("far")), "NO MAPS IN MAPS.JSON. ADD ONE, OR RESET THE DATA IN SETTINGS.");
    }

    // ---- Rings
    void thePageStartsWithTheExample() {
        Page page;
        const json view = page.view();
        QCOMPARE(view.at("map").get<int>(), 0);
        QCOMPARE(view.at("stage").get<int>(), 2);
        QCOMPARE(view.at("rings").size(), size_t(0));
        QCOMPARE(view.at("focus").at("example").get<bool>(), true);
        QVERIFY(!view.at("adjustable").is_null());
        QVERIFY(view.at("parent").is_null());
        QCOMPARE(view.at("canUndo").get<bool>(), false);
        QCOMPARE(q(view.at("far")), "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST.");
        QCOMPARE(q(view.at("near")), "DRAG UNTIL THE CIRCLE MATCHES YOUR RING 2.");
        QCOMPARE(view.at("captions").size(), size_t(3));
        QVERIFY(q(view.at("described")).startsWith("E-DISTRICT map. Example ring "));
        QVERIFY(view.at("odds").at("has").get<bool>());
        QVERIFY(!page.last.contains("status"));
    }

    // The same rings on both sides: every figure and every sentence has to be the same
    void theOddsAreThoseOfTheWindowsProgram() {
        Page page;
        GameState windows(shipped());
        const auto same = [&](const char* when) {
            const json view = page.view(), &odds = view.at("odds");
            const Results& r = windows.results();
            QVERIFY2(view.at("map").get<int>() == windows.mapIndex() && view.at("stage").get<int>() == windows.stage(), when);
            for (int n = 2; n <= 4; n++) QCOMPARE(q(view.at("captions")[size_t(n - 2)]), windows.ringCaption(n));
            QCOMPARE(q(view.at("far")), windows.instruction(false));
            QCOMPARE(q(view.at("near")), windows.instruction(true));
            QCOMPARE(view.at("canUndo").get<bool>(), windows.canUndo());
            QCOMPARE(odds.at("has").get<bool>(), r.hasPrediction);
            QCOMPARE(q(odds.at("warning")), r.warning);
            QCOMPARE(q(odds.at("why")), r.explanation);
            QCOMPARE(q(odds.at("basis")), r.basis);
            QCOMPARE(q(odds.at("accuracyHeading")), r.accuracyHeading);
            QCOMPARE(q(odds.at("accuracyNote")), r.accuracyNote);
            QCOMPARE(qsizetype(odds.at("spots").size()), r.spots.size());
            for (qsizetype i = 0; i < r.spots.size(); i++) {
                const json& spot = odds.at("spots")[size_t(i)];
                QCOMPARE(q(spot.at("percent")), r.spots[i].percent);
                QCOMPARE(q(spot.at("place")), r.spots[i].location);
                QCOMPARE(q(spot.at("offset")), r.spots[i].offset);
                QCOMPARE(q(spot.at("line")), r.spots[i].line);
                QCOMPARE(spot.at("x").get<double>(), r.spots[i].x);
                QCOMPARE(spot.at("y").get<double>(), r.spots[i].y);
            }
            QCOMPARE(qsizetype(odds.at("where").size()), r.histogram.size());
            for (qsizetype i = 0; i < r.histogram.size(); i++) {
                QCOMPARE(q(odds.at("where")[size_t(i)].at("label")), r.histogram[i].label);
                QCOMPARE(q(odds.at("where")[size_t(i)].at("percent")), r.histogram[i].percent);
            }
            QCOMPARE(qsizetype(odds.at("accuracy").size()), r.accuracy.size());
        };
        same("at the start");
        const struct { int map, stage; double x, y; } steps[] = {{0, 2, 1000, 900}, {0, 3, 1040, 960}, {0, 4, 1090, 1000}, {3, 2, 1300, 700}, {1, 2, 40, 60}, {4, 2, 900, 1400}, {4, 4, 1800, 300}, {2, 3, 1000, 1000}};
        for (const auto& s : steps) {
            page.ask({{"do", "map"}, {"index", s.map}});
            page.ask({{"do", "stage"}, {"ring", s.stage}});
            page.tap(s.x, s.y);
            windows.setMap(s.map);
            windows.setStage(s.stage);
            windows.placeRing(s.stage, s.x, s.y);
            same("after a tap");
        }
        page.ask({{"do", "undo"}});
        windows.undo();
        same("after undo");
        page.ask({{"do", "newGame"}});
        windows.newGame();
        same("after a new game");
    }

    void aDragIsOneStepForUndo() {
        Page page;
        page.tap(1000, 900);
        page.ask({{"do", "drag"}, {"ring", 2}, {"x", 1010}, {"y", 900}, {"first", true}});
        page.ask({{"do", "drag"}, {"ring", 2}, {"x", 1020}, {"y", 905}});
        const json view = page.ask({{"do", "drag"}, {"ring", 2}, {"x", 1030}, {"y", 910}}).at("view");
        QCOMPARE(view.at("rings")[0].at("x").get<double>(), 1030.0);
        QCOMPARE(page.ask({{"do", "undo"}}).at("view").at("rings")[0].at("x").get<double>(), 1000.0);
        QCOMPARE(page.ask({{"do", "undo"}}).at("view").at("rings").size(), size_t(0));
    }

    void theWarningsAreOfThreeKinds() {
        Page page;
        page.tap(1000, 900);
        QCOMPARE(q(page.view().at("odds").at("warningKind")), "");
        page.ask({{"do", "stage"}, {"ring", 3}});
        page.tap(1400, 1300);
        QCOMPARE(q(page.view().at("odds").at("warningKind")), "clash");
        page.ask({{"do", "newGame"}});
        page.tap(200, 200);                                      // a corner of the map
        const json odds = page.view().at("odds");
        QVERIFY(q(odds.at("warning")).size() > 0);
        QCOMPARE(q(odds.at("warningKind")), odds.at("has").get<bool>() ? "rare" : "none");
    }

    void theOutlinesAreTheOnesTheWindowsProgramDraws() {
        Page page;
        const json odds = page.tap(1000, 900).at("view").at("odds");
        Session session(shipped());
        session.placeRing(2, 1000, 900);
        const Prediction& p = session.prediction();
        QCOMPARE(odds.at("limit").get<double>(), p.limit);
        const struct { const char* name; double level; } both[] = {{"most", p.level80}, {"half", p.level50}};
        for (const auto& one : both) {
            const auto loops = PredictionEngine::contour(p, one.level);
            QCOMPARE(odds.at(one.name).size(), loops.size());
            for (size_t i = 0; i < loops.size(); i++) {
                const json& flat = odds.at(one.name)[i];
                QCOMPARE(flat.size(), loops[i].size() * 2);
                for (size_t k = 0; k < loops[i].size(); k++) {
                    QVERIFY(std::abs(flat[2 * k].get<double>() - loops[i][k].x) <= .051);
                    QVERIFY(std::abs(flat[2 * k + 1].get<double>() - loops[i][k].y) <= .051);
                }
            }
        }
    }

    // ---- A picture that has been read
    void aReadingIsShownAndWaitsForAYes() {
        Page page;
        json answer = page.ask({{"do", "reading"}, {"source", "camera"}});
        QCOMPARE(q(answer.at("status").at("text")), "Reading your photo...");
        QCOMPARE(q(answer.at("status").at("kind")), "busy");
        answer = page.read(3, {1, 2});
        QCOMPARE(q(answer.at("status").at("text")), "Storm Point, Ring 2 read off your photo. Check it, then confirm.");
        QCOMPARE(q(answer.at("status").at("kind")), "good");
        QCOMPARE(answer.at("view").at("map").get<int>(), 3);
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
        QCOMPARE(answer.at("view").at("rings")[0].at("x").get<double>(), .42 * shipped()->maps[3].sizeMeters);
        const json card = answer.at("view").at("card");
        QCOMPARE(q(card.at("title")), "Read off your photo");
        QCOMPARE(card.at("map").get<int>(), 3);
        QCOMPARE(card.at("ring").get<int>(), 2);
        QCOMPARE(q(card.at("mapNote")), "Match 70% (high)");
        QCOMPARE(q(card.at("mapSure")), "high");
        QCOMPARE(q(card.at("ringNote")), "Confidence: high");
        QCOMPARE(q(card.at("ringSure")), "high");
        QVERIFY(!page.view().at("card").is_null());              // until it is answered

        answer = page.ask({{"do", "confirm"}});
        QCOMPARE(q(answer.at("status").at("text")), "Confirmed: Ring 2 on Storm Point.");
        QCOMPARE(q(answer.at("status").at("kind")), "good");
        QVERIFY(answer.at("view").at("card").is_null());
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
    }

    void discardPutsTheRingsBack() {
        Page page;
        page.tap(1000, 900);
        page.read(3, {2, 3});
        const json answer = page.ask({{"do", "discard"}});
        QCOMPARE(q(answer.at("status").at("text")), "Discarded. Your rings are as they were.");
        QCOMPARE(answer.at("view").at("map").get<int>(), 0);
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
        QVERIFY(answer.at("view").at("card").is_null());
        page.ask({{"do", "map"}, {"index", 3}});
        QCOMPARE(page.view().at("rings").size(), size_t(0));
    }

    void anotherRingNumberMovesAllOfThem() {
        Page page;
        page.read(3, {2, 3});
        json answer = page.ask({{"do", "ring"}, {"ring", 4}});
        QCOMPARE(q(answer.at("status").at("text")), "Taken as Ring 4. Check it, then confirm.");
        QCOMPARE(answer.at("view").at("rings").size(), size_t(2));
        QCOMPARE(answer.at("view").at("rings")[0].at("n").get<int>(), 3);
        QCOMPARE(answer.at("view").at("card").at("ring").get<int>(), 4);
        answer = page.ask({{"do", "confirm"}});
        QCOMPARE(q(answer.at("status").at("text")), "Confirmed: Ring 4 on Storm Point.");
    }

    void anotherMapIsReadAgain() {
        Page page;
        page.tap(1000, 900);
        page.read(3, {2});
        json answer = page.ask({{"do", "map"}, {"index", 1}});
        QCOMPARE(answer.at("readAs").get<int>(), 1);             // the page has to hand the picture to the reader again
        QCOMPARE(q(answer.at("status").at("text")), "Reading it again as Olympus...");
        QCOMPARE(q(answer.at("status").at("kind")), "busy");
        QCOMPARE(answer.at("view").at("map").get<int>(), 1);
        QCOMPARE(answer.at("view").at("card").at("busy").get<bool>(), true);
        answer = page.ask({{"do", "read"}, {"source", "camera"}, {"asked", 1}, {"opened", true}, {"map", 1}, {"strength", .3},
                           {"rings", {{{"kind", "next"}, {"n", 2}, {"u", .5}, {"v", .5}, {"r", .1}, {"score", 1.5}}}}});
        QCOMPARE(q(answer.at("status").at("text")), "Read again as Olympus. Check it, then confirm.");
        QCOMPARE(q(answer.at("status").at("kind")), "good");
        QCOMPARE(answer.at("view").at("card").at("map").get<int>(), 1);
        QCOMPARE(answer.at("view").at("card").at("busy").get<bool>(), false);
        QCOMPARE(q(answer.at("view").at("card").at("mapSure")), "medium");
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
        // it does not look like that map after all
        page.ask({{"do", "map"}, {"index", 2}});
        answer = page.ask({{"do", "read"}, {"source", "camera"}, {"asked", 2}, {"opened", true}, {"map", -1}, {"strength", .05}, {"rings", json::array()}});
        QCOMPARE(q(answer.at("status").at("text")), "The picture does not match Broken Moon. Pick another map, or tap the map to place your ring.");
        QCOMPARE(q(answer.at("status").at("kind")), "bad");
        QCOMPARE(q(answer.at("view").at("card").at("mapSure")), "none");
        QCOMPARE(answer.at("view").at("card").at("ring").get<int>(), 0);
        // and discarded, everything is as it was before the photo
        answer = page.ask({{"do", "discard"}});
        QCOMPARE(answer.at("view").at("map").get<int>(), 0);
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
    }

    // Somebody picks one map and then another while the picture is still being compared with the first
    void aSecondMapWhileTheFirstIsReadIsAskedForAfterIt() {
        Page page;
        page.read(3, {2});
        QCOMPARE(page.ask({{"do", "map"}, {"index", 1}}).at("readAs").get<int>(), 1);
        const json second = page.ask({{"do", "map"}, {"index", 4}});
        QVERIFY(!second.contains("readAs"));
        const json answer = page.ask({{"do", "read"}, {"source", "camera"}, {"asked", 1}, {"opened", true}, {"map", -1}, {"rings", json::array()}});
        QCOMPARE(answer.at("readAs").get<int>(), 4);
        QCOMPARE(q(answer.at("status").at("text")), "Reading it again as World's Edge...");
        QCOMPARE(answer.at("view").at("map").get<int>(), 4);
    }

    void aLateAnswerToADiscardedReadingIsIgnored() {
        Page page;
        page.read(3, {2});
        page.ask({{"do", "map"}, {"index", 1}});
        page.ask({{"do", "discard"}});
        const json answer = page.ask({{"do", "read"}, {"source", "camera"}, {"asked", 1}, {"opened", true}, {"map", 1}, {"strength", .5}, {"rings", json::array()}});
        QVERIFY(!answer.contains("status"));
        QVERIFY(answer.at("view").at("card").is_null());
        QCOMPARE(answer.at("view").at("map").get<int>(), 0);
    }

    void aNewGameEndsTheReading() {
        Page page;
        page.read(3, {2});
        const json answer = page.ask({{"do", "newGame"}});
        QVERIFY(answer.at("view").at("card").is_null());
        QCOMPARE(q(answer.at("status").at("text")), "");
        QCOMPARE(answer.at("view").at("rings").size(), size_t(0));
        QCOMPARE(answer.at("view").at("map").get<int>(), 3);
    }

    void aPictureWithoutAMapChangesNothing() {
        Page page;
        page.tap(1000, 900);
        json answer = page.read(-1, {});
        QCOMPARE(q(answer.at("status").at("text")), QString::fromUtf8("No map detected — open the map and try again."));
        QCOMPARE(q(answer.at("status").at("kind")), "bad");
        QVERIFY(answer.at("view").at("card").is_null());
        QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
        answer = page.ask({{"do", "read"}, {"source", "file"}, {"name", "notes.txt"}, {"opened", false}});
        QCOMPARE(q(answer.at("status").at("text")), "notes.txt did not open as a picture. Try a PNG or JPG screenshot.");
        QCOMPARE(q(answer.at("status").at("kind")), "bad");
        // one that waits keeps its card
        page.read(3, {2});
        answer = page.read(-1, {});
        QVERIFY(!answer.at("view").at("card").is_null());
    }

    void lessThanAWholeReadingIsNotGreen() {
        Page page;
        QCOMPARE(q(page.read(3, {}).at("status").at("kind")), "warn");
        QCOMPARE(q(page.view().at("card").at("ringSure")), "none");
        QCOMPARE(q(page.read(3, {2}, "camera", .2).at("status").at("kind")), "warn");
        QCOMPARE(q(page.view().at("card").at("ringSure")), "medium");
        QCOMPARE(q(page.read(3, {1}).at("status").at("kind")), "info");
        QCOMPARE(q(page.view().at("card").at("ringNote")), "Ring 1 only");
    }

    // ---- The page is closed and opened again
    void theRingsAreBackWhenThePageOpensAgain() {
        Page before;
        before.tap(1000, 900);
        before.ask({{"do", "stage"}, {"ring", 3}});
        before.tap(1040, 960);
        before.ask({{"do", "map"}, {"index", 4}});
        before.tap(900, 1400);
        const json saved = before.ask({{"do", "save"}}).at("saved"), view = before.view();
        Page after;
        const json answer = after.ask({{"do", "restore"}, {"saved", saved}});
        QCOMPARE(answer.at("view").at("rings"), view.at("rings"));
        QCOMPARE(answer.at("view").at("map").get<int>(), 4);
        const json first = after.ask({{"do", "map"}, {"index", 0}}).at("view");
        QCOMPARE(first.at("rings").size(), size_t(2));
        QCOMPARE(first.at("stage").get<int>(), 3);
    }

    void whatIsNoSessionIsNotRestored() {
        Page page;
        page.tap(1000, 900);
        for (const json& saved : {json(), json("rings"), json{{"map", 7}}, json{{"map", "E-DISTRICT"}, {"stage", "two"}, {"rings", "none"}},
                                  json{{"map", "E-DISTRICT"}, {"stage", 2}, {"rings", {{"E-DISTRICT", {{"2", {1, "x"}}}}}}}}) {
            const json answer = page.ask({{"do", "restore"}, {"saved", saved}});
            QVERIFY(answer.contains("view"));
            QCOMPARE(answer.at("view").at("rings").size(), size_t(1));
        }
        // numbers that no session has are left out or brought back onto the map
        const json odd = page.ask({{"do", "restore"}, {"saved", {{"map", "E-DISTRICT"}, {"stage", 9}, {"rings", {{"E-DISTRICT", {{"2", {-50, 1e9}}, {"7", {1, 1}}}}, {"NO SUCH MAP", {{"2", {1, 1}}}}}}}}}).at("view");
        QCOMPARE(odd.at("stage").get<int>(), 4);
        QCOMPARE(odd.at("rings").size(), size_t(1));
        QCOMPARE(odd.at("rings")[0].at("x").get<double>(), 0.0);
        QCOMPARE(odd.at("rings")[0].at("y").get<double>(), shipped()->maps[0].sizeMeters);
    }

    // ---- A location's page
    void aLocationsPageSaysWhatTheWindowsProgramSays() {
        Page page;
        page.tap(1000, 900);
        const int poi = shipped()->maps[0].poiIndex("Energy Bank");
        const json answer = page.ask({{"do", "page"}, {"map", 0}, {"poi", poi}}).at("page");
        const PoiPage p = poiPage(*shipped(), 0, poi);
        QCOMPARE(q(answer.at("title")), "Energy Bank (on E-DISTRICT)");
        QCOMPARE(q(answer.at("about")), "The white circle is Ring 2, centered on Energy Bank. The numbers mark the likeliest spots.");
        QCOMPARE(q(answer.at("zones").at("lead")), QString::fromStdString(p.zonesLead));
        QCOMPARE(q(answer.at("frequency").at("figure")), QString::fromStdString(p.frequency.figure));
        QCOMPARE(answer.at("frequency").at("bars").size(), size_t(2));
        QCOMPARE(q(answer.at("pull").at("figure")), QString::fromStdString(p.pull.figure));
        QCOMPARE(answer.at("pull").at("lines").size(), p.pull.lines.size());
        QCOMPARE(answer.at("steps").size(), p.steps.size());
        const json& view = answer.at("view");                    // the picture: Ring 2 centered on the location
        QCOMPARE(view.at("focus").at("x").get<double>(), shipped()->maps[0].pois[size_t(poi)].x);
        QVERIFY(view.at("odds").at("has").get<bool>());
        QCOMPARE(page.view().at("rings")[0].at("x").get<double>(), 1000.0);              // the player's own ring stays
    }

    void aLocationWithoutAPointHasNoPicture() {
        json maps = json::parse(kMaps);
        maps[0]["pois"].push_back({{"name", "Nowhere"}, {"x", 0}, {"y", 0}});
        Page page({maps.dump(), kStats, kGames});
        const json answer = page.ask({{"do", "page"}, {"map", 0}, {"poi", 20}}).at("page");
        QVERIFY(answer.at("exists").get<bool>());
        QVERIFY(answer.at("view").is_null());
        QCOMPARE(q(answer.at("zones").at("missing")), "Nowhere has no point on the map yet, so no ring can be centered on it. Give it an x and a y in maps.json. Settings exports the file and imports it again.");
        QCOMPARE(answer.at("frequency").at("placeholder").get<bool>(), true);
        QVERIFY(!page.ask({{"do", "page"}, {"map", 0}, {"poi", 99}}).at("page").at("exists").get<bool>());
        QVERIFY(!page.ask({{"do", "page"}, {"map", 9}, {"poi", 0}}).at("page").at("exists").get<bool>());
    }

    // ---- Files the user picks
    void pickedFilesAreRecognisedByWhatIsInThem() {
        Page page;
        json answer = page.ask({{"do", "import"}, {"files", {{{"name", "my zones.txt"}, {"text", kStats}}}}, {"inUse", {kMaps, "[]", ""}}});
        QCOMPARE(answer.at("isNew"), json({false, true, false}));
        QCOMPARE(answer.at("texts")[1].get<std::string>(), kStats);
        QCOMPARE(answer.at("texts")[0].get<std::string>(), kMaps);
        answer = page.ask({{"do", "import"}, {"files", {{{"name", "letter.json"}, {"text", "{\"dear\": \"reader\"}"}}}}, {"inUse", {kMaps, kStats, kGames}}});
        QCOMPARE(q(answer.at("error")), "letter.json: not a Ring_PredictV2 data file. Expected a list of maps, zone statistics or recorded games");
    }

    // ---- Said aloud, and sent to the squad
    void theCallInWords() {
        Page page;
        const json odds = page.tap(1000, 900).at("view").at("odds");
        const json first = odds.at("spots")[0];
        const QString said = q(page.last.at("view").at("spoken")), sent = q(page.last.at("view").at("shared"));
        QVERIFY2(said.startsWith("Ring 2, E-District. "), qPrintable(said));
        QVERIFY2(said.contains(q(first.at("percent")).chopped(1) + " percent"), qPrintable(said));
        QVERIFY2(!said.contains("%"), qPrintable(said));
        QVERIFY2(sent.startsWith("Ring 2 on E-District: " + q(first.at("percent")) + " "), qPrintable(sent));
        QVERIFY2(sent.count("%") == qsizetype(odds.at("spots").size()), qPrintable(sent));
        // rings that contradict each other have no call
        page.ask({{"do", "stage"}, {"ring", 3}});
        page.tap(1500, 1500);
        QCOMPARE(q(page.last.at("view").at("spoken")), "");
        QCOMPARE(q(page.last.at("view").at("shared")), "");
    }

    // ---- Nothing the page sends can bring the module down
    void nonsenseIsAnswered_data() {
        QTest::addColumn<QByteArray>("request");
        QTest::newRow("no JSON") << QByteArray("{\"do\": ");
        QTest::newRow("nothing") << QByteArray();
        QTest::newRow("a list") << QByteArray("[1, 2]");
        QTest::newRow("no such request") << QByteArray("{\"do\": \"dance\"}");
        QTest::newRow("a number for a name") << QByteArray("{\"do\": 5}");
        QTest::newRow("a tap nowhere") << QByteArray("{\"do\": \"tap\"}");
        QTest::newRow("a map by name") << QByteArray("{\"do\": \"map\", \"index\": \"OLYMPUS\"}");
        QTest::newRow("no texts") << QByteArray("{\"do\": \"data\", \"texts\": []}");
    }
    void nonsenseIsAnswered() {
        QFETCH(QByteArray, request);
        Page page;
        const json answer = json::parse(page.odds.answer(request.toStdString()));
        QVERIFY2(answer.contains("error"), answer.dump().c_str());
        QCOMPARE(page.view().at("map").get<int>(), 0);
    }
    void beforeThereIsDataEverythingIsRefused() {
        web::Odds odds;
        for (const char* request : {"{\"do\": \"view\"}", "{\"do\": \"tap\", \"x\": 1, \"y\": 1}", "{\"do\": \"confirm\"}", "{\"do\": \"page\", \"map\": 0, \"poi\": 0}"})
            QVERIFY(json::parse(odds.answer(request)).contains("error"));
    }
};

QTEST_GUILESS_MAIN(WebTest)
#include "tst_web.moc"
