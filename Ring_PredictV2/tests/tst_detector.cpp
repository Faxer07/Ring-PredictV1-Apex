// Which map is on a screen, and where: every map, in every shape and size of screen, zoomed in, half hidden, and screens
// with no map on them. The screens are painted the way the game draws them; tst_realscreens has real ones, and tst_rings
// is about the rings.
#include <QtTest>

#include "MapKit.h"

using namespace rp;
using gamescreen::Scene;
using mapkit::apart;
using mapkit::withHole;

class TestDetector : public QObject {
    Q_OBJECT

    std::unique_ptr<mapkit::Kit> kit_;

    // The map was found where it was painted
    void checkPlace(const Detection& d, int map, const gamescreen::Painted& painted) {
        QVERIFY2(d.found(), qPrintable(QString("no map (strength %1)").arg(d.strength)));
        QCOMPARE(d.mapIndex, map);
        QVERIFY2(apart(d.map, painted.map) < std::max(1.0, .004 * painted.map.height),
                 qPrintable(QString("the map is at %1, %2 with %3 by %4 pixels").arg(d.map.x).arg(d.map.y).arg(d.map.width).arg(d.map.height)));
        // zoomed in, the panel's edge is known to a few pixels of the 512 the map is laid out on
        QVERIFY2(apart(d.panel, painted.panel) < std::max(.02 * painted.panel.width, 5 * painted.map.width / 512),
                 qPrintable(QString("the panel is at %1, %2 with %3 by %4 pixels").arg(d.panel.x).arg(d.panel.y).arg(d.panel.width).arg(d.panel.height)));
    }
    // A screen in the middle of a match: Ring 1 has closed, Ring 2 is next
    Scene inTheMatch(int map) const {
        Scene s;
        s.storm = kit_->ring(map, 1, .48, .54);
        s.next = kit_->ring(map, 2, .52, .47);
        s.player = {.40, .60};
        return s;
    }

private slots:
    void initTestCase() { kit_ = std::make_unique<mapkit::Kit>(); }

    // ---- What screens are compared with
    void referencesComeFromTheDataFiles() {
        QCOMPARE(kit_->references.size(), size_t(5));
        for (size_t m = 0; m < 5; m++) {
            const MapReference& r = kit_->references[m];
            const MapInfo& info = kit_->data.maps[m];
            QCOMPARE(r.pictures.size(), 1 + info.otherMatchImages.size());
            for (const cv::Mat& p : r.pictures) QVERIFY(p.size() == cv::Size(512, 512) && p.type() == CV_8UC3);
            QCOMPARE(r.ringRadii.size(), 1 + info.otherRingRadii.size());
            QVERIFY(std::abs(r.ringRadii[0][1] - info.ringRadii[1] / info.sizeMeters) < 1e-12);
        }
        QCOMPARE(kit_->references[size_t(kit_->map("WORLD'S EDGE"))].pictures.size(), size_t(2));         // before and after it was redrawn
    }
    void aPictureThatCannotBeReadIsLeftOut() {
        const std::vector<MapReference> some = mapReferences(kit_->data, [](const std::string& file) {
            return file == "match-worlds-edge.webp" ? cv::Mat() : cv::Mat(300, 300, CV_8UC4, cv::Scalar(9, 9, 9, 255));
        });
        QCOMPARE(some[size_t(kit_->map("WORLD'S EDGE"))].pictures.size(), size_t(1));
        QCOMPARE(some[0].pictures.size(), size_t(1));
        QCOMPARE(some[0].pictures[0].cols, 512);
        QCOMPARE(some[0].pictures[0].type(), CV_8UC3);
    }

    // ---- Every map, on screens of every shape
    void everyMapIsFound_data() {
        QTest::addColumn<QString>("map");
        for (const MapInfo& m : kit_->data.maps) QTest::newRow(m.name.c_str()) << QString::fromStdString(m.name);
    }
    void everyMapIsFound() {
        QFETCH(QString, map);
        const int m = kit_->map(map.toUtf8().constData());
        const auto painted = kit_->paint(m, inTheMatch(m));
        const Detection d = kit_->detector.detect(painted.picture);
        checkPlace(d, m, painted);
        QCOMPARE(mapConfidence(d.strength), Confidence::High);
        QCOMPARE(d.hidden, 0.0);
    }
    void screensOfEveryShapeAreRead_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("shape");                                          // what the game renders at
        QTest::newRow("1280 by 720") << "OLYMPUS" << QSize(1280, 720) << 0.;
        QTest::newRow("2560 by 1440") << "E-DISTRICT" << QSize(2560, 1440) << 0.;
        QTest::newRow("3840 by 2160") << "STORM POINT" << QSize(3840, 2160) << 0.;
        QTest::newRow("16 to 10") << "BROKEN MOON" << QSize(1920, 1200) << 0.;
        QTest::newRow("21 to 9") << "WORLD'S EDGE" << QSize(3440, 1440) << 0.;
        QTest::newRow("32 to 9") << "OLYMPUS" << QSize(5120, 1440) << 0.;
        QTest::newRow("4 to 3, not stretched") << "E-DISTRICT" << QSize(1440, 1080) << 0.;
        QTest::newRow("4 to 3 stretched to 16 to 9") << "OLYMPUS" << QSize(1920, 1080) << 4 / 3.;
        QTest::newRow("5 to 4 stretched to 16 to 9") << "BROKEN MOON" << QSize(1920, 1080) << 5 / 4.;
        QTest::newRow("16 to 10 stretched to 16 to 9") << "E-DISTRICT" << QSize(1920, 1080) << 1.6;
        QTest::newRow("4 to 3 stretched to 21 to 9") << "STORM POINT" << QSize(2560, 1080) << 4 / 3.;
    }
    void screensOfEveryShapeAreRead() {
        QFETCH(QString, map); QFETCH(QSize, size); QFETCH(double, shape);
        const int m = kit_->map(map.toUtf8().constData());
        Scene s = inTheMatch(m);
        s.W = size.width();
        s.H = size.height();
        s.shape = shape;
        const auto painted = kit_->paint(m, s);
        const Detection d = kit_->detector.detect(painted.picture);
        checkPlace(d, m, painted);
        QVERIFY2(d.rings.size() == 2, qPrintable(mapkit::listed(d)));
    }
    void theGameInAWindowIsFound_data() {
        QTest::addColumn<QSize>("desktop");
        QTest::addColumn<QRect>("window");
        QTest::newRow("half of a 1440p screen") << QSize(2560, 1440) << QRect(1180, 300, 1280, 720);
        QTest::newRow("a quarter of a 4K screen") << QSize(3840, 2160) << QRect(150, 220, 1280, 720);
        QTest::newRow("one of two screens") << QSize(3840, 1080) << QRect(1920, 0, 1920, 1080);
    }
    void theGameInAWindowIsFound() {
        QFETCH(QSize, desktop); QFETCH(QRect, window);
        const int m = kit_->map("E-DISTRICT");
        Scene s = inTheMatch(m);
        s.W = desktop.width();
        s.H = desktop.height();
        s.window = {window.x(), window.y(), window.width(), window.height()};
        const auto painted = kit_->paint(m, s);
        const Detection d = kit_->detector.detect(painted.picture);
        checkPlace(d, m, painted);
        QVERIFY2(d.rings.size() == 2, qPrintable(mapkit::listed(d)));
    }
    void aZoomedMapIsFoundWithThePartThatShows_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<double>("zoom");
        QTest::addColumn<double>("u"); QTest::addColumn<double>("v");
        QTest::newRow("one notch") << "STORM POINT" << 1.2247 << .5 << .5;
        QTest::newRow("two notches, to the left") << "WORLD'S EDGE" << 1.5 << .40 << .55;
        QTest::newRow("four notches") << "OLYMPUS" << 2.25 << .52 << .48;
        QTest::newRow("six notches") << "E-DISTRICT" << 3.375 << .55 << .50;
    }
    void aZoomedMapIsFoundWithThePartThatShows() {
        QFETCH(QString, map); QFETCH(double, zoom); QFETCH(double, u); QFETCH(double, v);
        const int m = kit_->map(map.toUtf8().constData());
        Scene s = inTheMatch(m);
        s.zoom = zoom;
        s.middle = {u, v};
        const auto painted = kit_->paint(m, s);
        checkPlace(kit_->detector.detect(painted.picture), m, painted);
    }

    // ---- Pictures of other kinds
    void aPictureOfThePanelAloneIsRead() {
        const int m = kit_->map("BROKEN MOON");
        const auto painted = kit_->paint(m, inTheMatch(m));
        const Detection d = kit_->detector.detect(painted.picture(cv::Rect(painted.panel)).clone());
        QCOMPARE(d.mapIndex, m);
        QCOMPARE(d.panel, cv::Rect(0, 0, int(painted.panel.width), int(painted.panel.height)));
        QCOMPARE(int(d.rings.size()), 2);
    }
    void picturesWithFourChannelsOrNoColorAreAccepted() {
        const int m = kit_->map("E-DISTRICT");
        const cv::Mat bgr = kit_->paint(m, Scene{}).picture;
        cv::Mat bgra, gray;
        cv::cvtColor(bgr, bgra, cv::COLOR_BGR2BGRA);
        cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
        QCOMPARE(kit_->detector.detect(bgra).mapIndex, m);
        QCOMPARE(kit_->detector.detect(gray).mapIndex, m);
        QVERIFY(!kit_->detector.detect(cv::Mat(400, 400, CV_16UC3, cv::Scalar::all(900))).found());        // no kind it knows
    }
    void aDarkOrABrightScreenIsRead_data() {
        QTest::addColumn<double>("gamma");
        QTest::newRow("dark") << 1.5;
        QTest::newRow("bright") << .65;
    }
    void aDarkOrABrightScreenIsRead() {
        QFETCH(double, gamma);
        const int m = kit_->map("STORM POINT");
        const auto painted = kit_->paint(m, inTheMatch(m));
        cv::Mat shot;
        painted.picture.convertTo(shot, CV_32F, 1 / 255.);
        cv::pow(shot, gamma, shot);
        shot.convertTo(shot, CV_8U, 255);
        checkPlace(kit_->detector.detect(shot), m, painted);
    }

    // ---- Parts of a picture that are known to be hidden: this app's own window in front of the game's map
    void aMapBehindAWindowIsFoundByWhatShows() {
        const int m = kit_->map("WORLD'S EDGE");
        const auto painted = kit_->paint(m, inTheMatch(m));
        const cv::Rect window(-420, 266, 1288, 754), panel(painted.panel);
        const Detection d = kit_->detector.detect(withHole(painted.picture, window));
        QCOMPARE(d.mapIndex, m);
        QVERIFY(apart(d.map, painted.map) < 5);
        const double hidden = double((window & panel).area()) / panel.area();
        QVERIFY2(std::abs(d.hidden - hidden) < .02, qPrintable(QString("%1 of the map is hidden, not %2").arg(hidden).arg(d.hidden)));
    }
    void anEdgeOfTheMapUnderAWindowIsStillItsEdge_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<QRect>("window");
        QTest::newRow("bottom") << "E-DISTRICT" << QRect(204, 540, 1288, 754);
        QTest::newRow("bottom, almost half") << "OLYMPUS" << QRect(300, 500, 1300, 700);
        QTest::newRow("left side") << "WORLD'S EDGE" << QRect(-500, 100, 1288, 754);
        QTest::newRow("right side") << "BROKEN MOON" << QRect(1180, 60, 1288, 900);
        QTest::newRow("top") << "STORM POINT" << QRect(330, -300, 1288, 754);
    }
    void anEdgeOfTheMapUnderAWindowIsStillItsEdge() {
        QFETCH(QString, map); QFETCH(QRect, window);
        const int m = kit_->map(map.toUtf8().constData());
        const auto painted = kit_->paint(m, Scene{});
        const cv::Rect hole(window.x(), window.y(), window.width(), window.height()), panel(painted.panel);
        const Detection d = kit_->detector.detect(withHole(painted.picture, hole));
        QCOMPARE(d.mapIndex, m);
        const double hidden = double((hole & panel).area()) / panel.area();
        QVERIFY2(std::abs(d.hidden - hidden) < .02, qPrintable(QString("%1 of the map is hidden, not %2").arg(hidden).arg(d.hidden)));
        QVERIFY2(apart(d.panel, painted.panel) < .02 * painted.panel.width, qPrintable(QString("the panel is at %1, %2 with %3 by %4 pixels").arg(d.panel.x).arg(d.panel.y).arg(d.panel.width).arg(d.panel.height)));
    }

    void aPictureCutOutOfAZoomedInMapIsNotTheWholeMap() {
        const int m = kit_->map("OLYMPUS");
        Scene s;
        s.zoom = 1.5;
        s.middle = {.55, .52};
        const auto painted = kit_->paint(m, s);
        const Detection d = kit_->detector.detect(painted.picture(cv::Rect(painted.panel)).clone());
        QCOMPARE(d.mapIndex, m);
        QCOMPARE(d.hidden, 0.0);
        QVERIFY2(std::abs(d.panel.width / d.map.width - 1 / s.zoom) < .02, qPrintable(QString::number(d.panel.width / d.map.width)));
    }
    void withoutTransparentPartsNothingIsHidden() {
        const cv::Mat bgr = kit_->paint(kit_->map("E-DISTRICT"), Scene{}).picture;
        QCOMPARE(kit_->detector.detect(withHole(bgr, cv::Rect())).hidden, 0.0);
    }
    void aPictureThatIsAllHiddenGivesNoMap() {
        const cv::Mat bgr = kit_->paint(kit_->map("E-DISTRICT"), Scene{}).picture;
        QVERIFY(!kit_->detector.detect(withHole(bgr, cv::Rect(0, 0, bgr.cols, bgr.rows))).found());
    }

    // ---- Pictures without a map
    void picturesWithoutAMapGiveNoMap_data() {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QSize>("size");
        QTest::newRow("noise") << "noise" << QSize(1280, 720);
        QTest::newRow("a smooth gradient") << "gradient" << QSize(1920, 1080);
        QTest::newRow("a desktop with windows") << "desktop" << QSize(1920, 1080);
        QTest::newRow("a desktop on two screens") << "desktop" << QSize(3840, 1080);
        QTest::newRow("the game without its map") << "game" << QSize(1920, 1080);
        QTest::newRow("a black screen") << "black" << QSize(1920, 1080);
        QTest::newRow("a tiny picture") << "noise" << QSize(12, 9);
        QTest::newRow("a single line") << "noise" << QSize(900, 1);
    }
    void picturesWithoutAMapGiveNoMap() {
        QFETCH(QString, kind); QFETCH(QSize, size);
        const cv::Mat shot = kind == "black" ? cv::Mat(size.height(), size.width(), CV_8UC3, cv::Scalar(0, 0, 0)) : gamescreen::paintOther(kind.toStdString(), size.width(), size.height(), 11);
        const Detection d = kit_->detector.detect(shot);
        QVERIFY2(!d.found(), qPrintable(QString("took it for map %1 with strength %2").arg(d.mapIndex).arg(d.strength)));
        QVERIFY(d.rings.empty() && d.panel.empty() && d.map.empty());
    }
    void aSmallPictureOfAMapIsNotTheGames() {
        // on a web page, say: too small to read a ring off, and the game's own map is never this small
        const int m = kit_->map("OLYMPUS");
        cv::Mat page = gamescreen::paintOther("desktop", 1920, 1080, 4), small;
        cv::resize(kit_->references[size_t(m)].pictures[0], small, cv::Size(180, 180), 0, 0, cv::INTER_AREA);
        small.copyTo(page(cv::Rect(700, 300, 180, 180)));
        QVERIFY(!kit_->detector.detect(page).found());
    }
    void anEmptyPictureGivesNoMap() { QVERIFY(!kit_->detector.detect(cv::Mat()).found()); }
    // A map the reader has no picture of, a new one say, is not taken for one it knows
    void aMapWithoutAPictureIsNeverTheAnswer_data() { everyMapIsFound_data(); }
    void aMapWithoutAPictureIsNeverTheAnswer() {
        QFETCH(QString, map);
        const int m = kit_->map(map.toUtf8().constData());
        std::vector<MapReference> some = kit_->references;
        some[size_t(m)].pictures.clear();
        const Detection d = MapDetector(some).detect(kit_->paint(m, inTheMatch(m)).picture);
        QVERIFY2(!d.found(), qPrintable(QString("took it for map %1 with strength %2").arg(d.mapIndex).arg(d.strength)));
    }
    void withoutAnyMapsThereIsNoAnswer() { QVERIFY(!MapDetector({}).detect(kit_->paint(0, Scene{}).picture).found()); }

    // ---- What the confirmation card says about how sure the reading is
    void confidenceLevelsFollowTheStrengthOfTheMatch() {
        QCOMPARE(mapConfidence(MapDetector::kAccept), Confidence::Low);
        QCOMPARE(mapConfidence(0.30), Confidence::Medium);
        QCOMPARE(mapConfidence(0.60), Confidence::High);
        QCOMPARE(ringConfidence(1.0), Confidence::Low);
        QCOMPARE(ringConfidence(1.8), Confidence::Medium);
        QCOMPARE(ringConfidence(3.0), Confidence::High);
    }

    void aFullScreenCaptureIsReadInGoodTime() {
        const int m = kit_->map("E-DISTRICT");
        const cv::Mat shot = kit_->paint(m, inTheMatch(m)).picture;
        QElapsedTimer t;
        t.start();
        QVERIFY(kit_->detector.detect(shot).found());
        qInfo("a 1920 x 1080 capture took %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 8000);
    }
};

QTEST_GUILESS_MAIN(TestDetector)
#include "tst_detector.moc"
