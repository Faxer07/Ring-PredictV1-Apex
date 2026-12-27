// From a key press or an uploaded file to a confirmed ring: the screen is read, map and ring are filled in with
// how sure the reading is, and the user confirms, corrects or discards it.
#include <QtTest>

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QRegularExpression>
#include <QTemporaryDir>

#include "CaptureCards.h"
#include "CaptureFlow.h"
#include "GameState.h"
#include "HomePage.h"
#include "MapRenderer.h"
#include "OverlayWindow.h"
#include "ScreenshotManager.h"
#include "SettingsManager.h"
#include "ShotKit.h"
#include "Theme.h"
#include "Widgets.h"

using namespace rp;

class TestCaptureFlow : public QObject {
    Q_OBJECT

    std::unique_ptr<shotkit::Kit> kit_;
    QImage ring2_, ring23_, ring1_, bare_, desktop_;
    const QString kNoMap = QString::fromUtf8("No map detected — open the map and try again.");

    struct Rig {
        QTemporaryDir dir;
        SettingsManager settings{dir.filePath("config.json")};
        GameState state;
        MapPictures pictures;
        HomePage home;
        OverlayWindow overlay;
        ScreenshotManager shots;
        CaptureFlow flow;
        int grabs = 0;
        QList<QImage> screens;
        double opacityAtGrab = -1;
        QList<QRect> covered;

        explicit Rig(const shotkit::Kit& kit)
            : state(kit.data), home(&state, &pictures), overlay(&state, &settings), shots(kit.data, &pictures), flow(&state, &shots, &home, &overlay) {
            settings.load();
            home.map()->setAnimated(false);
            home.resize(1280, 800);
            home.move(40, 40);
            home.show();
            [&] { QVERIFY(QTest::qWaitForWindowExposed(&home)); }();
            flow.settleMilliseconds = 10;
            shots.moreLooks = {};                                    // one look, unless a test asks for more
            shots.grabScreens = [this](const QList<QRect>& own) {
                grabs++;
                covered = own;
                opacityAtGrab = overlay.windowOpacity();
                return screens;
            };
        }
        void capture(const QImage& screen) {
            screens = {screen};
            flow.captureScreen();
            settle();
        }
        void settle() {
            [&] { QTRY_VERIFY_WITH_TIMEOUT(grabs > 0 || shots.isBusy(), 5000); }();
            [&] { QTRY_VERIFY_WITH_TIMEOUT(!shots.isBusy() && !flow.isWaiting(), 60000); }();
            QApplication::processEvents();
        }
        ConfirmCard* card() const { return flow.card(); }
        bool cardShows() const { return card() && card()->isVisible(); }
        MissCard* miss() const { return flow.missCard(); }
        bool missShows() const { return miss() && miss()->isVisible(); }
        Point ring(int n) const { return state.ring(n).value_or(Point{-1, -1}); }
    };
    double size(const char* map) const { return kit_->data->maps[size_t(kit_->map(map))].sizeMeters; }

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        kit_ = std::make_unique<shotkit::Kit>();
        ring2_ = kit_->screen("E-DISTRICT", 1, .50, .52, 2, .53, .49);
        ring23_ = kit_->screen("OLYMPUS", 2, .48, .55, 3, .51, .52);
        ring1_ = kit_->screen("STORM POINT", 0, 0, 0, 1, .50, .47);
        bare_ = kit_->screen("BROKEN MOON", 0, 0, 0, 0, 0, 0);
        desktop_ = kit_->desktop();
    }

    void theCaptureHotkeyFillsInTheMapAndTheRingAndSaysHowSureItIs() {
        Rig r(*kit_);
        r.state.setMapByName("OLYMPUS");
        r.capture(ring2_);
        QCOMPARE(r.grabs, 1);
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));          // the map is filled in
        QCOMPARE(r.state.stage(), 2);                                // and the ring
        const double m = size("E-DISTRICT");
        QVERIFY2(std::hypot(r.ring(2).x - .53 * m, r.ring(2).y - .49 * m) < 40, qPrintable(QString("%1, %2").arg(r.ring(2).x).arg(r.ring(2).y)));
        QVERIFY(r.state.results().hasPrediction);                    // so the odds are already on the page

        QVERIFY(r.cardShows());
        QVERIFY(r.home.isAncestorOf(r.card()));
        QCOMPARE(r.card()->title(), QString("READ OFF YOUR SCREEN"));
        QCOMPARE(r.card()->mapChoice()->currentText(), QString("E-DISTRICT"));
        QCOMPARE(r.card()->ringChoice()->currentText(), QString("RING 2"));
        QVERIFY2(QRegularExpression("^MATCH \\d{2,3}% \\((HIGH|MEDIUM|LOW)\\)$").match(r.card()->mapNote()).hasMatch(), qPrintable(r.card()->mapNote()));
        QVERIFY2(QRegularExpression("^CONFIDENCE: (HIGH|MEDIUM|LOW)$").match(r.card()->ringNote()).hasMatch(), qPrintable(r.card()->ringNote()));
        QVERIFY(r.card()->mapNote().endsWith("(HIGH)"));             // a clean picture of the map
        QVERIFY(!r.card()->picture().isNull());                      // the cut-out map, to check the circle against
        QCOMPARE(r.home.status(), QString("E-DISTRICT, RING 2 READ OFF YOUR SCREEN. CHECK IT, THEN CONFIRM."));
        // the overlay carries the answer into the game
        QVERIFY(r.overlay.isVisible());
        QVERIFY(r.overlay.lines().contains(r.state.results().spots[0].location));
        QVERIFY(r.overlay.note().startsWith("MATCH ") && r.overlay.note().endsWith("NOT CONFIRMED YET."));
    }

    void withNoMapOnTheScreenItSaysSoAndChangesNothing() {
        Rig r(*kit_);
        r.state.setMapByName("OLYMPUS");
        r.state.placeRing(2, 2000, 2100);
        const GameState::Snapshot before = r.state.snapshot();
        r.capture(desktop_);
        QCOMPARE(r.home.status(), kNoMap);                            // letter for letter
        QVERIFY(r.overlay.lines().contains(kNoMap));
        QVERIFY(!r.flow.isPending());
        QVERIFY(!r.cardShows());
        const GameState::Snapshot after = r.state.snapshot();
        QCOMPARE(after.map, before.map);
        QCOMPARE(after.stage, before.stage);
        QVERIFY(after.rings == before.rings);
        QVERIFY(!r.shots.canReread());                               // the picture is not kept
    }

    void pressingTheHotkeyAgainWhileItWorksDoesNothing() {
        Rig r(*kit_);
        r.screens = {ring2_};
        QSignalSpy finished(&r.shots, &ScreenshotManager::finished);
        r.flow.captureScreen();
        r.flow.captureScreen();                                      // the overlay is still stepping aside
        r.flow.captureScreen();
        QTRY_VERIFY_WITH_TIMEOUT(r.shots.isBusy(), 5000);
        r.flow.captureScreen();                                      // the picture is being read
        r.flow.captureScreen();
        r.settle();
        QCOMPARE(r.grabs, 1);
        QCOMPARE(finished.count(), 1);
    }

    void confirmKeepsTheReading() {
        Rig r(*kit_);
        r.capture(ring2_);
        const Point placed = r.ring(2);
        QTest::mouseClick(r.card()->confirmButton(), Qt::LeftButton);
        QVERIFY(!r.flow.isPending());
        QVERIFY(!r.cardShows());
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QCOMPARE(r.ring(2).x, placed.x);
        QCOMPARE(r.home.status(), QString("CONFIRMED: RING 2 ON E-DISTRICT."));
        QVERIFY(r.overlay.note().isEmpty());
        QVERIFY(!r.shots.canReread());
    }

    void discardPutsEverythingBackTheWayItWas() {
        Rig r(*kit_);
        r.state.setMapByName("OLYMPUS");
        r.state.setStage(3);
        r.state.placeRing(3, 2000, 2100);
        r.capture(ring2_);
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QTest::mouseClick(r.card()->discardButton(), Qt::LeftButton);
        QVERIFY(!r.flow.isPending());
        QVERIFY(!r.cardShows());
        QCOMPARE(r.state.mapName(), QString("OLYMPUS"));
        QCOMPARE(r.state.stage(), 3);
        QCOMPARE(r.ring(3).x, 2000.0);
        QCOMPARE(r.home.status(), QString("DISCARDED. YOUR RINGS ARE AS THEY WERE."));
        QVERIFY(r.overlay.note().isEmpty());
        r.state.setMapByName("E-DISTRICT");
        QVERIFY(!r.state.ring(2));                                   // nothing of the reading is left behind
    }

    void theRingCanBeCorrectedBeforeConfirming() {
        Rig r(*kit_);
        r.capture(ring2_);                                           // the storm at Ring 1, Ring 2 inside it
        const double m = size("E-DISTRICT");
        r.card()->ringChoice()->setCurrentIndex(r.card()->ringChoice()->findText("RING 3"));
        emit r.card()->ringChoice()->activated(r.card()->ringChoice()->currentIndex());
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.stage(), 3);
        QVERIFY(std::hypot(r.ring(3).x - .53 * m, r.ring(3).y - .49 * m) < 40);    // the same circle, now called Ring 3
        QVERIFY(std::hypot(r.ring(2).x - .50 * m, r.ring(2).y - .52 * m) < 40);    // and the circle outside it Ring 2
        QCOMPARE(r.card()->ringChoice()->currentText(), QString("RING 3"));
        QCOMPARE(r.home.status(), QString("TAKEN AS RING 3. CHECK IT, THEN CONFIRM."));
        QTest::mouseClick(r.card()->discardButton(), Qt::LeftButton);
        QVERIFY(!r.state.ring(3) && !r.state.ring(2));
    }

    void theMapCanBeCorrectedAndThePictureIsReadAgainAsThatMap() {
        Rig r(*kit_);
        r.capture(ring2_);
        QVERIFY(r.card()->mapChoice()->isEnabled());
        r.card()->mapChoice()->setCurrentIndex(kit_->map("OLYMPUS"));
        emit r.card()->mapChoice()->activated(kit_->map("OLYMPUS"));
        QVERIFY(r.shots.isBusy());
        QVERIFY(!r.card()->confirmButton()->isEnabled());            // nothing to confirm until it has been read again
        r.settle();
        QCOMPARE(r.grabs, 1);                                        // the same picture, not a new capture
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.mapName(), QString("OLYMPUS"));             // the user said so
        QVERIFY(!r.state.ring(2));                                   // but this picture has no OLYMPUS ring to give
        QCOMPARE(r.card()->mapNote(), QString("NO MATCH WITH OLYMPUS"));
        QVERIFY(r.card()->ringNote().contains("NO RING"));
        QVERIFY(r.home.status().startsWith("THE PICTURE DOES NOT MATCH OLYMPUS."));
        r.state.setMapByName("E-DISTRICT");
        QVERIFY(!r.state.ring(2));                                   // the first reading was taken back
        r.state.setMapByName("OLYMPUS");

        r.card()->mapChoice()->setCurrentIndex(kit_->map("E-DISTRICT"));
        emit r.card()->mapChoice()->activated(kit_->map("E-DISTRICT"));
        r.settle();
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QVERIFY(r.state.ring(2).has_value());
        QVERIFY(r.card()->mapNote().startsWith("MATCH "));
        QVERIFY(r.card()->confirmButton()->isEnabled());
    }

    void pickingAnotherMapOnThePageCorrectsTheReadingToo() {
        Rig r(*kit_);
        r.capture(ring2_);
        r.state.setMapByName("OLYMPUS");                             // the map buttons of the page
        QVERIFY(r.shots.isBusy());                                   // the picture is read again as OLYMPUS
        r.settle();
        QCOMPARE(r.grabs, 1);
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.mapName(), QString("OLYMPUS"));
        QCOMPARE(r.card()->mapChoice()->currentText(), QString("OLYMPUS"));
        QCOMPARE(r.card()->mapNote(), QString("NO MATCH WITH OLYMPUS"));
        r.state.setMapByName("E-DISTRICT");
        r.settle();
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QVERIFY(r.state.ring(2).has_value());
        QCOMPARE(r.card()->mapChoice()->currentText(), QString("E-DISTRICT"));
        // moving the ring, or going on to the next ring, is no correction of the map
        r.state.placeRing(2, 1000, 1000);
        r.state.setStage(3);
        QVERIFY(!r.shots.isBusy());
        QVERIFY(r.flow.isPending());
    }

    void aMapPickedWhileThePictureIsStillBeingReadAgainIsNotLost() {
        Rig r(*kit_);
        r.capture(ring2_);
        r.state.setMapByName("OLYMPUS");
        QVERIFY(r.shots.isBusy());
        r.state.setMapByName("STORM POINT");                         // a second click before the first answer
        r.settle();
        QTRY_VERIFY_WITH_TIMEOUT(!r.shots.isBusy() && r.state.mapName() == QString("STORM POINT"), 60000);
        QCOMPARE(r.card()->mapChoice()->currentText(), QString("STORM POINT"));
        QCOMPARE(r.card()->mapNote(), QString("NO MATCH WITH STORM POINT"));
    }

    void theFlowSaysWhenItIsBusyFromTheKeyPressToTheAnswer() {
        Rig r(*kit_);
        r.overlay.toggle();                                          // so the capture first waits for the overlay to step aside
        QSignalSpy busy(&r.flow, &CaptureFlow::busyChanged);
        QVERIFY(!r.flow.isBusy());
        r.screens = {ring2_};
        r.flow.captureScreen();
        QVERIFY(r.flow.isBusy());                                    // already while it waits
        QVERIFY(r.flow.isWaiting());
        QCOMPARE(busy.count(), 1);
        QCOMPARE(busy[0][0].toBool(), true);
        r.settle();
        QVERIFY(!r.flow.isBusy());
        QCOMPARE(busy.count(), 2);                                   // one stretch, not two
        QCOMPARE(busy[1][0].toBool(), false);
    }

    void everyAnswerIsAnnounced() {
        Rig r(*kit_);
        QSignalSpy answered(&r.flow, &CaptureFlow::answered);
        r.capture(ring2_);
        QCOMPARE(answered.count(), 1);
        QCOMPARE(answered[0][0].toBool(), true);
        r.capture(desktop_);
        QCOMPARE(answered.count(), 2);
        QCOMPARE(answered[1][0].toBool(), false);
        r.card()->mapChoice()->setCurrentIndex(kit_->map("OLYMPUS"));
        emit r.card()->mapChoice()->activated(kit_->map("OLYMPUS"));
        r.settle();
        QCOMPARE(answered.count(), 2);                               // a correction is not a new answer
    }

    void aReadingThatWaitsCanBeDismissedAndKeepsWhatItFilledIn() {
        Rig r(*kit_);
        r.capture(ring2_);
        const Point placed = r.ring(2);
        r.flow.dismiss();                                            // the data files changed under it
        QVERIFY(!r.flow.isPending());
        QVERIFY(!r.cardShows());
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QCOMPARE(r.ring(2).x, placed.x);
        QVERIFY(r.overlay.note().isEmpty());
        QVERIFY(!r.shots.canReread());
        r.flow.dismiss();                                            // nothing waiting: nothing happens
        QVERIFY(!r.flow.isPending());
    }

    void anUploadedPictureGoesTheSameWay() {
        QTemporaryDir dir;
        const QString path = dir.filePath("my map.png");
        QVERIFY(ring23_.save(path));
        Rig r(*kit_);
        r.flow.readFile(path);
        QCOMPARE(r.home.status(), QString("READING my map.png..."));
        r.settle();
        QCOMPARE(r.grabs, 0);                                        // the screen is not looked at
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.mapName(), QString("OLYMPUS"));
        QCOMPARE(r.state.stage(), 3);
        QVERIFY(r.state.ring(2).has_value() && r.state.ring(3).has_value());
        QCOMPARE(r.card()->title(), QString("READ FROM my map.png"));
        QCOMPARE(r.card()->ringChoice()->currentText(), QString("RING 3"));
        QCOMPARE(r.home.status(), QString("OLYMPUS, RINGS 2 AND 3 READ FROM my map.png. CHECK IT, THEN CONFIRM."));
        QVERIFY(!r.overlay.isVisible());                             // an upload happens in the window, not in the game
    }

    void anUploadWithoutAMapOrThatIsNoPictureSaysWhatToDo() {
        QTemporaryDir dir;
        const QString picture = dir.filePath("desk.png"), text = dir.filePath("notes.txt");
        QVERIFY(desktop_.save(picture));
        QFile f(text);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("hello");
        f.close();
        Rig r(*kit_);
        r.flow.readFile(picture);
        r.settle();
        QCOMPARE(r.home.status(), QString::fromUtf8("No map detected in desk.png — use a screenshot of the in-game map and try again."));
        QVERIFY(!r.flow.isPending());
        r.flow.readFile(text);
        r.settle();
        QCOMPARE(r.home.status(), QString("notes.txt DID NOT OPEN AS A PICTURE. TRY A PNG OR JPG SCREENSHOT."));
        QVERIFY(!r.flow.isPending());
    }

    void aPastedPictureIsRead() {
        Rig r(*kit_);
        r.flow.readImage(ring2_, "THE PASTED PICTURE");
        r.settle();
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.card()->title(), QString("READ FROM THE PASTED PICTURE"));
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
    }

    void ring1AloneIsTooEarlyForOdds() {
        Rig r(*kit_);
        r.capture(ring1_);
        QCOMPARE(r.state.mapName(), QString("STORM POINT"));         // the map is still filled in
        QVERIFY(!r.state.hasPlacedRings());
        QVERIFY(r.flow.isPending());
        QVERIFY(!r.card()->ringChoice()->isEnabled());
        QCOMPARE(r.card()->ringNote(), QString("RING 1 ONLY"));
        QVERIFY(r.home.status().startsWith("STORM POINT, RING 1 ONLY. THE ODDS START AT RING 2"));
        QVERIFY(r.overlay.lines().join(' ').contains("RING 1 ONLY"));
    }

    void aMapWithoutARingAsksForATap() {
        Rig r(*kit_);
        r.capture(bare_);
        QCOMPARE(r.state.mapName(), QString("BROKEN MOON"));
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.card()->ringNote(), QString("NO RING FOUND"));
        QCOMPARE(r.home.status(), QString("BROKEN MOON, BUT NO RING FOUND. TAP THE MAP TO PLACE YOUR NEWEST RING."));
    }

    void theOverlayStepsAsideWhileTheScreenIsGrabbed() {
        Rig r(*kit_);
        r.overlay.toggle();                                          // showing, and on this system captures include it
        QVERIFY(r.overlay.isVisible() && !r.overlay.isExcludedFromCapture());
        r.capture(ring2_);
        QCOMPARE(r.opacityAtGrab, 0.0);
        QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);        // and it is back afterwards
    }

    void aHiddenOverlayNeedsNoWaitAndShowsTheAnswer() {
        Rig r(*kit_);
        QVERIFY(!r.overlay.isVisible());
        r.screens = {ring2_};
        r.flow.captureScreen();
        QCOMPARE(r.grabs, 1);                                        // grabbed at once
        r.settle();
        QVERIFY(r.overlay.isVisible());
    }

    void withTheOverlaySwitchedOffItStaysOff() {
        Rig r(*kit_);
        r.settings.setOverlayEnabled(false);
        r.capture(ring2_);
        QVERIFY(r.flow.isPending());
        QVERIFY(!r.overlay.isVisible());
    }

    void theAppsOwnWindowIsLeftOutOfTheCapture() {
        Rig r(*kit_);
        r.capture(desktop_);
        QVERIFY(r.covered.contains(r.home.frameGeometry()));         // its own map panel must never be read as the game's
        for (const QRect& own : r.covered) QVERIFY(own != r.overlay.frameGeometry() || !r.overlay.isVisible());
    }

    // ---- The map opens with an animation, so the screen is looked at more than once
    void aMapThatIsStillOpeningWhenTheKeyIsPressedIsRead() {
        Rig r(*kit_);
        r.shots.moreLooks = {150};
        QSignalSpy answered(&r.flow, &CaptureFlow::answered), busy(&r.flow, &CaptureFlow::busyChanged);
        r.screens = {desktop_};
        r.flow.captureScreen();
        r.screens = {ring2_};                                        // by the second look the map is up
        r.settle();
        QCOMPARE(r.grabs, 2);
        QCOMPARE(answered.count(), 1);
        QCOMPARE(answered[0][0].toBool(), true);
        QCOMPARE(busy.count(), 2);
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QVERIFY(!r.missShows());
    }

    void anOverlayThatIsBackForALaterLookIsCutOutOfIt() {
        Rig r(*kit_);
        r.shots.moreLooks = {150};
        QList<QList<QRect>> own;
        QList<double> opacity;
        r.shots.grabScreens = [&](const QList<QRect>& covered) {
            r.grabs++;
            own << covered;
            opacity << r.overlay.windowOpacity();
            return QList<QImage>{desktop_};
        };
        r.overlay.toggle();
        r.flow.captureScreen();
        r.settle();
        QCOMPARE(own.size(), 2);
        QCOMPARE(opacity[0], 0.0);                                   // the first look: not there, so nothing to cut out
        QVERIFY(!own[0].contains(r.overlay.frameGeometry()));
        QVERIFY(opacity[1] > .5);                                    // the second: it says "READING THE MAP..."
        QVERIFY(own[1].contains(r.overlay.frameGeometry()));
        QVERIFY(own[1].contains(r.home.frameGeometry()));
    }

    // ---- A capture without a map: the user gets to see what the app saw
    void afterACaptureWithoutAMapTheAppShowsWhatItSaw() {
        Rig r(*kit_);
        r.capture(desktop_);
        QCOMPARE(r.home.status(), kNoMap);
        QVERIFY(r.missShows());
        QVERIFY(r.home.isAncestorOf(r.miss()));
        QCOMPARE(r.miss()->pictures().size(), 1);
        QCOMPARE(r.miss()->pictures().first().size(), desktop_.size());
        QVERIFY(r.miss()->title().contains("SAW"));
        QVERIFY2(r.miss()->advice().contains("save", Qt::CaseInsensitive), qPrintable(r.miss()->advice()));
        QTest::mouseClick(r.miss()->closeButton(), Qt::LeftButton);
        QVERIFY(!r.missShows());
        QVERIFY(r.miss()->pictures().isEmpty());                     // a picture of the screen is not kept
        QCOMPARE(r.home.status(), kNoMap);
    }

    void everyScreenIsShown() {
        Rig r(*kit_);
        r.screens = {desktop_, QImage(), kit_->desktop(5, 720)};
        r.flow.captureScreen();
        r.settle();
        QCOMPARE(r.miss()->pictures().size(), 2);                    // a screen that gave no picture has none to show
        QCOMPARE(r.miss()->pictures()[1].size(), QSize(1280, 720));
    }

    void aScreenThatCameOutBlackIsExplained() {
        Rig r(*kit_);
        QImage black(1920, 1080, QImage::Format_RGB32);
        black.fill(Qt::black);
        r.capture(black);
        QCOMPARE(r.home.status(), kNoMap);                           // the message stays the one of the specification
        QVERIFY(r.missShows());
        QVERIFY(r.miss()->title().contains("BLACK"));
        QVERIFY2(r.miss()->advice().contains("Borderless Window"), qPrintable(r.miss()->advice()));
        r.capture(desktop_);
        QVERIFY(!r.miss()->title().contains("BLACK"));
    }

    void theNextReadingTakesTheCardAway() {
        Rig r(*kit_);
        r.capture(desktop_);
        QVERIFY(r.missShows());
        r.screens = {ring2_};
        r.flow.captureScreen();
        QTRY_VERIFY(r.shots.isBusy());
        QVERIFY(!r.missShows());                                     // it belongs to the capture before
        r.settle();
        QVERIFY(r.cardShows() && !r.missShows());
        QVERIFY(r.miss()->pictures().isEmpty());
        r.flow.dismiss();
        r.capture(desktop_);
        QVERIFY(r.missShows());
        r.flow.readImage(ring2_, "MY PICTURE");
        QVERIFY(!r.missShows());
        r.settle();
        QVERIFY(r.cardShows());
    }

    void aReadingThatWaitsKeepsItsCard() {
        Rig r(*kit_);
        r.capture(ring2_);
        r.capture(desktop_);
        QCOMPARE(r.home.status(), kNoMap);
        QVERIFY(r.flow.isPending());
        QVERIFY(r.cardShows() && !r.missShows());
    }

    void aNewGameTakesTheCardAway() {
        Rig r(*kit_);
        r.capture(desktop_);
        QVERIFY(r.missShows());
        r.state.newGame();
        QVERIFY(!r.missShows());
        QVERIFY(r.home.status().isEmpty());
    }

    void anUploadWithoutAMapNeedsNoSuchCard() {
        Rig r(*kit_);
        r.flow.readImage(desktop_, "THE PASTED PICTURE");
        r.settle();
        QVERIFY(r.home.status().startsWith("No map detected in THE PASTED PICTURE"));
        QVERIFY(!r.missShows());                                     // the user knows that picture
    }

    void thePictureIsSavedWhenTheUserAsksForIt() {
        Rig r(*kit_);
        const QImage second = kit_->desktop(5, 720);
        r.screens = {desktop_, second};
        r.flow.captureScreen();
        r.settle();
        QCOMPARE(QDir(r.dir.path()).entryList({"*.png"}, QDir::Files).size(), 0);       // nothing by itself
        const QString path = r.dir.filePath("what it saw.png"), other = r.dir.filePath("what it saw 2.png");
        QString suggested;
        r.flow.chooseSaveFile = [&](const QString& name) { suggested = name; return QString(); };
        QTest::mouseClick(r.miss()->saveButton(), Qt::LeftButton);
        QVERIFY(suggested.endsWith(".png"));
        QCOMPARE(QDir(r.dir.path()).entryList({"*.png"}, QDir::Files).size(), 0);       // the dialog was closed again
        QVERIFY(r.miss()->notice().isEmpty());

        // Two screens, two files, and no file of the user's is overwritten without being asked for
        QFile there(other);
        QVERIFY(there.open(QIODevice::WriteOnly) && there.write("mine") == 4);
        there.close();
        r.flow.chooseSaveFile = [&](const QString&) { return path; };
        QTest::mouseClick(r.miss()->saveButton(), Qt::LeftButton);
        QCOMPARE(QImage(path).size(), desktop_.size());
        QCOMPARE(QImage(path).pixelColor(500, 500), desktop_.pixelColor(500, 500));
        QCOMPARE(QFileInfo(other).size(), qint64(4));
        QCOMPARE(QImage(r.dir.filePath("what it saw 3.png")).size(), second.size());
        QVERIFY2(r.miss()->notice().contains("what it saw.png"), qPrintable(r.miss()->notice()));
        QVERIFY(r.missShows());                                      // still there, until it is closed
    }

    void aPictureThatCannotBeSavedSaysSo() {
        Rig r(*kit_);
        r.capture(desktop_);
        r.flow.chooseSaveFile = [&](const QString&) { return r.dir.filePath("no such folder/a.png"); };
        QTest::mouseClick(r.miss()->saveButton(), Qt::LeftButton);
        QVERIFY2(r.miss()->notice().contains("could not be saved", Qt::CaseInsensitive), qPrintable(r.miss()->notice()));
    }

    void theCardOfAMissIsBlackAndRedWithNoYellow() {
        Rig r(*kit_);
        r.capture(desktop_);
        const QImage shot = r.miss()->grab().toImage();
        int yellow = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
            bool picture = false;
            for (const QRect& own : r.miss()->pictureRects()) picture = picture || own.contains(x, y);
            yellow += !picture && Theme::isYellow(shot.pixelColor(x, y));
        }
        QCOMPARE(yellow, 0);
    }

    // ---- The app's own window in front of the game's map
    void aRingReadAroundTheAppsWindowComesWithAWarning() {
        Rig r(*kit_);
        r.capture(blankOut(kit_->screen("E-DISTRICT", 1, .455, .550, 2, .495, .563), QRect(0, 0, 1920, 1080), 1.0, {QRect(204, 574, 1288, 754)}));
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QVERIFY(r.state.ring(2));
        QCOMPARE(r.home.status(), QString("E-DISTRICT, RING 2 READ OFF YOUR SCREEN. RING PREDICTOR'S WINDOW HID PART OF THE MAP: CHECK THE RING, THEN CONFIRM."));
        QCOMPARE(r.card()->ringNote(), QString("CONFIDENCE: MEDIUM"));       // never HIGH when part of the map is unknown
        QVERIFY2(r.overlay.note().endsWith("PART OF THE MAP WAS HIDDEN. NOT CONFIRMED YET."), qPrintable(r.overlay.note()));
    }
    void whenTheAppsWindowIsInTheWayItSaysWhatToDo() {
        Rig r(*kit_);
        r.capture(blankOut(kit_->screen("BROKEN MOON", 1, .573, .437, 2, .516, .549), QRect(0, 0, 1920, 1080), 1.0, {QRect(705, 58, 1288, 754)}));
        const QString text = "BROKEN MOON, BUT NO RING FOUND. MOVE RING PREDICTOR'S WINDOW OFF THE MAP AND READ IT AGAIN.";
        QCOMPARE(r.state.mapName(), QString("BROKEN MOON"));
        QVERIFY(!r.state.hasPlacedRings());
        QCOMPARE(r.home.status(), text);
        QVERIFY2(r.overlay.lines().join(' ').contains(text), qPrintable(r.overlay.lines().join(" | ")));     // whole, on the overlay too
    }

    void ring1InFullViewBesideTheAppsWindowIsNoReasonToMoveIt() {
        Rig r(*kit_);
        r.capture(blankOut(kit_->screen("STORM POINT", 0, 0, 0, 1, .36, .5), QRect(0, 0, 1920, 1080), 1.0, {QRect(1210, 200, 1288, 754)}));
        QCOMPARE(r.home.status(), QString("STORM POINT, RING 1 ONLY. THE ODDS START AT RING 2: READ THE MAP AGAIN ONCE RING 2 SHOWS."));
    }

    void aNewGameDropsAReadingThatWasNotConfirmed() {
        Rig r(*kit_);
        r.capture(ring2_);
        QVERIFY(r.flow.isPending());
        r.state.newGame();
        QVERIFY(!r.flow.isPending());
        QVERIFY(!r.cardShows());
        QVERIFY(r.overlay.note().isEmpty());
        QVERIFY(r.home.status().isEmpty());
    }

    void aSecondCaptureTakesThePlaceOfAnUnconfirmedOne() {
        Rig r(*kit_);
        r.capture(ring2_);
        r.capture(ring23_);
        QCOMPARE(r.grabs, 2);
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.mapName(), QString("OLYMPUS"));
        QCOMPARE(r.card()->mapChoice()->currentText(), QString("OLYMPUS"));
        QTest::mouseClick(r.card()->discardButton(), Qt::LeftButton);
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));          // back to what the first capture left
        QVERIFY(r.state.ring(2).has_value());
    }

    void theCardIsBlackAndRedWithNoYellow() {
        Rig r(*kit_);
        r.capture(ring2_);
        QVERIFY(r.cardShows());
        // the cut-out is the game's own picture; the card around it is the app's
        const QImage shot = r.card()->grab().toImage();
        const QRect picture = r.card()->pictureRect();
        int yellow = 0, red = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
            if (picture.contains(x, y)) continue;
            const QColor c = shot.pixelColor(x, y);
            yellow += Theme::isYellow(c);
            red += c.red() > 200 && c.green() < 90 && c.blue() < 90;
        }
        QCOMPARE(yellow, 0);
        QVERIFY(red > 200);
        QCOMPARE(shot.pixelColor(6, 6), colors().background);
    }
};

QTEST_MAIN(TestCaptureFlow)
#include "tst_captureflow.moc"
