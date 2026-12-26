// The prediction engine: it must answer what Ring Predictor V1 answered (fixtures/engine_reference.json is
// V1's own output), follow zoneStats.json when that is edited, and cope with maps that have little or no data.
#include <QtTest>
#include <QFile>

#include <nlohmann/json.hpp>

#include "DataModels.h"
#include "PredictionEngine.h"

using namespace rp;
using json = nlohmann::json;

static std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}
static std::shared_ptr<const DataSet> shippedData() {
    static const auto data = std::make_shared<const DataSet>(parseDataSet(
        readFile(RP_DATA_DIR "/maps.json"), readFile(RP_DATA_DIR "/zoneStats.json"), readFile(RP_DATA_DIR "/recordedGames.json")));
    return data;
}
static double shareOf(const std::vector<LocationShare>& shares, const std::string& name) {
    for (const LocationShare& s : shares) if (s.name == name) return s.share;
    return 0;
}

class TestEngine : public QObject {
    Q_OBJECT

    // Compares every reference case with what the engine says. `tight` is for the engine run exactly as V1 ran.
    void compareWithV1(const PredictionEngine& engine, bool tight) {
        const json cases = json::parse(readFile(RP_FIXTURES_DIR "/engine_reference.json"));
        QVERIFY(cases.size() >= 45);
        const double pTol = tight ? 0.002 : 0.012, relTol = tight ? 0.004 : 0.03;
        for (const json& c : cases) {
            const std::string label = c["map"].get<std::string>() + " ring " + std::to_string(c["ring"].get<int>()) + " at " + std::to_string(c["x"].get<double>()) + "," + std::to_string(c["y"].get<double>());
            const int map = shippedData()->mapIndex(c["map"]);
            const Prediction p = engine.predict(map, c["ring"], c["x"], c["y"]);
            QCOMPARE(p.n, c["n"].get<int>());
            QCOMPARE(p.half, c["half"].get<int>());
            QCOMPARE(p.cell, c["cell"].get<double>());
            QVERIFY2(std::abs(p.limit - c["limit"].get<double>()) < 1e-9, label.c_str());
            QVERIFY2(p.games == c["games"].get<int>(), label.c_str());
            QVERIFY2(p.hasOdds() == c["hasOdds"].get<bool>(), label.c_str());
            if (!p.hasOdds()) { QVERIFY(p.spots.empty()); continue; }
            const double weight = c["weight"];
            QVERIFY2(std::abs(p.weight - weight) <= relTol * weight + 1e-9, qPrintable(QString("%1: weight %2 vs %3").arg(label.c_str()).arg(p.weight).arg(weight)));
            QVERIFY2(std::abs(p.out - c["out"].get<double>()) < pTol, label.c_str());
            QVERIFY2(std::abs(p.level50 - c["level50"].get<double>()) <= relTol * 2 * c["level50"].get<double>(), label.c_str());
            QVERIFY2(std::abs(p.level80 - c["level80"].get<double>()) <= relTol * 2 * c["level80"].get<double>(), label.c_str());
            QVERIFY2(p.spots.size() == c["spots"].size(), label.c_str());
            for (size_t k = 0; k < p.spots.size(); k++) {
                const json& s = c["spots"][k];
                const double off = std::hypot(p.spots[k].x - s["x"].get<double>(), p.spots[k].y - s["y"].get<double>());
                QVERIFY2(off <= (tight ? 0.01 : 1.5 * p.cell), qPrintable(QString("%1: spot %2 is %3 m off").arg(label.c_str()).arg(k + 1).arg(off)));
                QVERIFY2(std::abs(p.spots[k].p - s["p"].get<double>()) < pTol, qPrintable(QString("%1: spot %2 p %3 vs %4").arg(label.c_str()).arg(k + 1).arg(p.spots[k].p).arg(s["p"].get<double>())));
            }
            for (const json& h : c["heatAt"]) {
                const double want = h[2], got = p.heat[size_t(h[1].get<int>()) * p.n + h[0].get<int>()];
                QVERIFY2(std::abs(got - want) <= relTol * want + 1e-7, qPrintable(QString("%1: heat %2 vs %3").arg(label.c_str()).arg(got).arg(want)));
            }
        }
    }

private slots:
    void answersWhatV1AnsweredWhenRunTheSameWay() {
        PredictionEngine engine(shippedData());
        engine.setUseZoneStats(false);                 // V1 had no zoneStats.json: recorded games only
        compareWithV1(engine, true);
    }
    void shippedZoneStatsLeaveTheOddsWhereV1HadThem() {
        compareWithV1(PredictionEngine(shippedData()), false);
    }

    void oddsSumToOneAndSpotsComeBestFirst() {
        const PredictionEngine engine(shippedData());
        const MapInfo& m = shippedData()->maps[0];
        const Prediction p = engine.predict(0, 2, m.exampleRing.x, m.exampleRing.y);
        QVERIFY(p.hasOdds());
        double sum = 0;
        for (float v : p.heat) sum += v;
        QVERIFY(std::abs(sum - 1.0) < 1e-3);
        QCOMPARE(p.spots.size(), size_t(3));
        QVERIFY(p.spots[0].p >= p.spots[1].p && p.spots[1].p >= p.spots[2].p);
        QCOMPARE(p.gamesOnMap, 4022);
        // every spot lies where the ring can still close
        for (const Spot& s : p.spots) QVERIFY(std::hypot(s.x - p.x, s.y - p.y) <= p.reach + p.cell);
    }
    void aRingWhereNoGameEndedHasNoOddsAndNoSpots() {
        const PredictionEngine engine(shippedData());
        const Prediction p = engine.predict(0, 2, 30, 30);
        QVERIFY(!p.hasOdds());
        QVERIFY(p.spots.empty());
        QCOMPARE(p.games, 0);
        QVERIFY(engine.histogram(0, p).empty());
        QVERIFY(PredictionEngine::contour(p, 0.001).empty());
    }
    void badArgumentsGiveAnEmptyPredictionInsteadOfACrash() {
        const PredictionEngine engine(shippedData());
        QVERIFY(!engine.predict(-1, 2, 100, 100).hasOdds());
        QVERIFY(!engine.predict(99, 2, 100, 100).hasOdds());
        QVERIFY(!engine.predict(0, 1, 100, 100).hasOdds());
        QVERIFY(!engine.predict(0, 5, 100, 100).hasOdds());
        QVERIFY(!engine.predict(0, 2, std::nan(""), 100).hasOdds());
    }

    void histogramNamesLocationsAndSumsToOne() {
        const PredictionEngine engine(shippedData());
        const MapInfo& m = shippedData()->maps[0];
        const Prediction p = engine.predict(0, 2, m.exampleRing.x, m.exampleRing.y);
        const std::vector<LocationShare> h = engine.histogram(0, p);
        QVERIFY(h.size() >= 2);
        double sum = 0;
        for (size_t i = 0; i < h.size(); i++) {
            sum += h[i].share;
            QVERIFY(m.poiIndex(h[i].name) >= 0);
            if (i) QVERIFY(h[i - 1].share >= h[i].share);
        }
        QVERIFY(std::abs(sum - 1.0) < 1e-3);
        // the best spot's location is among the leading bars
        const std::string top = m.pois[assignPoi(m, p.spots[0].x, p.spots[0].y)].name;
        QVERIFY(shareOf(h, top) > 0.15);
    }
    void contoursCloseAroundTheLikeliestGround() {
        const PredictionEngine engine(shippedData());
        const MapInfo& m = shippedData()->maps[0];
        const Prediction p = engine.predict(0, 2, m.exampleRing.x, m.exampleRing.y);
        const auto half = PredictionEngine::contour(p, p.level50), most = PredictionEngine::contour(p, p.level80);
        QVERIFY(!half.empty() && !most.empty());
        bool holdsBest = false;
        for (const auto& loop : half) {
            QVERIFY(loop.size() >= 6);
            for (const Point& q : loop) QVERIFY(std::hypot(q.x - p.x, q.y - p.y) <= p.reach + 2 * p.cell);
            // the single likeliest cell is inside one of the "half of games" outlines
            size_t best = 0;
            for (size_t k = 1; k < p.heat.size(); k++) if (p.heat[k] > p.heat[best]) best = k;
            if (insidePolygon(loop, p.cellX(int(best % p.n)), p.cellY(int(best / p.n)))) holdsBest = true;
        }
        QVERIFY(holdsBest);
    }

    // ---- zoneStats.json steers the odds
    void raisingALocationsProbabilityMovesOddsTowardIt() {
        DataSet edited = *shippedData();
        const MapInfo& m = edited.maps[0];
        const PredictionEngine before(shippedData());
        const Prediction p0 = before.predict(0, 2, m.exampleRing.x, m.exampleRing.y);
        const std::vector<LocationShare> h0 = before.histogram(0, p0);
        QVERIFY(h0.size() >= 3);
        const std::string third = h0[2].name;                    // a location with some odds, but not the favorite
        for (ZoneStat& s : edited.stats) if (s.map == m.name && s.ring == 2 && s.poi == third) s.probability *= 6;
        const PredictionEngine after(std::make_shared<const DataSet>(edited));
        const std::vector<LocationShare> h1 = after.histogram(0, after.predict(0, 2, m.exampleRing.x, m.exampleRing.y));
        QVERIFY2(shareOf(h1, third) > shareOf(h0, third) * 1.5, qPrintable(QString("%1 -> %2").arg(shareOf(h0, third)).arg(shareOf(h1, third))));
    }
    void theRowsForTheRingThatWasPlacedAreTheOnesUsed() {
        DataSet edited = *shippedData();
        const MapInfo& m = edited.maps[0];
        const PredictionEngine before(shippedData());
        const std::string third = before.histogram(0, before.predict(0, 2, m.exampleRing.x, m.exampleRing.y))[2].name;
        for (ZoneStat& s : edited.stats) if (s.map == m.name && s.ring == 3 && s.poi == third) s.probability *= 6;   // Ring 3 rows only
        const PredictionEngine after(std::make_shared<const DataSet>(edited));
        const Prediction a = before.predict(0, 2, m.exampleRing.x, m.exampleRing.y), b = after.predict(0, 2, m.exampleRing.x, m.exampleRing.y);
        QCOMPARE(a.spots[0].p, b.spots[0].p);                    // Ring 2 odds untouched
    }
    void aMapWithStatisticsButNoRecordedGamesStillGetsOdds() {
        const std::string maps = R"([{"name": "NEW MAP", "sizeMeters": 2000, "ringRadiiMeters": [673.1, 330.2, 203.2, 101.6, 50.8],
            "pullCenter": {"x": 1000, "y": 1000}, "pois": [
            {"name": "North Yard", "x": 1000, "y": 800}, {"name": "South Yard", "x": 1000, "y": 1200}, {"name": "Far Camp", "x": 300, "y": 300}]}])";
        const std::string stats = R"([
            {"map": "NEW MAP", "ring": 2, "poi": "North Yard", "probability": 0.7, "sampleSize": 200},
            {"map": "NEW MAP", "ring": 2, "poi": "South Yard", "probability": 0.2, "sampleSize": 200},
            {"map": "NEW MAP", "ring": 2, "poi": "Far Camp", "probability": 0.1, "sampleSize": 200}])";
        const auto data = std::make_shared<const DataSet>(parseDataSet(maps, stats, ""));
        const PredictionEngine engine(data);
        const Prediction p = engine.predict(0, 2, 1000, 1000);
        QVERIFY(p.hasOdds());
        QVERIFY(!p.spots.empty());
        const std::vector<LocationShare> h = engine.histogram(0, p);
        QCOMPARE(QString::fromStdString(h[0].name), QString("North Yard"));
        QVERIFY(shareOf(h, "North Yard") > 2 * shareOf(h, "South Yard"));
        QCOMPARE(p.gamesOnMap, 200);
        QCOMPARE(p.games, 180);                                  // 70% + 20% of 200 games ended where this ring can still close
    }
    void aMapWithOnlyPlaceholderStatisticsHasNoOdds() {
        const std::string maps = R"([{"name": "BLANK", "pois": [{"name": "A", "x": 900, "y": 900}, {"name": "B", "x": 0, "y": 0}]}])";
        const std::string stats = R"([{"map": "BLANK", "ring": 2, "poi": "A", "probability": 0.00, "sampleSize": 0}])";
        const PredictionEngine engine(std::make_shared<const DataSet>(parseDataSet(maps, stats, "")));
        const Prediction p = engine.predict(0, 2, 900, 900);
        QVERIFY(!p.hasOdds());
        QCOMPARE(p.gamesOnMap, 0);
    }

    // ---- The port still earns V1's accuracy figures (Ring 3 and Ring 4 centers are in the recorded games)
    void leavingAGameOutAndPredictingItIsRightAboutAsOftenAsV1Measured() {
        const PredictionEngine engine(shippedData());
        const MapInfo& m = shippedData()->maps[0];
        const GameSet& set = *shippedData()->gamesFor(m.name);
        int right = 0, tested = 0;
        for (size_t i = 0; i < set.games.size(); i += 16) {       // every 16th game: about 250 of them
            const RecordedGame& g = set.games[i];
            const Prediction p = engine.predict(0, 3, g.endX + g.ring3dX, g.endY + g.ring3dY, int(i));
            tested++;
            if (!p.spots.empty() && std::hypot(p.spots[0].x - g.endX, p.spots[0].y - g.endY) <= stageTuning(3).spot) right++;
        }
        const double share = double(right) / tested;
        // V1 measured 51% on all 4,022 games; a sample of 250 has about 3 points of noise
        QVERIFY2(share > 0.40 && share < 0.62, qPrintable(QString("spot 1 right in %1% of %2 games").arg(share * 100).arg(tested)));
    }
    void predictingIsFastEnoughToFollowADrag() {
        const PredictionEngine engine(shippedData());
        const MapInfo& m = shippedData()->maps[0];
        engine.predict(0, 2, m.exampleRing.x, m.exampleRing.y);   // builds the tables
        QElapsedTimer t;
        t.start();
        for (int k = 0; k < 20; k++) engine.predict(0, 2, m.pullCenter.x + k * 7, m.pullCenter.y - k * 5);
        QVERIFY2(t.elapsed() < 20 * 60, qPrintable(QString("%1 ms for 20 predictions").arg(t.elapsed())));
    }
};

QTEST_GUILESS_MAIN(TestEngine)
#include "tst_engine.moc"
