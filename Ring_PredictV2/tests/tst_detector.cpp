// Reading the map and the rings off a screenshot. Two kinds of check on made-up screenshots (tests/SyntheticShot.h):
// the reader finds what was painted, and it finds what Ring Predictor V1's reader finds on the same picture
// (tests/fixtures/detector_reference.json, written by tools/make_detector_reference.js).
#include <QtTest>
#include <QElapsedTimer>
#include <QFile>

#include <cmath>
#include <nlohmann/json.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "DataModels.h"
#include "MapDetector.h"
#include "SyntheticShot.h"

using namespace rp;
using json = nlohmann::json;

static std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}

struct Painted {                    // one ring as it was painted: its number and its middle on the map, 0 to 1
    int n = 0;
    double u = 0, v = 0;
};

class TestDetector : public QObject {
    Q_OBJECT

    DataSet data_;
    std::vector<MapReference> references_;
    std::unique_ptr<MapDetector> detector_;
    json reference_;

    int mapIndex(const char* name) const { return data_.mapIndex(name); }
    const cv::Mat& tile(int map) const { return references_[size_t(map)].picture; }
    double meters(int map, double du, double dv) const { return std::hypot(du, dv) * data_.maps[size_t(map)].sizeMeters; }

    // A ring for the painter: where the map square puts it on the screen
    synthetic::Ring ring(const synthetic::Shot& s, int map, const Painted& p, const std::string& style = "both", size_t set = 0) const {
        synthetic::Ring r;
        r.on = true;
        r.n = p.n;
        r.cx2 = int(std::lround(2 * (s.x0 + p.u * s.side)));
        r.cy2 = int(std::lround(2 * (s.y0 + p.v * s.side)));
        r.r2 = int(std::lround(2 * references_[size_t(map)].ringRadii[set][size_t(p.n - 1)] * s.side));
        r.style = style;
        return r;
    }
    synthetic::Shot frame(int W, int H, int x0, int y0, int side) const {
        synthetic::Shot s;
        s.W = W; s.H = H; s.x0 = x0; s.y0 = y0; s.side = side;
        return s;
    }
    static const DetectedRing* ringNumber(const Detection& d, int n) {
        for (const DetectedRing& r : d.rings) if (r.n == n) return &r;
        return nullptr;
    }
    // The painted ring was found, with its middle within `within` meters
    void checkRing(const Detection& d, int map, const synthetic::Shot& s, const Painted& p, bool stormEdge, double within) {
        const DetectedRing* r = ringNumber(d, p.n);
        QVERIFY2(r, qPrintable(QString("Ring %1 was not found").arg(p.n)));
        const double off = meters(map, r->u - p.u, r->v - p.v);
        QVERIFY2(off < within, qPrintable(QString("Ring %1 is %2 m off").arg(p.n).arg(off, 0, 'f', 1)));
        QCOMPARE(r->stormEdge, stormEdge);
        // and it is marked at the right pixel of the picture
        const double pixels = std::hypot(r->x - (s.x0 + p.u * s.side), r->y - (s.y0 + p.v * s.side));
        const double drawnOff = pixels / s.side * data_.maps[size_t(map)].sizeMeters;
        QVERIFY2(drawnOff < within, qPrintable(QString("Ring %1 is drawn %2 pixels (%3 m) off").arg(p.n).arg(pixels, 0, 'f', 1).arg(drawnOff, 0, 'f', 1)));
    }

private slots:
    void initTestCase() {
        data_ = parseDataSet(readFile(RP_DATA_DIR "/maps.json"), readFile(RP_DATA_DIR "/zoneStats.json"), readFile(RP_DATA_DIR "/recordedGames.json"));
        references_ = mapReferences(data_, [](const std::string& file) { return cv::imread(std::string(RP_IMAGES_DIR "/") + file, cv::IMREAD_COLOR); });
        detector_ = std::make_unique<MapDetector>(references_);
        reference_ = json::parse(readFile(RP_FIXTURES_DIR "/detector_reference.json"));
    }

    void referencesComeFromTheDataFiles() {
        QCOMPARE(references_.size(), size_t(5));
        for (const MapReference& r : references_) {
            QCOMPARE(r.picture.cols, 512);
            QCOMPARE(r.picture.rows, 512);
            QCOMPARE(r.picture.type(), CV_8UC3);
        }
        const MapInfo& e = data_.maps[0];
        QCOMPARE(references_[0].ringRadii.size(), size_t(1));
        QVERIFY(std::abs(references_[0].ringRadii[0][1] - e.ringRadii[1] / e.sizeMeters) < 1e-12);
        QCOMPARE(references_[size_t(mapIndex("BROKEN MOON"))].ringRadii.size(), size_t(2));     // this season's sizes and the older ones
    }

    // ---- The same answers as V1's reader, picture by picture
    void readsWhatV1Reads_data() {
        QTest::addColumn<int>("at");
        for (size_t i = 0; i < reference_.size(); ++i) QTest::newRow(reference_[i]["name"].get<std::string>().c_str()) << int(i);
    }
    void readsWhatV1Reads() {
        QFETCH(int, at);
        const json& c = reference_[size_t(at)];
        const json& v1 = c["v1"];
        const std::string kind = c["kind"];
        cv::Mat shot;
        if (kind == "map") {
            synthetic::Shot s = frame(c["W"], c["H"], c["x0"], c["y0"], c["side"]);
            const auto ringOf = [](const json& j) {
                synthetic::Ring r;
                if (j.is_null()) return r;
                r.on = true; r.n = j["n"]; r.cx2 = j["cx2"]; r.cy2 = j["cy2"]; r.r2 = j["r2"];
                if (j.contains("style")) r.style = j["style"].get<std::string>();
                return r;
            };
            s.storm = ringOf(c["storm"]);
            s.next = ringOf(c["next"]);
            s.furniture = c["furniture"];
            s.clutter = c["clutter"];
            const cv::Mat& picture = tile(c["map"]);
            shot = synthetic::paint(s, c["rotate"].get<bool>() ? synthetic::upsideDown(picture) : picture);
        } else {
            shot = synthetic::paintOther(kind, c["W"], c["H"], c["seed"]);
        }

        const ShotReading got = detector_->readShot(shot);
        if (c["name"] == "a smooth gradient") {
            // V1 takes this picture for Broken Moon: its faint banding lines up with something by chance.
            // This reader asks for real detail under the match, so it finds no map here. It is the one place they differ.
            QCOMPARE(v1["map"].get<int>(), 2);
            QCOMPARE(got.map, -1);
            return;
        }
        QCOMPARE(got.map, v1["map"].get<int>());
        QVERIFY2(std::abs(got.strength - v1["sure"].get<double>()) < 0.01, qPrintable(QString("strength %1, V1 %2").arg(got.strength).arg(v1["sure"].get<double>())));
        if (got.map < 0) return;

        const json& fit = v1["fit"];
        QVERIFY2(std::abs(got.size / fit["size"].get<double>() - 1) < 0.004, qPrintable(QString("size %1").arg(got.size)));
        QVERIFY(std::abs(got.x - fit["x"].get<double>()) < 0.004);
        QVERIFY(std::abs(got.y - fit["y"].get<double>()) < 0.004);
        QVERIFY2(std::abs(got.stormShare - v1["storm"].get<double>()) < 0.01, qPrintable(QString("storm %1").arg(got.stormShare)));

        const json& rings = v1["rings"];
        QCOMPARE(got.rings.size(), rings.size());
        for (size_t i = 0; i < rings.size(); ++i) {
            const DetectedRing& r = got.rings[i];
            const json& want = rings[i];
            QCOMPARE(r.n, want["n"].get<int>());
            QCOMPARE(r.stormEdge, want["closed"].get<bool>());
            const double off = meters(got.map, r.u - want["u"].get<double>(), r.v - want["v"].get<double>());
            QVERIFY2(off < 6, qPrintable(QString("Ring %1 is %2 m from where V1 puts it").arg(r.n).arg(off, 0, 'f', 1)));
            QVERIFY2(std::abs(r.r - want["r"].get<double>()) < 1.0, qPrintable(QString("radius %1, V1 %2").arg(r.r).arg(want["r"].get<double>())));
            QVERIFY2(std::abs(r.score / want["score"].get<double>() - 1) < 0.12, qPrintable(QString("score %1, V1 %2").arg(r.score).arg(want["score"].get<double>())));
        }
    }

    // ---- A capture of the whole screen, at the size a screen has
    void fullScreenCapturesAreRead_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<int>("closed");      // number of the ring the storm has reached; 0 for none
        QTest::addColumn<double>("cu"); QTest::addColumn<double>("cv");
        QTest::addColumn<int>("next");
        QTest::addColumn<double>("nu"); QTest::addColumn<double>("nv");
        QTest::newRow("e-district, rings 1 and 2") << "E-DISTRICT" << 1 << .52 << .50 << 2 << .60 << .44;
        QTest::newRow("olympus, rings 2 and 3") << "OLYMPUS" << 2 << .48 << .55 << 3 << .51 << .52;
        QTest::newRow("broken moon, rings 3 and 4") << "BROKEN MOON" << 3 << .42 << .47 << 4 << .44 << .45;
        QTest::newRow("storm point, ring 1 before the storm") << "STORM POINT" << 0 << 0. << 0. << 1 << .50 << .47;
        QTest::newRow("world's edge, rings 2 and 3") << "WORLD'S EDGE" << 2 << .50 << .56 << 3 << .47 << .58;
    }
    void fullScreenCapturesAreRead() {
        QFETCH(QString, map); QFETCH(int, closed); QFETCH(double, cu); QFETCH(double, cv); QFETCH(int, next); QFETCH(double, nu); QFETCH(double, nv);
        const int m = mapIndex(map.toUtf8().constData());
        synthetic::Shot s = frame(1920, 1080, 420, 0, 1080);
        s.furniture = true;
        if (closed) s.storm = ring(s, m, {closed, cu, cv});
        s.next = ring(s, m, {next, nu, nv});
        const Detection d = detector_->detect(synthetic::paint(s, tile(m)));

        QVERIFY(d.found());
        QCOMPARE(d.mapIndex, m);
        QVERIFY2(d.strength > 0.5, qPrintable(QString::number(d.strength)));
        // the part of the capture that shows the map
        QVERIFY2(std::abs(d.panel.x - 420) <= 12 && std::abs(d.panel.y) <= 12 && std::abs(d.panel.width - 1080) <= 16 && std::abs(d.panel.height - 1080) <= 16,
                 qPrintable(QString("panel %1,%2 %3x%4").arg(d.panel.x).arg(d.panel.y).arg(d.panel.width).arg(d.panel.height)));
        QCOMPARE(int(d.rings.size()), closed ? 2 : 1);
        if (closed) checkRing(d, m, s, {closed, cu, cv}, true, 40);
        checkRing(d, m, s, {next, nu, nv}, false, 40);
    }
    void theNewestRingIsTheLastOneListed() {
        const int m = mapIndex("OLYMPUS");
        synthetic::Shot s = frame(1920, 1080, 420, 0, 1080);
        s.storm = ring(s, m, {2, .48, .55});
        s.next = ring(s, m, {3, .51, .52});
        const Detection d = detector_->detect(synthetic::paint(s, tile(m)));
        QCOMPARE(int(d.rings.size()), 2);
        QCOMPARE(d.rings.front().n, 2);
        QCOMPARE(d.rings.back().n, 3);
    }
    void aZoomedInMapFillsThePanel() {
        const int m = mapIndex("OLYMPUS");
        synthetic::Shot s = frame(1920, 1080, -540, -990, 2700);
        s.storm = ring(s, m, {2, .52, .56});
        s.next = ring(s, m, {3, .55, .58});
        const Detection d = detector_->detect(synthetic::paint(s, tile(m)));
        QCOMPARE(d.mapIndex, m);
        QCOMPARE(d.panel, cv::Rect(0, 0, 1920, 1080));
        checkRing(d, m, s, {2, .52, .56}, true, 40);
        checkRing(d, m, s, {3, .55, .58}, false, 40);
    }
    void picturesWithFourChannelsOrNoColorAreAccepted() {
        const int m = mapIndex("E-DISTRICT");
        const synthetic::Shot s = frame(1280, 720, 280, 0, 720);
        const cv::Mat bgr = synthetic::paint(s, tile(m));
        cv::Mat bgra, gray;
        cv::cvtColor(bgr, bgra, cv::COLOR_BGR2BGRA);
        cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
        QCOMPARE(detector_->detect(bgra).mapIndex, m);
        QCOMPARE(detector_->detect(gray).mapIndex, m);
    }

    // ---- A map that is small in the picture: the reader looks closer where it seems to be
    void aMapInAWindowOnABigScreenIsFound() {
        const int m = mapIndex("STORM POINT");
        synthetic::Shot s = frame(2560, 1440, 1180, 420, 640);
        s.storm = ring(s, m, {1, .50, .50});
        s.next = ring(s, m, {2, .52, .46});
        const Detection d = detector_->detect(synthetic::paint(s, tile(m)));
        QCOMPARE(d.mapIndex, m);
        QVERIFY2(std::abs(d.panel.x - 1180) <= 10 && std::abs(d.panel.y - 420) <= 10 && std::abs(d.panel.width - 640) <= 12,
                 qPrintable(QString("panel %1,%2 %3x%4").arg(d.panel.x).arg(d.panel.y).arg(d.panel.width).arg(d.panel.height)));
        checkRing(d, m, s, {1, .50, .50}, true, 40);
        checkRing(d, m, s, {2, .52, .46}, false, 40);
    }
    void anUltrawideScreenIsRead() {
        const int m = mapIndex("WORLD'S EDGE");
        synthetic::Shot s = frame(3440, 1440, 1000, 0, 1440);
        s.storm = ring(s, m, {2, .50, .56});
        s.next = ring(s, m, {3, .47, .58});
        const Detection d = detector_->detect(synthetic::paint(s, tile(m)));
        QCOMPARE(d.mapIndex, m);
        checkRing(d, m, s, {2, .50, .56}, true, 40);
        checkRing(d, m, s, {3, .47, .58}, false, 40);
    }
    void twoScreensInOnePictureAreRead() {
        const int m = mapIndex("E-DISTRICT");
        synthetic::Shot s = frame(3840, 1080, 420, 0, 1080);          // the game on the left screen, nothing on the right
        s.storm = ring(s, m, {2, .45, .50});
        s.next = ring(s, m, {3, .47, .47});
        const Detection d = detector_->detect(synthetic::paint(s, tile(m)));
        QCOMPARE(d.mapIndex, m);
        checkRing(d, m, s, {3, .47, .47}, false, 40);
    }

    // ---- Pictures without a map
    void picturesWithoutAMapGiveNoMap_data() {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<int>("W"); QTest::addColumn<int>("H");
        QTest::newRow("noise") << "noise" << 1920 << 1080;
        QTest::newRow("a smooth gradient") << "gradient" << 1920 << 1080;
        QTest::newRow("a desktop with windows") << "desktop" << 1920 << 1080;
        QTest::newRow("a desktop on two screens") << "desktop" << 3840 << 1080;
        QTest::newRow("a black screen") << "black" << 1920 << 1080;
        QTest::newRow("a map turned upside down") << "upside down" << 1920 << 1080;
        QTest::newRow("a tiny picture") << "noise" << 12 << 9;
    }
    void picturesWithoutAMapGiveNoMap() {
        QFETCH(QString, kind); QFETCH(int, W); QFETCH(int, H);
        cv::Mat shot;
        if (kind == "black") shot = cv::Mat(H, W, CV_8UC3, cv::Scalar(0, 0, 0));
        else if (kind == "upside down") shot = synthetic::paint(frame(W, H, 420, 0, 1080), synthetic::upsideDown(tile(mapIndex("OLYMPUS"))));
        else shot = synthetic::paintOther(kind.toStdString(), W, H, 11);
        const Detection d = detector_->detect(shot);
        QVERIFY2(!d.found(), qPrintable(QString("took it for map %1 with strength %2").arg(d.mapIndex).arg(d.strength)));
        QVERIFY(d.rings.empty());
    }
    void anEmptyPictureGivesNoMap() {
        QVERIFY(!detector_->detect(cv::Mat()).found());
    }
    void aMapWithoutAPictureIsNeverTheAnswer() {
        std::vector<MapReference> some = references_;
        const int m = mapIndex("OLYMPUS");
        some[size_t(m)].picture = cv::Mat();
        const MapDetector fewer(some);
        const cv::Mat shot = synthetic::paint(frame(1280, 720, 280, 0, 720), tile(m));
        QVERIFY(!fewer.detect(shot).found());
        QVERIFY(!MapDetector({}).detect(shot).found());                     // no maps at all
        QCOMPARE(detector_->detect(shot).mapIndex, m);
    }

    // ---- What the confirmation card says about how sure the reading is
    void confidenceLevelsFollowTheStrengthOfTheMatch() {
        QCOMPARE(mapConfidence(MapDetector::kAccept), Confidence::Low);
        QCOMPARE(mapConfidence(0.30), Confidence::Medium);
        QCOMPARE(mapConfidence(0.60), Confidence::High);
        QCOMPARE(ringConfidence(1.0), Confidence::Low);
        QCOMPARE(ringConfidence(2.5), Confidence::Medium);
        QCOMPARE(ringConfidence(6.0), Confidence::High);
    }

    void aFullScreenCaptureIsReadInGoodTime() {
        const int m = mapIndex("E-DISTRICT");
        synthetic::Shot s = frame(1920, 1080, 420, 0, 1080);
        s.storm = ring(s, m, {2, .45, .50});
        s.next = ring(s, m, {3, .47, .47});
        const cv::Mat shot = synthetic::paint(s, tile(m));
        QElapsedTimer t;
        t.start();
        QVERIFY(detector_->detect(shot).found());
        qInfo("a 1920 x 1080 capture took %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 10000);
    }
};

QTEST_GUILESS_MAIN(TestDetector)
#include "tst_detector.moc"
