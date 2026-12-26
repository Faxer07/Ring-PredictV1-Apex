// The map panel: what it shows, and what taps, drags and keys do to the rings.
#include <QtTest>

#include <QApplication>
#include <QTemporaryDir>

#include "GameState.h"
#include "MapPictures.h"
#include "MapRenderer.h"
#include "Theme.h"

using namespace rp;

namespace {

std::string readText(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll().toStdString();
}
bool reddish(const QColor& c) { return c.red() > 180 && c.green() < 90 && c.blue() < 90; }
bool whitish(const QColor& c) { return c.red() > 190 && c.green() > 190 && c.blue() > 190; }

} // namespace

class TestMapRenderer : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;

    struct Panel {
        std::unique_ptr<GameState> state;
        std::unique_ptr<MapPictures> pictures;
        std::unique_ptr<MapRenderer> map;
    };
    Panel panel(int side = 600) {
        Panel p;
        p.state = std::make_unique<GameState>(data_);
        p.pictures = std::make_unique<MapPictures>();
        p.map = std::make_unique<MapRenderer>(p.state.get(), p.pictures.get());
        p.map->setAnimated(false);
        p.map->resize(side, side);
        p.map->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(p.map.get())); }();
        return p;
    }
    static QPoint at(const MapRenderer& map, double x, double y) { return map.toWidget(x, y).toPoint(); }

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
        QCOMPARE(int(data_->maps.size()), 5);
    }

    // ---- Pictures

    void everyMapHasItsPictureBuiltIn() {
        MapPictures pictures;
        for (const MapInfo& m : data_->maps) {
            const QList<QImage>& art = pictures.art(m);
            QVERIFY2(!art.isEmpty(), m.name.c_str());
            QCOMPARE(art.first().size(), QSize(2048, 2048));
            QVERIFY(art.size() >= 3);                                    // smaller copies, for showing the whole map without shimmer
            QCOMPARE(art.at(1).width(), 1024);
            QCOMPARE(art.at(2).width(), 512);
            const QImage small = pictures.thumbnail(m, 96);
            QCOMPARE(small.size(), QSize(96, 96));
            const cv::Mat match = pictures.matchPicture(m.matchImage);
            QCOMPARE(match.cols, 512);
            QCOMPARE(match.rows, 512);
            QCOMPARE(match.channels(), 3);
        }
    }

    void aPictureInTheDataFolderWinsOverTheBuiltInOne() {
        QTemporaryDir dir;
        QImage mine(64, 64, QImage::Format_RGB32);
        mine.fill(QColor(10, 200, 30));
        QVERIFY(mine.save(dir.filePath("map-e-district.png")));
        MapInfo m = data_->maps[0];
        m.image = "map-e-district.png";
        MapPictures pictures(dir.path());
        const QList<QImage>& art = pictures.art(m);
        QVERIFY(!art.isEmpty());
        QCOMPARE(art.first().size(), QSize(64, 64));
        QCOMPARE(art.first().pixelColor(5, 5), QColor(10, 200, 30));
    }

    void aMissingOrBrokenPictureGivesNone() {
        QTemporaryDir dir;
        QFile junk(dir.filePath("junk.webp"));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("not a picture");
        junk.close();
        MapPictures pictures(dir.path());
        MapInfo m = data_->maps[0];
        m.image = "nowhere.webp";
        QVERIFY(pictures.art(m).isEmpty());
        m.image = "junk.webp";
        QVERIFY(pictures.art(m).isEmpty());
        m.image = "../maps.json";                                        // a file name, never a path out of the folder
        QVERIFY(pictures.art(m).isEmpty());
        QVERIFY(pictures.matchPicture("nowhere.webp").empty());
        QVERIFY(pictures.thumbnail(m, 96).isNull());
    }

    // ---- Views

    void theWholeMapShowsAtFirst() {
        Panel p = panel();
        const MapInfo& m = *p.state->map();
        QCOMPARE(p.map->view().x, m.viewCenter.x);
        QCOMPARE(p.map->view().y, m.viewCenter.y);
        QCOMPARE(p.map->view().span, m.viewSpan);
        QVERIFY(!p.map->isZoomedIn());
        QVERIFY(p.map->canZoom());                                       // on the example ring
        // the middle of the view is the middle of the panel, and a map meter is the same number of pixels both ways
        QCOMPARE(p.map->toWidget(m.viewCenter.x, m.viewCenter.y), QPointF(300, 300));
        const QPointF a = p.map->toWidget(100, 100), b = p.map->toWidget(200, 300);
        QVERIFY(std::abs((b.x() - a.x()) * 2 - (b.y() - a.y())) < 1e-6);
        const Point back = p.map->toMap(p.map->toWidget(812.5, 1410.25));
        QVERIFY(std::abs(back.x - 812.5) < 1e-6 && std::abs(back.y - 1410.25) < 1e-6);
    }

    void theScaleBarReads250MOnEveryWholeMap() {
        Panel p = panel();
        for (int i = 0; i < 5; i++) {
            p.state->setMap(i);
            QCOMPARE(p.map->scaleLabel(), QString("250 M"));
        }
    }

    void theScaleBarShrinksWithTheView() {
        QCOMPARE(MapRenderer::scaleUnit(2100), 250);
        QCOMPARE(MapRenderer::scaleUnit(1501), 250);
        QCOMPARE(MapRenderer::scaleUnit(1500), 100);
        QCOMPARE(MapRenderer::scaleUnit(746), 100);
        QCOMPARE(MapRenderer::scaleUnit(500), 50);
        QCOMPARE(MapRenderer::scaleUnit(251), 50);
        QCOMPARE(MapRenderer::scaleUnit(250), 25);
        QCOMPARE(MapRenderer::scaleUnit(80), 25);
        Panel p = panel();
        p.map->setZoomedIn(true);                                        // Ring 2 on E-District: 330.2 m x 2.26
        QCOMPARE(p.map->scaleLabel(), QString("100 M"));
    }

    void zoomingInCentersOnTheRing() {
        Panel p = panel();
        QSignalSpy zoomed(p.map.get(), &MapRenderer::zoomChanged);
        const MapInfo& m = *p.state->map();
        p.map->setZoomedIn(true);
        QVERIFY(p.map->isZoomedIn());
        QCOMPARE(zoomed.count(), 1);
        QCOMPARE(p.map->view().x, m.exampleRing.x);
        QCOMPARE(p.map->view().y, m.exampleRing.y);
        QVERIFY(std::abs(p.map->view().span - m.ringRadii[1] * 2.26) < 1e-9);
        p.map->setZoomedIn(false);
        QCOMPARE(p.map->view().span, m.viewSpan);
        QCOMPARE(zoomed.count(), 2);
    }

    void aWidePanelShowsTheSameMapHeight() {
        Panel p = panel();
        p.map->resize(900, 600);
        const MapInfo& m = *p.state->map();
        QCOMPARE(p.map->toWidget(m.viewCenter.x, m.viewCenter.y), QPointF(450, 300));
        QVERIFY(std::abs(p.map->toWidget(m.viewCenter.x, m.viewCenter.y + m.viewSpan / 2).y() - 600) < 1e-6);
    }

    // ---- Placing and moving rings

    void aTapPlacesTheSelectedRingAndZoomsIn() {
        Panel p = panel();
        const QPoint spot(200, 380);
        const Point where = p.map->toMap(spot);
        QTest::mouseClick(p.map.get(), Qt::LeftButton, Qt::NoModifier, spot);
        const auto ring = p.state->ring(2);
        QVERIFY(ring.has_value());
        QVERIFY(std::abs(ring->x - where.x) < 1e-6 && std::abs(ring->y - where.y) < 1e-6);
        QVERIFY(p.map->isZoomedIn());
        QCOMPARE(p.map->view().x, ring->x);
        QVERIFY(p.state->canUndo());
    }

    void aRightClickPlacesNothing() {
        Panel p = panel();
        QTest::mouseClick(p.map.get(), Qt::RightButton, Qt::NoModifier, QPoint(200, 380));
        QVERIFY(!p.state->hasPlacedRings());
    }

    void zoomedOutATapElsewhereMovesTheRing() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(false);
        const QPoint spot = at(*p.map, 1700, 1500);                      // outside Ring 2 (330 m)
        const Point where = p.map->toMap(spot);
        QTest::mouseClick(p.map.get(), Qt::LeftButton, Qt::NoModifier, spot);
        QVERIFY(std::abs(p.state->ring(2)->x - where.x) < 1e-6);
        QVERIFY(std::abs(p.state->ring(2)->y - where.y) < 1e-6);
    }

    void zoomedOutDraggingTheRingCarriesItAlong() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(false);
        const QPoint from = at(*p.map, 1100, 950), to = from + QPoint(60, 40);     // the press is inside the ring
        const double perPixel = p.map->view().span / 600;
        QTest::mousePress(p.map.get(), Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(p.map.get(), from + QPoint(20, 10));
        QTest::mouseMove(p.map.get(), to);
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, to);
        QVERIFY(std::abs(p.state->ring(2)->x - (1000 + 60 * perPixel)) < 1e-6);
        QVERIFY(std::abs(p.state->ring(2)->y - (1000 + 40 * perPixel)) < 1e-6);
        QVERIFY(!p.map->isZoomedIn());
        p.state->undo();                                                 // one drag is one step back
        QVERIFY(std::abs(p.state->ring(2)->x - 1000) < 1e-9);
    }

    void aPressThatHardlyMovesIsATap() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(false);
        const QPoint from = at(*p.map, 1100, 950);
        const Point where = p.map->toMap(QPointF(from + QPoint(4, 3)));
        QTest::mousePress(p.map.get(), Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(p.map.get(), from + QPoint(4, 3));              // under 8 pixels
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, from + QPoint(4, 3));
        QVERIFY(std::abs(p.state->ring(2)->x - where.x) < 1e-6);         // the ring went to where the pointer let go
        QVERIFY(std::abs(p.state->ring(2)->y - where.y) < 1e-6);
        QVERIFY(p.map->isZoomedIn());
    }

    void zoomedInDraggingSlidesTheMapUnderTheRing() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(true);
        const double perPixel = p.map->view().span / 600;
        const QPoint from(300, 300), to(380, 250);
        QTest::mousePress(p.map.get(), Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(p.map.get(), QPoint(340, 280));
        QTest::mouseMove(p.map.get(), to);
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, to);
        // the map went right and up with the pointer, so the ring now sits further left and down on it
        QVERIFY(std::abs(p.state->ring(2)->x - (1000 - 80 * perPixel)) < 1e-6);
        QVERIFY(std::abs(p.state->ring(2)->y - (1000 + 50 * perPixel)) < 1e-6);
        QCOMPARE(p.map->view().x, p.state->ring(2)->x);                  // and it stays in the middle of the panel
        QVERIFY(p.map->isZoomedIn());
    }

    void theExampleRingCanBeDraggedIntoPlace() {
        Panel p = panel();
        const MapInfo& m = *p.state->map();
        p.map->setZoomedIn(true);
        QTest::mousePress(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
        QTest::mouseMove(p.map.get(), QPoint(330, 300));
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(330, 300));
        QVERIFY(p.state->ring(2).has_value());
        QVERIFY(p.state->ring(2)->x < m.exampleRing.x);
        QVERIFY(std::abs(p.state->ring(2)->y - m.exampleRing.y) < 1e-6);
    }

    void arrowKeysNudgeTheRing() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setFocus();
        QTest::keyClick(p.map.get(), Qt::Key_Right);
        QCOMPARE(p.state->ring(2)->x, 1010.0);
        QTest::keyClick(p.map.get(), Qt::Key_Up, Qt::ShiftModifier);
        QCOMPARE(p.state->ring(2)->y, 950.0);
        QTest::keyClick(p.map.get(), Qt::Key_Left);
        QTest::keyClick(p.map.get(), Qt::Key_Down);
        QCOMPARE(p.state->ring(2)->x, 1000.0);
        QCOMPARE(p.state->ring(2)->y, 960.0);
        // smaller rings move in smaller steps
        p.state->setStage(4);
        p.state->placeRing(4, 1000, 1000);
        QTest::keyClick(p.map.get(), Qt::Key_Right);
        QCOMPARE(p.state->ring(4)->x, 1002.0);
        // a run of arrow keys is one step back
        p.state->undo();
        QCOMPARE(p.state->ring(4)->x, 1000.0);
    }

    void enterZoomsInAndOut() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(false);
        QTest::keyClick(p.map.get(), Qt::Key_Return);
        QVERIFY(p.map->isZoomedIn());
        QTest::keyClick(p.map.get(), Qt::Key_Space);
        QVERIFY(!p.map->isZoomedIn());
    }

    void enterPlacesARingWhenThereIsNone() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.state->setStage(3);                                            // no Ring 3 yet: the view is Ring 2, close up
        QVERIFY(!p.map->canZoom());
        QCOMPARE(p.map->view().x, 1000.0);
        QTest::keyClick(p.map.get(), Qt::Key_Enter);
        QVERIFY(p.state->ring(3).has_value());
        QCOMPARE(p.state->ring(3)->x, 1000.0);
        QVERIFY(p.map->isZoomedIn());
    }

    void controlZTakesTheLastStepBack() {
        Panel p = panel();
        QTest::mouseClick(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200, 380));
        QVERIFY(p.state->hasPlacedRings());
        QTest::keyClick(p.map.get(), Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(!p.state->hasPlacedRings());
        QVERIFY(!p.map->isZoomedIn());                                   // nothing left to be close to
    }

    void theWheelZoomsInAndOut() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(false);
        auto wheel = [&](int notches) {
            QWheelEvent e(QPointF(300, 300), p.map->mapToGlobal(QPointF(300, 300)), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(p.map.get(), &e);
        };
        wheel(1);
        QVERIFY(p.map->isZoomedIn());
        wheel(-1);
        QVERIFY(!p.map->isZoomedIn());
    }

    void placingTheNextRingShowsTheOneBeforeCloseUp() {
        Panel p = panel();
        const MapInfo& m = *p.state->map();
        p.state->placeRing(2, 1000, 1000);
        p.state->setStage(3);
        QCOMPARE(p.map->view().x, 1000.0);
        QVERIFY(std::abs(p.map->view().span - m.ringRadii[1] * 2.26) < 1e-9);
        QVERIFY(!p.map->isZoomedIn());                                   // "zoomed in" is about the ring being placed
    }

    void anotherMapShowsWholeAgain() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(true);
        p.state->setMap(3);
        QVERIFY(!p.map->isZoomedIn());
        QCOMPARE(p.map->view().span, data_->maps[3].viewSpan);
        p.state->newGame();
        QVERIFY(!p.map->isZoomedIn());
    }

    void aNewGameShowsTheWholeMap() {
        Panel p = panel();
        p.state->placeRing(2, 1000, 1000);
        p.map->setZoomedIn(true);
        p.state->newGame();
        QVERIFY(!p.map->isZoomedIn());
        QCOMPARE(p.map->view().span, p.state->map()->viewSpan);
    }

    // ---- What is painted

    void longNamesBreakInTwo() {
        QCOMPARE(MapRenderer::splitName("RESORT"), QStringList({"RESORT"}));
        QCOMPARE(MapRenderer::splitName("THE LOTUS"), QStringList({"THE LOTUS"}));          // under 11 letters
        QCOMPARE(MapRenderer::splitName("BLOSSOM DRIVE"), QStringList({"BLOSSOM", "DRIVE"}));
        QCOMPARE(MapRenderer::splitName("SHIPYARD ARCADE"), QStringList({"SHIPYARD", "ARCADE"}));
        QCOMPARE(MapRenderer::splitName("THE GEYSER OF DOOM"), QStringList({"THE GEYSER", "OF DOOM"}));
        QCOMPARE(MapRenderer::splitName("SUPERCALIFRAGILISTIC"), QStringList({"SUPERCALIFRAGILISTIC"}));
    }

    void theRingIsWhiteAndTheSpotBadgesAreRed() {
        Panel p = panel();
        p.state->placeRing(2, 1534.6, 947.1);
        p.map->setZoomedIn(false);
        const MapInfo& m = *p.state->map();
        const QImage shot = p.map->grab().toImage();
        const double r = m.ringRadii[1], a = 0.9;                        // a point on the ring's line, clear of labels and badges
        QVERIFY2(whitish(shot.pixelColor(at(*p.map, 1534.6 + r * std::cos(a), 947.1 - r * std::sin(a)))), "the ring's line");
        const Results& results = p.state->results();
        QVERIFY(results.hasPrediction);
        const SpotLine& best = results.spots.first();
        const QPoint badge = at(*p.map, best.x, best.y);
        QVERIFY2(reddish(shot.pixelColor(badge + QPoint(-9, -9))), "the corner of badge 1");
    }

    void cornerBracketsAndTheScaleBarAreRed() {
        Panel p = panel();
        const QImage shot = p.map->grab().toImage();
        QVERIFY(reddish(shot.pixelColor(20, 10)));                       // top-left bracket, along the top
        QVERIFY(reddish(shot.pixelColor(590, 30)));                      // top-right bracket, down the side
        QVERIFY(reddish(shot.pixelColor(10, 580)));
        QVERIFY(reddish(shot.pixelColor(26, 30)));                       // the left tick of the scale bar
    }

    void nothingYellowIsPainted() {
        Panel p = panel();
        p.map->setPicturesShown(false);                                  // the game's own map art is not ours to recolor
        for (bool zoomed : {false, true}) {
            p.map->setZoomedIn(zoomed);
            const QImage shot = p.map->grab().toImage();
            int yellow = 0;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) yellow += Theme::isYellow(shot.pixelColor(x, y));
            QCOMPARE(yellow, 0);
        }
    }

    void theOddsAreShadedRed() {
        Panel p = panel();
        p.map->setPicturesShown(false);
        p.state->placeRing(2, 1534.6, 947.1);
        p.map->setZoomedIn(true);
        const QImage shot = p.map->grab().toImage();
        const Prediction& odds = p.state->prediction();
        QVERIFY(odds.hasOdds());
        // somewhere inside the half-of-games area, off the badges: the map's blue has turned red
        int best = 0;
        for (size_t i = 1; i < odds.heat.size(); i++) if (odds.heat[i] > odds.heat[size_t(best)]) best = int(i);
        const QPoint peak = at(*p.map, odds.cellX(best % odds.n), odds.cellY(best / odds.n));
        int red = 0, seen = 0;
        for (int dy = -30; dy <= 30; dy += 6) for (int dx = -30; dx <= 30; dx += 6) {
            const QColor c = shot.pixelColor(peak + QPoint(dx, dy));
            seen++;
            red += c.red() > c.blue() + 40 && c.red() > c.green() + 40;
        }
        QVERIFY2(red * 3 > seen, qPrintable(QString("%1 of %2 probes are red").arg(red).arg(seen)));
    }

    void aMapWithoutPictureOrOutlinesStillShowsItsLocations() {
        DataSet bare;
        MapInfo m;
        m.name = "TEST RANGE";
        m.image = "none.webp";
        m.sizeMeters = 2000;
        m.ringRadii = {600, 300, 180, 90, 45};
        m.pullCenter = {1000, 1000};
        m.pullInner = 700; m.pullOuter = 900;
        m.viewCenter = {1000, 1000}; m.viewSpan = 2000;
        m.exampleRing = {900, 900};
        m.pois = {{"Firing Line", 600, 500, {}}, {"Unknown Yet", 0, 0, {}}};
        bare.maps = {m};
        GameState state(std::make_shared<const DataSet>(bare));
        MapPictures pictures;
        MapRenderer map(&state, &pictures);
        map.setAnimated(false);
        map.resize(500, 500);
        map.show();
        QVERIFY(QTest::qWaitForWindowExposed(&map));
        const QImage shot = map.grab().toImage();
        // "FIRING LINE" is written around its point in white
        int white = 0;
        const QPoint label = map.toWidget(600, 500).toPoint();
        for (int dy = -8; dy <= 8; dy++) for (int dx = -40; dx <= 40; dx++) white += whitish(shot.pixelColor(label + QPoint(dx, dy)));
        QVERIFY2(white > 40, qPrintable(QString::number(white)));
        QTest::mouseClick(&map, Qt::LeftButton, Qt::NoModifier, QPoint(250, 250));
        QVERIFY(state.ring(2).has_value());
    }

    void withNoMapsThereIsNothingToTap() {
        GameState state(std::make_shared<const DataSet>());
        MapPictures pictures;
        MapRenderer map(&state, &pictures);
        map.resize(400, 400);
        map.show();
        QVERIFY(QTest::qWaitForWindowExposed(&map));
        QTest::mouseClick(&map, Qt::LeftButton, Qt::NoModifier, QPoint(200, 200));
        QTest::keyClick(&map, Qt::Key_Return);
        QVERIFY(!map.grab().toImage().isNull());
        QVERIFY(!map.canZoom());
        QCOMPARE(map.scaleLabel(), QString());
    }

    void aMapThatIsOnlyAPictureIgnoresClicksAndKeys() {
        Panel p = panel(480);
        p.state->placeRing(2, 1000, 1000);
        p.map->setInteractive(false);
        QCOMPARE(p.map->focusPolicy(), Qt::NoFocus);
        QVERIFY(p.map->testAttribute(Qt::WA_TransparentForMouseEvents));
        QTest::mouseClick(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
        QTest::keyClick(p.map.get(), Qt::Key_Right);
        QCOMPARE(p.state->ring(2)->x, 1000.0);
        QCOMPARE(p.state->ring(2)->y, 1000.0);
        QVERIFY(!p.map->accessibleDescription().contains("Click"));
        p.map->setInteractive(true);
        QCOMPARE(p.map->focusPolicy(), Qt::StrongFocus);
        QVERIFY(p.map->accessibleDescription().contains("Click"));
    }

    void theMapSaysWhatItIsToAScreenReader() {
        Panel p = panel();
        QVERIFY(p.map->accessibleName().contains("E-DISTRICT"));
        p.state->placeRing(2, 1000, 1000);
        QVERIFY(p.map->accessibleName().contains("RING 2", Qt::CaseInsensitive));
        QVERIFY(!p.map->accessibleDescription().isEmpty());
        QCOMPARE(p.map->focusPolicy(), Qt::StrongFocus);
    }
};

QTEST_MAIN(TestMapRenderer)
#include "tst_maprenderer.moc"
