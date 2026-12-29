// The map panel: what it shows, and what taps, drags and keys do to the rings.
#include <QtTest>

#include <QApplication>
#include <QPainter>
#include <QTemporaryDir>

#include <functional>
#include <utility>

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
int countIn(const QImage& shot, const QRect& part, bool (*is)(const QColor&)) {
    int n = 0;
    for (int y = part.top(); y <= part.bottom(); y++) for (int x = part.left(); x <= part.right(); x++) n += is(shot.pixelColor(x, y));
    return n;
}
// A key that is held down goes on and on
void hold(QWidget* w, Qt::Key key, int times) {
    for (int i = 0; i < times; i++) {
        QKeyEvent again(QEvent::KeyPress, key, Qt::NoModifier, QString(), true);
        QApplication::sendEvent(w, &again);
    }
}
bool wheel(QWidget* w, int notches) {                                    // true when the widget kept it for itself
    QWheelEvent e(QPointF(300, 300), w->mapToGlobal(QPointF(300, 300)), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w, &e);
    return e.isAccepted();
}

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

    // The locations of a map that go without their name on the whole map. Nothing asks the panel: a name that was
    // left out leaves the picture as it is when that location gets a name that cannot fit anywhere.
    static QStringList nameless(const DataSet& all, int map, int side, const std::function<void(GameState&)>& place = {}) {
        const auto data = std::make_shared<DataSet>(all);                // ours to change under the panel, which only reads it
        GameState state(data);
        state.setMap(map);
        if (place) place(state);
        MapPictures pictures;
        MapRenderer panel(&state, &pictures);
        panel.setAnimated(false);
        panel.setPicturesShown(false);
        panel.resize(side, side);
        panel.setCoveredAreas({QRectF(20, side - 54, 95, 34)});          // the ZOOM IN button
        panel.setZoomedIn(false);
        const QImage shown = panel.grab().toImage();
        QStringList out;
        for (Poi& p : data->maps[size_t(map)].pois) {
            const std::string name = std::exchange(p.name, std::string(300, 'W'));
            if (panel.grab().toImage() == shown) out << QString::fromStdString(name);
            p.name = name;
        }
        return out;
    }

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

    // The first tap zooms in, so the second one of a double click lands on another part of the map
    void aDoubleClickIsOneTap() {
        Panel p = panel();
        const QPoint spot(200, 380);
        const Point where = p.map->toMap(spot);
        QTest::mouseClick(p.map.get(), Qt::LeftButton, Qt::NoModifier, spot);
        QTest::mouseDClick(p.map.get(), Qt::LeftButton, Qt::NoModifier, spot);       // the second press only,
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, spot);      // over a map that is zoomed in by now
        QVERIFY(std::abs(p.state->ring(2)->x - where.x) < 1e-6 && std::abs(p.state->ring(2)->y - where.y) < 1e-6);
        p.state->undo();
        QVERIFY(!p.state->hasPlacedRings());                             // one step
    }

    void aRightClickPlacesNothing() {
        Panel p = panel();
        QTest::mouseClick(p.map.get(), Qt::RightButton, Qt::NoModifier, QPoint(200, 380));
        QVERIFY(!p.state->hasPlacedRings());
        p.map->setZoomedIn(true);                                        // nor does it drag the ring
        QTest::mousePress(p.map.get(), Qt::RightButton, Qt::NoModifier, QPoint(300, 300));
        QMouseEvent over(QEvent::MouseMove, QPointF(360, 300), p.map->mapToGlobal(QPointF(360, 300)), Qt::NoButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(p.map.get(), &over);
        QTest::mouseRelease(p.map.get(), Qt::RightButton, Qt::NoModifier, QPoint(360, 300));
        QVERIFY(!p.state->hasPlacedRings());
    }

    void thePointerShowsWhatThePanelDoes() {
        Panel p = panel();
        QCOMPARE(p.map->cursor().shape(), Qt::CrossCursor);              // a tap puts the ring there
        p.map->setZoomedIn(true);
        QCOMPARE(p.map->cursor().shape(), Qt::OpenHandCursor);           // the map can be pulled
        QTest::mousePress(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
        QCOMPARE(p.map->cursor().shape(), Qt::OpenHandCursor);           // it may still be a tap
        QTest::mouseMove(p.map.get(), QPoint(330, 300));
        QCOMPARE(p.map->cursor().shape(), Qt::ClosedHandCursor);
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(330, 300));
        QCOMPARE(p.map->cursor().shape(), Qt::OpenHandCursor);
        p.map->setZoomedIn(false);
        QCOMPARE(p.map->cursor().shape(), Qt::CrossCursor);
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

    // The odds are worked out again for every position, so the panel keeps to one position per frame. The one the
    // pointer let go at counts all the same.
    void theRingEndsWhereThePointerLetGo() {
        const std::string maps = R"([{"name": "M", "pullCenter": {"x": 1000, "y": 1000}, "exampleRing": {"x": 900, "y": 900}, "pois": []}])";
        GameState state(std::make_shared<const DataSet>(parseDataSet(maps, "[]", "")));     // no games: moving the ring takes no time
        MapPictures pictures;
        MapRenderer map(&state, &pictures);
        map.setAnimated(false);
        map.resize(600, 600);
        map.show();
        QVERIFY(QTest::qWaitForWindowExposed(&map));
        state.placeRing(2, 1000, 1000);
        map.setZoomedIn(true);
        const double perPixel = map.view().span / 600;
        QTest::mousePress(&map, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
        for (int x = 310; x <= 400; x++) {                               // faster than any screen
            QMouseEvent e(QEvent::MouseMove, QPointF(x, 300), map.mapToGlobal(QPointF(x, 300)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&map, &e);
        }
        QMouseEvent e(QEvent::MouseButtonRelease, QPointF(400, 300), map.mapToGlobal(QPointF(400, 300)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&map, &e);
        QVERIFY2(std::abs(state.ring(2)->x - (1000 - 100 * perPixel)) < 1e-6, qPrintable(QString::number((1000 - state.ring(2)->x) / perPixel)));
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
        p.state->undo();
        QCOMPARE(p.state->ring(4)->x, 1000.0);
    }

    void aRunOfArrowKeysIsOneStepBack() {
        Panel p = panel();
        p.state->setStage(4);
        p.state->placeRing(4, 1000, 1000);
        for (int i = 0; i < 4; i++) QTest::keyClick(p.map.get(), Qt::Key_Right);
        QCOMPARE(p.state->ring(4)->x, 1008.0);
        QTest::qWait(1000);                                              // after a pause a new run begins
        for (int i = 0; i < 2; i++) QTest::keyClick(p.map.get(), Qt::Key_Right);
        QCOMPARE(p.state->ring(4)->x, 1012.0);
        p.state->undo();
        QCOMPARE(p.state->ring(4)->x, 1008.0);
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
        QTest::keyPress(p.map.get(), Qt::Key_Return);                    // held, it is one press, and not in and out and in
        hold(p.map.get(), Qt::Key_Return, 3);
        QTest::keyRelease(p.map.get(), Qt::Key_Return);
        QVERIFY(p.map->isZoomedIn());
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
        QVERIFY(!wheel(p.map.get(), -1));                                // there is nothing further out: the page may scroll
        QVERIFY(wheel(p.map.get(), 1));
        QVERIFY(p.map->isZoomedIn());
        QVERIFY(!wheel(p.map.get(), 1));
        QVERIFY(wheel(p.map.get(), -1));
        QVERIFY(!p.map->isZoomedIn());
        p.map->setWheelZooms(false);                                     // on a page that scrolls, the wheel is the page's
        QVERIFY(!wheel(p.map.get(), 1));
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
        p.map->setZoomedIn(true);                                        // on the example ring, before any of your own
        p.state->setMap(1);
        QVERIFY(!p.map->isZoomedIn());
        QCOMPARE(p.map->view().span, data_->maps[1].viewSpan);
    }

    void theViewGlidesToTheRingAndBack() {
        Panel p = panel();
        p.state->placeRing(2, 1700, 1500);
        p.map->setZoomedIn(false);
        p.map->setAnimated(true);
        const double whole = p.map->view().span;
        p.map->setZoomedIn(true);
        QCOMPARE(p.map->view().span, whole);                             // it starts from where it is
        double last = whole;
        QElapsedTimer clock;
        for (clock.start(); clock.elapsed() < 3000 && p.map->view().x != 1700; QTest::qWait(10)) {
            QVERIFY(p.map->view().span <= last);
            last = p.map->view().span;
            const QPointF ring = p.map->toWidget(1700, 1500);            // and the ring never leaves the panel on the way
            QVERIFY(ring.x() > 0 && ring.x() < 600 && ring.y() > 0 && ring.y() < 600);
        }
        QCOMPARE(p.map->view().x, 1700.0);
        QVERIFY(last < whole && last > p.map->view().span);              // it was seen on the way

        p.map->setZoomedIn(false);                                       // a press on the way back meets the whole map
        QTest::qWait(60);
        QVERIFY(p.map->view().span < whole);
        QTest::mousePress(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200, 380));
        QCOMPARE(p.map->view().span, whole);
        const Point where = p.map->toMap(QPointF(200, 380));
        QTest::mouseRelease(p.map.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200, 380));
        QVERIFY(std::abs(p.state->ring(2)->x - where.x) < 1e-6);
    }

    void aFrameFlashesToShowWhereToTap() {
        Panel p = panel();
        const auto edge = [&] { return p.map->grab(QRect(0, 0, 4, 600)).toImage().pixelColor(1, 300); };
        QVERIFY(!reddish(edge()));
        p.map->pulse();                                                  // not where animations are switched off
        QVERIFY(!reddish(edge()));
        p.map->setAnimated(true);
        p.map->pulse();
        QVERIFY(reddish(edge()));
        QTRY_VERIFY(!reddish(edge()));
    }

    void thePanelShowsWhereTheKeyboardIs() {
        Panel p = panel();
        p.map->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(p.map.get()));
        const auto edge = [&] { return p.map->grab(QRect(0, 0, 4, 600)).toImage().pixelColor(0, 300); };
        QVERIFY(!whitish(edge()));
        QTest::keyClick(p.map.get(), Qt::Key_Tab);                       // back to the same one, there is no other
        QVERIFY(p.map->hasFocus());
        QVERIFY(whitish(edge()));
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

    void everyLocationIsNamedOnTheWholeMap_data() {
        QTest::addColumn<int>("map");
        QTest::addColumn<int>("side");
        for (int side : {480, 564})                                      // the panel in a 1280 by 720 window, and in the one the program opens
            for (int m = 0; m < 5; m++) QTest::addRow("map %d at %d px", m + 1, side) << m << side;
    }
    void everyLocationIsNamedOnTheWholeMap() {
        QFETCH(int, map); QFETCH(int, side);
        const QStringList left = nameless(*data_, map, side);
        QVERIFY2(left.isEmpty(), qPrintable("no name for " + left.join(", ")));
    }
    void locationsGivenByTheirPointAloneAreNamedToo() {
        DataSet bare = *data_;                                           // the specification's own schema: name, x and y
        for (MapInfo& m : bare.maps) for (Poi& p : m.pois) p.outline.clear();
        for (int m = 0; m < 5; m++) {
            const QStringList left = nameless(bare, m, 564);
            QVERIFY2(left.isEmpty(), qPrintable(QString::fromStdString(bare.maps[size_t(m)].name) + ": no name for " + left.join(", ")));
        }
    }
    void theNamesStayWhenARingLiesAcrossThem() {
        // rings of the player's own, Ring 2 and then Ring 4 inside it, whose lines and badges cover other places
        const QStringList left = nameless(*data_, 0, 480, [](GameState& s) { s.placeRing(2, 900, 1000); s.placeRing(3, 960, 1050); s.placeRing(4, 1000, 1080); });
        QVERIFY2(left.isEmpty(), qPrintable("no name for " + left.join(", ")));
    }

    void namesOnOneLineDoNotReadAsOne() {
        // Two locations side by side, a little further apart each time. Wherever the second name ends up on the line of
        // the first, the space between them has to be clearly wider than the one between the words of a name.
        const auto picture = [](const QString& second) {
            const std::string maps = QStringLiteral(R"([{"name": "M", "pullCenter": {"x": 300, "y": 300}, "exampleRing": {"x": 1700, "y": 500}, "pois": [{"name": "ALPHA HILL", "x": 800, "y": 1700}%1]}])").arg(second).toStdString();
            GameState state(std::make_shared<const DataSet>(parseDataSet(maps, "[]", "")));
            MapPictures pictures;
            MapRenderer panel(&state, &pictures);
            panel.setAnimated(false);
            panel.resize(600, 600);
            return panel.grab().toImage();
        };
        const QRect around(100, 400, 400, 100);                          // both names, and nothing else that is white
        const auto lettering = [&](const QImage& shot) {
            QRect box;
            for (int y = around.top(); y <= around.bottom(); y++) for (int x = around.left(); x <= around.right(); x++) if (whitish(shot.pixelColor(x, y))) box |= QRect(x, y, 1, 1);
            return box;
        };
        const QImage alone = picture(QString());
        const QRect first = lettering(alone);
        QVERIFY(first.width() > 40 && first.width() < 80 && first.height() < 14);
        int wordSpace = 0;
        for (int x = first.left(), last = x; x <= first.right(); x++)
            for (int y = first.top(); y <= first.bottom(); y++) if (whitish(alone.pixelColor(x, y))) { wordSpace = std::max(wordSpace, x - last - 1); last = x; }
        QVERIFY(wordSpace >= 3);                                         // between two words, that is, and not between two letters

        int side = 0;
        for (int meters = 220; meters <= 340; meters += 3) {
            QImage shot = picture(QStringLiteral(R"(, {"name": "GAMMA HILL", "x": %1, "y": 1700})").arg(800 + meters));
            QVERIFY(lettering(shot).contains(first));
            QPainter(&shot).fillRect(first, Qt::black);
            const QRect second = lettering(shot);
            QVERIFY(second.isValid());
            if (second.top() > first.bottom() || second.bottom() < first.top()) continue;      // on a line of its own
            side++;
            const int space = std::max(second.left() - first.right(), first.left() - second.right()) - 1;
            QVERIFY2(space >= wordSpace + 4, qPrintable(QStringLiteral("%1 m apart: %2 pixels between the names, %3 between the words").arg(meters).arg(space).arg(wordSpace)));
        }
        QVERIFY(side >= 5);                                              // it was really tried
    }

    // The app lays buttons on the panel. A name goes elsewhere, or is left out, rather than under one.
    void noNameIsWrittenUnderAButton() {
        Panel p = panel();
        p.map->setPicturesShown(false);
        const Poi& poi = p.state->map()->pois[size_t(p.state->map()->poiIndex("Resort"))];
        const QPoint middle = at(*p.map, poi.x, poi.y);
        const QRect under(middle - QPoint(45, 14), QSize(90, 28));
        const int before = countIn(p.map->grab().toImage(), under, whitish);
        QVERIFY2(before > 40, qPrintable(QString::number(before)));
        p.map->setCoveredAreas({under});
        QCOMPARE(countIn(p.map->grab().toImage(), under, whitish), 0);
    }

    // The map comes in several sizes. Drawn from one that is far too large it shimmers, from one too small it is a blur.
    void thePictureIsTakenInTheSizeThatFits() {
        QTemporaryDir dir;
        QImage squares(2048, 2048, QImage::Format_RGB32);                // each pixel black or white, like a chess board
        for (int y = 0; y < 2048; y++) for (int x = 0; x < 2048; x++) squares.setPixel(x, y, (x + y) % 2 ? 0xffffffff : 0xff000000);
        QVERIFY(squares.save(dir.filePath("squares.png")));
        const std::string maps = R"([{"name": "M", "image": "squares.png", "sizeMeters": 2048, "pullCenter": {"x": 300, "y": 300}, "exampleRing": {"x": 1000, "y": 1000}, "pois": []}])";
        const auto range = [&](bool close) {                             // from the darkest to the lightest inside the ring
            GameState state(std::make_shared<const DataSet>(parseDataSet(maps, "[]", "")));
            MapPictures pictures(dir.path());
            MapRenderer map(&state, &pictures);
            map.setAnimated(false);
            map.resize(600, 600);
            map.setZoomedIn(close);
            const QImage shot = map.grab().toImage();
            const QPoint middle = map.toWidget(1000, 1000).toPoint();
            int least = 255, most = 0;
            for (int y = 12; y < 32; y++) for (int x = 12; x < 32; x++) {
                const int light = shot.pixelColor(middle + QPoint(x, y)).lightness();
                least = std::min(least, light);
                most = std::max(most, light);
            }
            return most - least;
        };
        const int whole = range(false), closeUp = range(true);
        QVERIFY2(whole < 60, qPrintable(QString::number(whole)));        // an even gray, no flicker of single pixels
        QVERIFY2(closeUp > 200, qPrintable(QString::number(closeUp)));   // every pixel of the picture shows
    }

    void whatLiesOutsideTheRingStepsBack() {
        Panel p = panel();
        p.map->setPicturesShown(false);
        p.state->placeRing(2, 1000, 300);                                // no game ended there, so there is no red to tell apart
        p.map->setZoomedIn(true);
        const QImage shot = p.map->grab().toImage();
        const double r = p.state->map()->ringRadii[1];
        QList<int> inside, outside;
        for (double a = 0; a < 6.28; a += .05) {
            const QPoint in = at(*p.map, 1000 + (r - 22) * std::cos(a), 300 + (r - 22) * std::sin(a)), out = at(*p.map, 1000 + (r + 18) * std::cos(a), 300 + (r + 18) * std::sin(a));
            inside << shot.pixelColor(in).lightness();
            outside << shot.pixelColor(out).lightness();
        }
        std::sort(inside.begin(), inside.end());
        std::sort(outside.begin(), outside.end());
        const int within = inside[inside.size() / 2], beyond = outside[outside.size() / 2];
        QVERIFY2(beyond < within * .8, qPrintable(QString("%1 inside, %2 outside").arg(within).arg(beyond)));
    }

    // The outline of the odds is drawn round, and a round line goes a little past the cells it is made of
    void theOddsStopWhereTheRingCanNoLongerClose() {
        Panel p = panel(1200);
        p.map->setPicturesShown(false);
        p.state->setMap(3);
        p.state->placeRing(2, 657, 814);
        p.map->setZoomedIn(true);
        const Prediction& odds = p.state->prediction();
        QVERIFY(odds.hasOdds());
        const QImage shot = p.map->grab().toImage();
        const double reach = odds.limit + stageTuning(2).tap * .8;
        int past = 0, reached = 0;
        for (double a = 0; a < 6.283; a += .002) for (double off : {-3.0, 2.0, 3.0, 4.0}) {
            const Point m{657 + (reach + off) * std::cos(a), 814 + (reach + off) * std::sin(a)};
            const bool onSpot = std::any_of(odds.spots.begin(), odds.spots.end(), [&](const Spot& s) {     // a spot is red too, and drawn whole
                const double d = std::hypot(m.x - s.x, m.y - s.y);
                return std::abs(d - stageTuning(2).spot) < 4 || d < 14;
            });
            if (onSpot) continue;
            const QColor c = shot.pixelColor(at(*p.map, m.x, m.y));
            const bool red = c.red() > c.green() + 60 && c.red() > c.blue() + 60;
            (off < 0 ? reached : past) += red;
        }
        QVERIFY2(reached > 50, qPrintable(QString::number(reached)));    // they do go that far
        QVERIFY2(past == 0, qPrintable(QString::number(past)));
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
        QVERIFY2(reddish(shot.pixelColor(badge + QPoint(-9, -9))), "badge 1");
    }

    void cornerBracketsAndTheScaleBarAreRed() {
        Panel p = panel();
        const QImage shot = p.map->grab().toImage();
        QVERIFY(reddish(shot.pixelColor(20, 10)));                       // top-left bracket, along the top
        QVERIFY(reddish(shot.pixelColor(590, 30)));                      // top-right bracket, down the side
        QVERIFY(reddish(shot.pixelColor(10, 580)));
        QVERIFY(reddish(shot.pixelColor(26, 30)));                       // the left tick of the scale bar
    }

    void thePanelIsRoundedLikeTheCardsBesideIt() {
        Panel p = panel();
        const QColor behind = colors().background;
        for (bool close : {false, true}) {
            p.map->setZoomedIn(close);
            const QImage shot = p.map->grab().toImage();
            for (const QPoint corner : {QPoint(0, 0), QPoint(599, 0), QPoint(0, 599), QPoint(599, 599)}) QCOMPARE(shot.pixelColor(corner), behind);
            for (const QPoint edge : {QPoint(kCardRadius + 1, 1), QPoint(1, kCardRadius + 1), QPoint(300, 598), QPoint(598, 300)}) QVERIFY(shot.pixelColor(edge) != behind);
        }
    }

    void aBadgeOnTheMapIsTheOneBesideTheAnswer() {
        Panel p = panel();
        p.state->placeRing(2, 1534.6, 947.1);
        p.map->setZoomedIn(false);
        const SpotLine& best = p.state->results().spots.first();
        const QPointF middle = p.map->toWidget(best.x, best.y);
        const QImage shot = p.map->grab().toImage();
        // a red square with rounded corners and the number in white, on a dark edge that keeps it apart from the odds
        QRect red;
        for (int y = -20; y <= 20; y++) for (int x = -20; x <= 20; x++)
            if (shot.pixelColor(middle.toPoint() + QPoint(x, y)) == colors().accentFill) red |= QRect(QPoint(x, y), QSize(1, 1));
        QVERIFY2(red.width() >= 24 && red.width() <= 30 && std::abs(red.width() - red.height()) <= 1, qPrintable(QString("%1 x %2").arg(red.width()).arg(red.height())));
        const QPoint corner = middle.toPoint() + red.topLeft();
        QVERIFY(shot.pixelColor(corner) != colors().accentFill);
        QCOMPARE(shot.pixelColor(corner + QPoint(5, 1)), colors().accentFill);
        int white = 0;
        for (int y = -8; y <= 8; y++) for (int x = -8; x <= 8; x++) white += whitish(shot.pixelColor(middle.toPoint() + QPoint(x, y)));
        QVERIFY(white > 20);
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
        QVERIFY2(p.map->accessibleName().startsWith("E-DISTRICT map. Example ring "), qPrintable(p.map->accessibleName()));
        p.state->placeRing(2, 1000, 1000);
        QVERIFY2(p.map->accessibleName().startsWith("E-DISTRICT map. Ring 2 "), qPrintable(p.map->accessibleName()));
        QVERIFY(!p.map->accessibleDescription().isEmpty());
        QCOMPARE(p.map->focusPolicy(), Qt::StrongFocus);
    }
};

QTEST_MAIN(TestMapRenderer)
#include "tst_maprenderer.moc"
