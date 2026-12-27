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
#include "Crowded.h"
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
            home.setMinimumSize(1, 1);                               // in the app's window the page takes the size it is given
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
    static int yellowOutside(const QImage& shot, const QList<QRect>& pictures) {
        int yellow = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
            bool picture = false;
            for (const QRect& own : pictures) picture = picture || own.contains(x, y);
            yellow += !picture && Theme::isYellow(shot.pixelColor(x, y));
        }
        return yellow;
    }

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
        QCOMPARE(r.card()->title(), QString("Read off your screen"));
        QCOMPARE(r.card()->mapChoice()->currentText(), QString("E-DISTRICT"));
        QCOMPARE(r.card()->ringChoice()->currentText(), QString("RING 2"));
        QVERIFY2(QRegularExpression("^Match \\d{2,3}% \\((high|medium|low)\\)$").match(r.card()->mapNote()).hasMatch(), qPrintable(r.card()->mapNote()));
        QVERIFY2(QRegularExpression("^Confidence: (high|medium|low)$").match(r.card()->ringNote()).hasMatch(), qPrintable(r.card()->ringNote()));
        QVERIFY(r.card()->mapNote().endsWith("(high)"));             // a clean picture of the map
        QVERIFY(!r.card()->picture().isNull());                      // the cut-out map, to check the circle against
        QCOMPARE(r.home.status(), QString("E-District, Ring 2 read off your screen. Check it, then confirm."));
        // the overlay carries the answer into the game
        QVERIFY(r.overlay.isVisible());
        QVERIFY(r.overlay.lines().contains(r.state.results().spots[0].location));
        QVERIFY(r.overlay.note().startsWith("Match ") && r.overlay.note().endsWith("Not confirmed yet."));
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
        QCOMPARE(r.home.status(), QString("Confirmed: Ring 2 on E-District."));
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
        QCOMPARE(r.home.status(), QString("Discarded. Your rings are as they were."));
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
        QCOMPARE(r.home.status(), QString("Taken as Ring 3. Check it, then confirm."));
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
        QCOMPARE(r.card()->mapNote(), QString("No match with Olympus"));
        QVERIFY(r.card()->ringNote().contains("No ring"));
        QVERIFY(r.home.status().startsWith("The picture does not match Olympus."));
        r.state.setMapByName("E-DISTRICT");
        QVERIFY(!r.state.ring(2));                                   // the first reading was taken back
        r.state.setMapByName("OLYMPUS");

        r.card()->mapChoice()->setCurrentIndex(kit_->map("E-DISTRICT"));
        emit r.card()->mapChoice()->activated(kit_->map("E-DISTRICT"));
        r.settle();
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QVERIFY(r.state.ring(2).has_value());
        QVERIFY(r.card()->mapNote().startsWith("Match "));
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
        QCOMPARE(r.card()->mapNote(), QString("No match with Olympus"));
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
        QCOMPARE(r.card()->mapNote(), QString("No match with Storm Point"));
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
        QCOMPARE(r.home.status(), QString("Reading my map.png..."));
        r.settle();
        QCOMPARE(r.grabs, 0);                                        // the screen is not looked at
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.state.mapName(), QString("OLYMPUS"));
        QCOMPARE(r.state.stage(), 3);
        QVERIFY(r.state.ring(2).has_value() && r.state.ring(3).has_value());
        QCOMPARE(r.card()->title(), QString("Read from my map.png"));
        QCOMPARE(r.card()->ringChoice()->currentText(), QString("RING 3"));
        QCOMPARE(r.home.status(), QString("Olympus, Rings 2 and 3 read from my map.png. Check them, then confirm."));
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
        QCOMPARE(r.home.status(), QString("notes.txt did not open as a picture. Try a PNG or JPG screenshot."));
        QVERIFY(!r.flow.isPending());
    }

    void aPastedPictureIsRead() {
        Rig r(*kit_);
        r.flow.readImage(ring2_, "the pasted picture");
        r.settle();
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.card()->title(), QString("Read from the pasted picture"));
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
    }

    void ring1AloneIsTooEarlyForOdds() {
        Rig r(*kit_);
        r.capture(ring1_);
        QCOMPARE(r.state.mapName(), QString("STORM POINT"));         // the map is still filled in
        QVERIFY(!r.state.hasPlacedRings());
        QVERIFY(r.flow.isPending());
        QVERIFY(!r.card()->ringChoice()->isEnabled());
        QCOMPARE(r.card()->ringNote(), QString("Ring 1 only"));
        QVERIFY(r.home.status().startsWith("Storm Point, Ring 1 only. The odds start at Ring 2"));
        QVERIFY(r.overlay.lines().join(' ').contains("Ring 1 only"));
    }

    void aMapWithoutARingAsksForATap() {
        Rig r(*kit_);
        r.capture(bare_);
        QCOMPARE(r.state.mapName(), QString("BROKEN MOON"));
        QVERIFY(r.flow.isPending());
        QCOMPARE(r.card()->ringNote(), QString("No ring found"));
        QCOMPARE(r.card()->ringChoice()->currentText(), QString("None"));
        QVERIFY(!r.card()->ringChoice()->isEnabled());                   // nothing to choose from,
        QVERIFY(r.card()->mapChoice()->isEnabled());                     // but the map can be corrected
        QCOMPARE(r.home.status(), QString("Broken Moon, but no ring found. Tap the map to place your newest ring."));
    }

    void theOverlayStepsAsideWhileTheScreenIsGrabbed() {
        Rig r(*kit_);
        r.overlay.toggle();
        QVERIFY(r.overlay.isVisible());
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

    void anOverlayHiddenWhileTheMapIsReadStaysHidden() {
        Rig r(*kit_);
        r.overlay.toggle();
        r.screens = {ring2_};
        r.flow.captureScreen();
        QTRY_VERIFY(r.overlay.lines().contains("Reading the map..."));
        r.overlay.toggle();                                          // ALT+Y: it is in the way
        QVERIFY(!r.overlay.isVisible());
        r.settle();
        QVERIFY(r.flow.isPending());
        QVERIFY(!r.overlay.isVisible());
        r.overlay.toggle();
        QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);
    }

    void aCaptureThatCannotStartBringsTheOverlayBack() {
        Rig r(*kit_);
        r.overlay.toggle();
        r.capture(ring2_);
        r.flow.settleMilliseconds = 100;
        r.flow.captureScreen();
        QVERIFY(r.flow.isWaiting());
        r.state.setMapByName("OLYMPUS");                             // meanwhile: the picture from before is read again as this map
        QVERIFY(r.shots.isBusy());
        QTRY_VERIFY(!r.flow.isWaiting());
        QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);
        r.settle();
        QCOMPARE(r.grabs, 1);
        QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);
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

    // What each look found of the overlay: how see-through it was, and whether its place was cut out
    static void watchTheLooks(Rig& r, const QImage& screen, QList<double>& opacity, QList<QList<QRect>>& own) {
        r.shots.grabScreens = [&r, &opacity, &own, screen](const QList<QRect>& covered) {
            r.grabs++;
            own << covered;
            opacity << r.overlay.windowOpacity();
            return QList<QImage>{screen};
        };
    }

    void theOverlayStaysAwayUntilTheLastLook() {
        Rig r(*kit_);
        r.shots.moreLooks = {60, 150};
        QList<double> opacity;
        QList<QList<QRect>> own;
        watchTheLooks(r, desktop_, opacity, own);
        r.overlay.toggle();
        r.flow.captureScreen();
        QTRY_COMPARE(r.grabs, 3);
        QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);        // back at once, and it says what is going on
        QVERIFY(r.overlay.lines().contains("Reading the map..."));
        r.settle();
        QCOMPARE(opacity, QList<double>({0, 0, 0}));
        for (const QList<QRect>& covered : own) {
            QVERIFY(covered.contains(r.home.frameGeometry()));
            QVERIFY(!covered.contains(r.overlay.frameGeometry()));   // the map is seen whole where the overlay lies
        }
    }

    void anOverlayTurnedOnBetweenTwoLooksIsNotInThePictureEither() {
        Rig r(*kit_);
        r.shots.moreLooks = {120};
        QList<double> opacity;
        QList<QList<QRect>> own;
        watchTheLooks(r, desktop_, opacity, own);
        r.flow.captureScreen();
        QCOMPARE(r.grabs, 1);
        QVERIFY(!r.overlay.isVisible());                             // it was off, and comes after the last look
        r.overlay.toggle();
        QTRY_COMPARE(r.grabs, 2);
        QCOMPARE(opacity[1], 0.0);
        QVERIFY(!own[1].contains(r.overlay.frameGeometry()));
        QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);
        r.settle();
    }

    void anAnswerBeforeTheLastLookBringsTheOverlayBack() {
        for (const bool shown : {true, false}) {
            Rig r(*kit_);
            r.shots.moreLooks = {60000};
            if (shown) r.overlay.toggle();
            r.capture(ring2_);
            QCOMPARE(r.grabs, 1);
            QVERIFY(r.overlay.isVisible());
            QVERIFY(qAbs(r.overlay.windowOpacity() - .70) < .01);
            QVERIFY(r.overlay.lines().contains(r.state.results().spots[0].location));
        }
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
        QVERIFY(r.miss()->title().endsWith("saw"));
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
        QCOMPARE(r.miss()->saveButton()->text(), QString("SAVE PICTURES"));
        r.capture(desktop_);
        QCOMPARE(r.miss()->saveButton()->text(), QString("SAVE PICTURE"));
    }

    void thePicturesOfTheScreensKeepTheirShapeAndHaveNames() {
        const auto names = [](const MissCard& card) {
            QStringList out;
            for (const QLabel* l : card.findChildren<QLabel*>()) if (l->accessibleName().startsWith("What ")) out << l->accessibleName();
            return out;
        };
        MissCard card;
        const QImage wide(3440, 1440, QImage::Format_RGB32), upright(1080, 1920, QImage::Format_RGB32);
        card.setPictures({wide, desktop_, upright}, false);
        QCOMPARE(names(card), QStringList({"What screen 1 showed", "What screen 2 showed", "What screen 3 showed"}));
        const QList<QImage> pictures = card.pictures();
        for (int i = 0; i < 3; i++) {
            const QSizeF shown = card.pictureRects()[i].size(), real = pictures[i].size();
            QVERIFY2(std::abs(shown.width() / shown.height() - real.width() / real.height()) < .02, qPrintable(QString::number(i)));
        }
        card.setPictures({desktop_}, false);
        QCOMPARE(names(card), QStringList({"What your screen showed"}));
    }

    // One picture has the words beside it. Several are smaller and take the whole width, with the words below.
    void theWordsStandBesideOnePictureAndBelowSeveral() {
        const auto placed = [](MissCard& card) {
            card.resize(860, card.heightForWidth(860));
            card.show();
            for (int i = 0; i < 12; i++) QApplication::processEvents();
            const QLabel* words = nullptr;
            for (const QLabel* l : card.findChildren<QLabel*>()) if (l->text() == card.advice()) words = l;
            const QRect last = card.pictureRects().last();
            return words ? words->mapTo(&card, QPoint()) - QPoint(last.right(), last.bottom()) : QPoint(-9999, -9999);
        };
        MissCard one, two;
        one.setPictures({desktop_}, false);
        two.setPictures({desktop_, desktop_}, false);
        QVERIFY(placed(one).x() > 0 && placed(one).y() < 0);
        QVERIFY(placed(two).y() > 0);
    }

    void aScreenThatCameOutBlackIsExplained() {
        Rig r(*kit_);
        QImage black(1920, 1080, QImage::Format_RGB32);
        black.fill(Qt::black);
        r.capture(black);
        QCOMPARE(r.home.status(), kNoMap);                           // the message stays the one of the specification
        QVERIFY(r.missShows());
        QVERIFY(r.miss()->title().contains("black"));
        QVERIFY2(r.miss()->advice().contains("Borderless Window"), qPrintable(r.miss()->advice()));
        r.capture(desktop_);
        QVERIFY(!r.miss()->title().contains("black"));
    }

    // The app's own window is cut out of the picture, so a map behind it cannot be found
    void aWindowOfTheAppInFrontOfTheScreenIsNamedAsAPossibleCause() {
        Rig r(*kit_);
        const QRect all(0, 0, 1920, 1080);
        const QString move = "If Ring Predictor's own window is in front of your map, move the window away and try again.";
        r.capture(blankOut(desktop_, all, 1.0, {QRect(300, 100, 1288, 754)}));
        QCOMPARE(r.home.status(), kNoMap);                           // the message stays the one of the specification
        QVERIFY2(r.miss()->advice().startsWith("Is your map in this picture?") && r.miss()->advice().endsWith(move), qPrintable(r.miss()->advice()));
        r.capture(blankOut(desktop_, all, 1.0, {QRect(1700, 980, 300, 200)}));       // a corner of it hides no map
        QVERIFY2(!r.miss()->advice().contains(move), qPrintable(r.miss()->advice()));
        r.capture(desktop_);
        QVERIFY(!r.miss()->advice().contains(move));

        MissCard card;                                               // on either screen
        card.setPictures({desktop_, blankOut(desktop_, all, 1.0, {QRect(300, 100, 1288, 754)})}, false);
        QVERIFY2(card.advice().startsWith("Is your map in one of these pictures?") && card.advice().endsWith(move), qPrintable(card.advice()));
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
        r.flow.readImage(ring2_, "my picture");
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
        r.flow.readImage(desktop_, "the pasted picture");
        r.settle();
        QVERIFY(r.home.status().startsWith("No map detected in the pasted picture"));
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
        r.capture(desktop_);
        QVERIFY(r.miss()->notice().isEmpty());                       // that was about the picture before
    }

    void theCardOfAMissLooksLikeTheOthersOnThePage() {
        Rig r(*kit_);
        r.capture(desktop_);
        QVERIFY(qobject_cast<Card*>(r.miss()));
        const QImage shot = r.miss()->grab().toImage();
        const QList<QRect> pictures = r.miss()->pictureRects();
        QCOMPARE(yellowOutside(shot, pictures), 0);
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().surface);
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().line);          // it asks for nothing
        QCOMPARE(shot.pixelColor(pictures.first().topLeft()), colors().surface);  // round corners
    }

    void theCardOfAMissFitsEveryColumn() {
        const QImage hidden = blankOut(desktop_, QRect(0, 0, 1920, 1080), 1.0, {QRect(300, 100, 1288, 754)});       // with the longest advice
        const QList<QList<QImage>> sets = {{desktop_}, {hidden}, {desktop_, kit_->desktop(5, 720)}, {hidden, desktop_, kit_->desktop(5, 720)}};
        for (const QList<QImage>& set : sets) for (bool blank : {false, true}) {
            MissCard card;
            card.setPictures(set, blank);
            card.say("Saved: C:\\Users\\Me\\Pictures\\ring-predictor-screen.png");
            card.show();
            for (int width : {404, 520, 700, 860}) {
                card.resize(width, card.heightForWidth(width));
                QApplication::processEvents();
                QCOMPARE(card.width(), width);                                   // it does not insist on more
                QVERIFY2(crowded::trouble(&card).isEmpty(), qPrintable(QString("%1 pictures, %2 px: %3").arg(set.size()).arg(width).arg(crowded::trouble(&card))));
                for (const QRect& picture : card.pictureRects()) QVERIFY(picture.width() >= 200);      // big enough to know the map in it
            }
        }
    }

    // ---- The app's own window in front of the game's map
    void aRingReadAroundTheAppsWindowComesWithAWarning() {
        Rig r(*kit_);
        r.capture(blankOut(kit_->screen("E-DISTRICT", 1, .455, .550, 2, .495, .563), QRect(0, 0, 1920, 1080), 1.0, {QRect(204, 574, 1288, 754)}));
        QCOMPARE(r.state.mapName(), QString("E-DISTRICT"));
        QVERIFY(r.state.ring(2));
        QCOMPARE(r.home.status(), QString("E-District, Ring 2 read off your screen. Ring Predictor's window hid part of the map: check the ring, then confirm."));
        QCOMPARE(r.card()->ringNote(), QString("Confidence: medium"));       // never high when part of the map is unknown
        QVERIFY2(r.overlay.note().endsWith("Part of the map was hidden. Not confirmed yet."), qPrintable(r.overlay.note()));
    }
    void whenTheAppsWindowIsInTheWayItSaysWhatToDo() {
        Rig r(*kit_);
        r.capture(blankOut(kit_->screen("BROKEN MOON", 1, .573, .437, 2, .516, .549), QRect(0, 0, 1920, 1080), 1.0, {QRect(705, 58, 1288, 754)}));
        const QString text = "Broken Moon, but no ring found. Move Ring Predictor's window off the map and read it again.";
        QCOMPARE(r.state.mapName(), QString("BROKEN MOON"));
        QVERIFY(!r.state.hasPlacedRings());
        QCOMPARE(r.home.status(), text);
        QVERIFY2(r.overlay.lines().join(' ').contains(text), qPrintable(r.overlay.lines().join(" | ")));     // whole, on the overlay too
    }

    void ring1InFullViewBesideTheAppsWindowIsNoReasonToMoveIt() {
        Rig r(*kit_);
        r.capture(blankOut(kit_->screen("STORM POINT", 0, 0, 0, 1, .36, .5), QRect(0, 0, 1920, 1080), 1.0, {QRect(1210, 200, 1288, 754)}));
        QCOMPARE(r.home.status(), QString("Storm Point, Ring 1 only. The odds start at Ring 2: read the map again once Ring 2 shows."));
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

    void theCardLooksLikeTheOthersOnThePageAndAsks() {
        Rig r(*kit_);
        r.capture(ring2_);
        QVERIFY(r.cardShows());
        QVERIFY(qobject_cast<Card*>(r.card()));
        // the cut-out is the game's own picture; the card around it is the app's
        const QImage shot = r.card()->grab().toImage();
        const QRect picture = r.card()->pictureRect();
        QCOMPARE(yellowOutside(shot, {picture}), 0);
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().surface);
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().accent);        // the frame of a card that waits for an answer
        for (const QPoint& corner : {picture.topLeft(), picture.topRight(), picture.bottomLeft(), picture.bottomRight()})
            QCOMPARE(shot.pixelColor(corner), colors().surface);                 // round corners
        QVERIFY(shot.pixelColor(picture.center()) != colors().surface);
    }

    void theCardFitsEveryColumn() {
        ConfirmCard card;
        ConfirmCard::Reading reading;
        reading.title = "Read from Screenshot 2026-12-27 at 14.03.22.png";
        reading.picture = ring2_.copy(400, 0, 1080, 1080);
        for (const MapInfo& map : kit_->data->maps) reading.maps << QString::fromStdString(map.name);
        reading.map = kit_->map("WORLD'S EDGE");
        reading.ring = 3;
        reading.mapNote = "No match with World's Edge";
        reading.ringNote = "Confidence: medium";
        card.setReading(reading);
        card.show();
        for (int width : {404, 520, 700, 860}) {
            card.resize(width, card.heightForWidth(width));
            QApplication::processEvents();
            QCOMPARE(card.width(), width);                                       // it does not insist on more
            QVERIFY2(crowded::trouble(&card).isEmpty(), qPrintable(QString("%1 px: %2").arg(width).arg(crowded::trouble(&card))));
            const auto place = [&](QWidget* w) { return QRect(w->mapTo(&card, QPoint()), w->size()); };
            QVERIFY((place(card.mapChoice()) | place(card.ringChoice())).width() <= 460);        // nor stretch short names over all of it
        }
        QCOMPARE(card.mapChoice()->accessibleName(), QString("Map"));
        QCOMPARE(card.ringChoice()->accessibleName(), QString("Ring"));
    }

    void thePictureOnTheCardKeepsItsShape() {
        ConfirmCard card;
        ConfirmCard::Reading reading;
        reading.title = "Read from map.png";
        reading.maps = QStringList{"E-DISTRICT"};
        reading.picture = QImage(640, 320, QImage::Format_RGB32);
        reading.picture.fill(QColor(0, 90, 200));
        card.setReading(reading);
        card.resize(700, card.heightForWidth(700));
        card.show();
        QVERIFY(QTest::qWaitForWindowExposed(&card));
        const auto shape = [&] {
            const QImage shot = card.grab().toImage();
            QRect blue;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) if (shot.pixelColor(x, y) == QColor(0, 90, 200)) blue |= QRect(x, y, 1, 1);
            return blue;
        };
        const QRect shown = shape();
        QCOMPARE(shown.width(), card.pictureRect().width());
        QVERIFY2(std::abs(shown.width() - 2 * shown.height()) <= 2, qPrintable(QString("%1 x %2").arg(shown.width()).arg(shown.height())));
        QVERIFY(std::abs(shown.center().y() - card.pictureRect().center().y()) <= 1);

        reading.picture = QImage();                                  // a map the user named, and nothing cut out for it
        card.setReading(reading);
        QVERIFY(!shape().isValid());
        QStringList texts;
        for (const QLabel* l : card.findChildren<QLabel*>()) texts << l->text();
        QVERIFY(texts.contains("No picture"));
    }

    void aLongFileNameLosesItsMiddle() {
        Rig r(*kit_);
        r.flow.readImage(ring2_, "Screenshot_2026-12-27_140322_Apex_Legends_E-District_ranked_with_the_squad_final.png");
        r.settle();
        QVERIFY(r.cardShows());
        for (const QString& text : {r.card()->title(), r.home.status()}) {
            QVERIFY2(text.contains(QChar(0x2026)) && text.contains("Screenshot_2026") && text.contains("final.png"), qPrintable(text));
            QVERIFY2(!text.contains("ranked"), qPrintable(text));
        }
        QVERIFY(r.card()->minimumSizeHint().width() <= 404);                     // the narrowest column of the page
    }
};

QTEST_MAIN(TestCaptureFlow)
#include "tst_captureflow.moc"
