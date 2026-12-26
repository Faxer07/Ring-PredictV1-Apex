// The overlay: a small window that lies over the game, lets every click and key through, and says where the ring
// is likely to close. Its place, size and opacity are remembered.
#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QScreen>
#include <QTemporaryDir>

#include "DataModels.h"
#include "GameState.h"
#include "OverlayWindow.h"
#include "SettingsManager.h"
#include "Theme.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace rp;

namespace {

std::string readText(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}
int count(const QImage& image, bool (*is)(const QColor&)) {
    int n = 0;
    for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) n += is(image.pixelColor(x, y));
    return n;
}
bool reddish(const QColor& c) { return c.red() > 200 && c.green() < 90 && c.blue() < 90; }
bool whitish(const QColor& c) { return c.red() > 215 && c.green() > 215 && c.blue() > 215; }

} // namespace

class TestOverlay : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;

    struct Rig {
        QTemporaryDir dir;
        SettingsManager settings{dir.filePath("config.json")};
        GameState state;
        std::unique_ptr<OverlayWindow> overlay;
        explicit Rig(const std::shared_ptr<const DataSet>& data, const QRect& saved = QRect()) : state(data) {
            settings.load();
            if (saved.isValid()) settings.setOverlayGeometry(saved);
            overlay = std::make_unique<OverlayWindow>(&state, &settings);
        }
        void show() {
            overlay->toggle();
            [&] { QVERIFY(QTest::qWaitForWindowExposed(overlay.get())); }();
        }
        QString all() const { return overlay->lines().join(" | "); }
    };

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
    }

    void itLiesOnTopAndLetsEveryClickAndKeyThrough() {
        Rig r(data_);
        const Qt::WindowFlags f = r.overlay->windowFlags();
        QVERIFY(f & Qt::WindowStaysOnTopHint);
        QVERIFY(f & Qt::FramelessWindowHint);
        QVERIFY(f & Qt::WindowTransparentForInput);                  // the mouse goes through to the game
        QVERIFY(f & Qt::WindowDoesNotAcceptFocus);                   // and it never takes the keyboard
        QVERIFY((f & Qt::WindowType_Mask) == Qt::Tool);              // no button on the taskbar
        QVERIFY(r.overlay->testAttribute(Qt::WA_ShowWithoutActivating));
        QCOMPARE(r.overlay->focusPolicy(), Qt::NoFocus);
        QVERIFY(r.overlay->isWindow() && !r.overlay->parentWidget());   // minimizing the main window leaves it up
    }

    void itStartsHiddenAndTheHotkeyTogglesIt() {
        Rig r(data_);
        QSignalSpy shown(r.overlay.get(), &OverlayWindow::shownChanged);
        QVERIFY(!r.overlay->isVisible());
        r.overlay->toggle();
        QVERIFY(r.overlay->isVisible());
        r.overlay->toggle();
        QVERIFY(!r.overlay->isVisible());
        QCOMPARE(shown.count(), 2);
        QCOMPARE(shown[0][0].toBool(), true);
        QCOMPARE(shown[1][0].toBool(), false);
    }

    void switchedOffInSettingsTheHotkeyDoesNothing() {
        Rig r(data_);
        r.settings.setOverlayEnabled(false);
        r.overlay->toggle();
        QVERIFY(!r.overlay->isVisible());
        r.overlay->reveal();
        QVERIFY(!r.overlay->isVisible());
        r.settings.setOverlayEnabled(true);
        r.overlay->toggle();
        QVERIFY(r.overlay->isVisible());
        r.settings.setOverlayEnabled(false);                         // switching it off takes it off the screen
        QVERIFY(!r.overlay->isVisible());
    }

    void revealShowsItAndLeavesItShowing() {
        Rig r(data_);
        r.overlay->reveal();
        QVERIFY(r.overlay->isVisible());
        r.overlay->reveal();
        QVERIFY(r.overlay->isVisible());
    }

    void itSaysTheRingTheBestSpotAndTheNextBest() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        const Results& res = r.state.results();
        QVERIFY(res.hasPrediction && res.spots.size() == 3);
        r.show();
        const QStringList lines = r.overlay->lines();
        QCOMPARE(lines.value(0), QString("RING 2 ON E-DISTRICT"));
        QVERIFY(lines.contains(res.spots[0].percent));               // the probability
        QVERIFY(lines.contains(res.spots[0].location));              // where it closes
        QVERIFY(lines.contains(res.spots[0].offset));
        QVERIFY(lines.contains(res.spots[1].line));                  // "25% — LOCATION"
        QVERIFY(lines.contains(res.spots[2].line));
        QVERIFY(lines.contains(res.spots[1].offset));                // and which way each lies from the ring's middle
        QVERIFY(lines.contains(res.spots[2].offset));
        QVERIFY(res.spots[1].line.contains(QString::fromUtf8(" — ")));
    }

    void itFollowsTheSession() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QString before = r.all();
        r.state.setStage(3);
        r.state.placeRing(3, 1500, 1000);
        QVERIFY(r.all() != before);
        QCOMPARE(r.overlay->lines().value(0), QString("RING 3 ON E-DISTRICT"));
        r.state.setMapByName("OLYMPUS");
        QVERIFY(r.overlay->lines().value(0).endsWith("ON OLYMPUS"));
    }

    void beforeARingIsPlacedItShowsNoOdds() {
        Rig r(data_);
        r.show();
        QVERIFY(r.state.isExample());
        const QString all = r.all();
        QVERIFY2(all.contains("NO RING YET"), qPrintable(all));
        QVERIFY(!all.contains("%"));                                  // the example ring's odds are not the player's
        r.overlay->setIdleText("NO RING YET. PRESS ALT+Z WITH THE MAP OPEN.");
        QVERIFY(r.all().contains("PRESS ALT+Z WITH THE MAP OPEN"));
    }

    void ringsThatCannotBeRightShowTheWarningInsteadOfOdds() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.state.setStage(3);
        r.state.placeRing(3, 400, 400);                              // far outside Ring 2
        QVERIFY(!r.state.results().hasPrediction);
        r.show();
        const QString all = r.all();
        QVERIFY2(all.contains("STICKS OUT OF YOUR RING 2"), qPrintable(all));
        QVERIFY(!all.contains(QString::fromUtf8(" — ")));
    }

    void atFullOpacityItStaysALayeredWindow() {
        // On Windows a window is click-through only while it is a layered one, and Qt keeps a window layered only
        // while its opacity is below 1. So 100% is drawn a hair under 1: it looks solid and the clicks still pass.
        Rig r(data_);
        r.settings.setOverlayOpacity(100);
        r.show();
        QVERIFY(r.overlay->windowOpacity() < 1.0);
        QVERIFY(r.overlay->windowOpacity() > .99);
        r.overlay->setAdjusting(true);                               // while it is moved too: nothing flickers in between
        QVERIFY(r.overlay->windowOpacity() < 1.0);
        QVERIFY(r.overlay->windowOpacity() > .99);
    }

    void opacityIs70PercentAndFollowsTheSetting() {
        Rig r(data_);
        r.show();
        QVERIFY(qAbs(r.overlay->windowOpacity() - .70) < .01);
        r.settings.setOverlayOpacity(35);
        QVERIFY(qAbs(r.overlay->windowOpacity() - .35) < .01);
        r.settings.setOverlayOpacity(100);
        QVERIFY(qAbs(r.overlay->windowOpacity() - 1.0) < .01);
    }

    void itFirstAppearsCenteredInTheUpperPartOfTheScreen() {
        Rig r(data_);
        r.show();
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        QCOMPARE(r.overlay->geometry(), defaultOverlayRect(screen));
        QVERIFY(qAbs(r.overlay->geometry().center().x() - screen.center().x()) <= 1);
    }

    void itComesBackWhereItWasLeft() {
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        const QRect saved(screen.x() + 40, screen.y() + 60, 520, 240);
        Rig r(data_, saved);
        r.show();
        QCOMPARE(r.overlay->geometry(), saved);
    }

    void aPlaceOnAScreenThatIsGoneIsBroughtBackIntoView() {
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        Rig r(data_, QRect(screen.right() + 4000, screen.bottom() + 3000, 440, 190));
        r.show();
        QVERIFY(screen.contains(r.overlay->geometry()));
    }

    void adjustModeTakesTheMouseSoItCanBeMoved() {
        Rig r(data_);
        r.show();
        QSignalSpy adjusting(r.overlay.get(), &OverlayWindow::adjustingChanged);
        r.overlay->setAdjusting(true);
        QVERIFY(r.overlay->isAdjusting());
        QVERIFY(r.overlay->isVisible());
        QVERIFY(!(r.overlay->windowFlags() & Qt::WindowTransparentForInput));
        QVERIFY(r.overlay->windowFlags() & Qt::WindowDoesNotAcceptFocus);       // still no keyboard
        QVERIFY(r.overlay->windowFlags() & Qt::WindowStaysOnTopHint);
        QCOMPARE(adjusting.count(), 1);
        QVERIFY(r.all().contains("DRAG"));

        const QPoint from = r.overlay->pos();
        QTest::mousePress(r.overlay.get(), Qt::LeftButton, {}, QPoint(60, 70));
        QTest::mouseMove(r.overlay.get(), QPoint(100, 100));          // 40 right, 30 down
        QCOMPARE(r.overlay->pos(), from + QPoint(40, 30));
        QVERIFY(!r.settings.settings().overlayGeometry.isValid());   // remembered when the button comes up
        QTest::mouseRelease(r.overlay.get(), Qt::LeftButton, {}, QPoint(60, 70));
        QCOMPARE(r.overlay->pos(), from + QPoint(40, 30));
        QCOMPARE(r.settings.settings().overlayGeometry, r.overlay->geometry());
        SettingsManager again(r.dir.filePath("config.json"));
        again.load();
        QCOMPARE(again.settings().overlayGeometry, r.overlay->geometry());      // on disk
    }

    void draggingTheCornerResizesIt() {
        Rig r(data_);
        r.show();
        r.overlay->setAdjusting(true);
        const QRect from = r.overlay->geometry();
        QTest::mousePress(r.overlay.get(), Qt::LeftButton, {}, QPoint(from.width() - 5, from.height() - 5));
        QTest::mouseMove(r.overlay.get(), QPoint(from.width() + 75, from.height() + 35));
        QTest::mouseRelease(r.overlay.get(), Qt::LeftButton, {}, QPoint(from.width() + 75, from.height() + 35));
        QCOMPARE(r.overlay->pos(), from.topLeft());
        QCOMPARE(r.overlay->size(), from.size() + QSize(80, 40));
        QCOMPARE(r.settings.settings().overlayGeometry, r.overlay->geometry());
        // it cannot be made too small to read
        const QRect big = r.overlay->geometry();
        QTest::mousePress(r.overlay.get(), Qt::LeftButton, {}, QPoint(big.width() - 5, big.height() - 5));
        QTest::mouseMove(r.overlay.get(), QPoint(-400, -400));
        QTest::mouseRelease(r.overlay.get(), Qt::LeftButton, {}, QPoint(-400, -400));
        QCOMPARE(r.overlay->size(), OverlayWindow::smallest());
    }

    void theTextGrowsWithTheWindow() {
        Rig r(data_);
        r.show();
        QVERIFY(qAbs(r.overlay->scale() - 1.0) < .01);
        r.overlay->resize(880, 380);
        QVERIFY(qAbs(r.overlay->scale() - 2.0) < .01);
        r.overlay->resize(880, 190);                                  // only wider: nothing to gain
        QVERIFY(qAbs(r.overlay->scale() - 1.0) < .01);
    }

    void doneEndsAdjustModeAndItLetsClicksThroughAgain() {
        Rig r(data_);
        r.show();
        r.overlay->setAdjusting(true);
        QSignalSpy adjusting(r.overlay.get(), &OverlayWindow::adjustingChanged);
        QVERIFY(r.overlay->doneRect().isValid());
        QVERIFY(r.all().contains("DONE"));
        QTest::mouseClick(r.overlay.get(), Qt::LeftButton, {}, r.overlay->doneRect().center());
        QVERIFY(!r.overlay->isAdjusting());
        QVERIFY(r.overlay->windowFlags() & Qt::WindowTransparentForInput);
        QVERIFY(r.overlay->isVisible());
        QCOMPARE(adjusting.count(), 1);
        QCOMPARE(adjusting[0][0].toBool(), false);
        QVERIFY(!r.overlay->doneRect().isValid());
    }

    void adjustModeShowsTheOverlayAndHidingEndsIt() {
        Rig r(data_);
        r.overlay->setAdjusting(true);                               // asked for while it was hidden
        QVERIFY(r.overlay->isVisible());
        r.overlay->toggle();
        QVERIFY(!r.overlay->isVisible());
        QVERIFY(!r.overlay->isAdjusting());
        r.settings.setOverlayEnabled(false);
        r.overlay->setAdjusting(true);                               // nothing to adjust while it is switched off
        QVERIFY(!r.overlay->isAdjusting());
        QVERIFY(!r.overlay->isVisible());
    }

    void adjustModeHasAContextMenu() {
        Rig r(data_);
        r.show();
        QCOMPARE(r.overlay->contextMenuPolicy(), Qt::NoContextMenu);
        r.overlay->setAdjusting(true);
        QCOMPARE(r.overlay->contextMenuPolicy(), Qt::ActionsContextMenu);
        QStringList names;
        for (QAction* a : r.overlay->actions()) names << a->text();
        QCOMPARE(names, (QStringList{"Done", "Reset Position and Size"}));

        r.overlay->move(r.overlay->pos() + QPoint(90, 50));
        r.overlay->actions()[1]->trigger();
        const QRect home = defaultOverlayRect(QGuiApplication::primaryScreen()->availableGeometry());
        QCOMPARE(r.overlay->geometry(), home);
        QCOMPARE(r.settings.settings().overlayGeometry, home);
        r.overlay->actions()[0]->trigger();
        QVERIFY(!r.overlay->isAdjusting());
        QCOMPARE(r.overlay->contextMenuPolicy(), Qt::NoContextMenu);
    }

    void itIsEasierToSeeWhileItIsBeingAdjusted() {
        Rig r(data_);
        r.settings.setOverlayOpacity(20);
        r.show();
        r.overlay->setAdjusting(true);
        QVERIFY(r.overlay->windowOpacity() > .89);                    // 90%, as near as a window's opacity can be set
        r.overlay->setAdjusting(false);
        QVERIFY(qAbs(r.overlay->windowOpacity() - .20) < .01);
    }

    void aMessageShowsForAWhileAndThenGoes() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QString message = QString::fromUtf8("No map detected — open the map and try again.");
        r.overlay->say(message, true, 250);
        QVERIFY(r.overlay->lines().contains(message));
        QVERIFY(r.overlay->lines().contains(r.state.results().spots[0].location));   // the odds stay
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay->lines().contains(message), 3000);
    }

    void aLongMessageIsShownWithItsBeginning_data() {
        QTest::addColumn<bool>("odds"); QTest::addColumn<QSize>("size");
        QTest::newRow("under the odds") << true << kOverlaySize;
        QTest::newRow("before a ring is placed") << false << kOverlaySize;
        QTest::newRow("at the smallest size") << true << kOverlayMinimum;
    }
    void aLongMessageIsShownWithItsBeginning() {
        // the name of a map the user added can make a message three lines long
        QFETCH(bool, odds); QFETCH(QSize, size);
        Rig r(data_);
        if (odds) r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        r.overlay->resize(size);
        const QString rest = " AFTER DARK, BUT NO RING FOUND. MOVE RING PREDICTOR'S WINDOW OFF THE MAP AND READ IT AGAIN, OR TAP THE MAP TO PLACE IT.";
        r.overlay->say("KINGS CANYON" + rest, true);
        const QImage one = r.overlay->grab().toImage();
        r.overlay->say("KINGS GARDEN" + rest, true);
        QVERIFY(r.overlay->grab().toImage() != one);                 // two names, two pictures: the first words can be read
    }

    void aNoteStaysUntilItIsTakenAway() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        r.overlay->setNote("MATCH 86% (HIGH). NOT CONFIRMED YET.");
        QVERIFY(r.overlay->lines().contains("MATCH 86% (HIGH). NOT CONFIRMED YET."));
        r.overlay->say("READING THE MAP...", false, 200);            // a message stands in front of the note
        QVERIFY(!r.overlay->lines().contains("MATCH 86% (HIGH). NOT CONFIRMED YET."));
        QTRY_VERIFY_WITH_TIMEOUT(r.overlay->lines().contains("MATCH 86% (HIGH). NOT CONFIRMED YET."), 3000);
        r.overlay->setNote(QString());
        QVERIFY(!r.all().contains("NOT CONFIRMED"));
    }

    void itCanStepOutOfTheWayOfACapture() {
        Rig r(data_);
        r.show();
        r.overlay->setConcealed(true);
        QCOMPARE(r.overlay->windowOpacity(), 0.0);
        QVERIFY(r.overlay->isVisible());
        r.overlay->setConcealed(false);
        QVERIFY(qAbs(r.overlay->windowOpacity() - .70) < .01);
    }

    void onlyNewerWindowsLeavesItOutOfCaptures_data() {
        QTest::addColumn<int>("major"); QTest::addColumn<int>("minor"); QTest::addColumn<int>("build"); QTest::addColumn<bool>("can");
        QTest::newRow("Windows 8.1") << 6 << 3 << 9600 << false;
        QTest::newRow("Windows 10, version 1809") << 10 << 0 << 17763 << false;
        QTest::newRow("Windows 10, version 1909") << 10 << 0 << 18363 << false;
        QTest::newRow("Windows 10, version 2004") << 10 << 0 << 19041 << true;
        QTest::newRow("Windows 11") << 10 << 0 << 22000 << true;
    }
    void onlyNewerWindowsLeavesItOutOfCaptures() {
        QFETCH(int, major); QFETCH(int, minor); QFETCH(int, build);
        QTEST(OverlayWindow::canExcludeFromCapture(QOperatingSystemVersion(QOperatingSystemVersion::Windows, major, minor, build)), "can");
    }

    void itCountsAsLeftOutOfCapturesOnlyWhenTheSystemConfirmsIt() {
        // otherwise nobody makes it step aside, and it ends up in the picture that is read
        Rig r(data_);
        r.show();
        bool confirmed = false;
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() == QLatin1String("windows")) {
            DWORD affinity = 0;
            QVERIFY(GetWindowDisplayAffinity(HWND(r.overlay->winId()), &affinity));
            confirmed = affinity == 0x11;                             // WDA_EXCLUDEFROMCAPTURE
        }
#endif
        QCOMPARE(r.overlay->isExcludedFromCapture(), confirmed);
    }

    void itIsBlackWithARedFrameWhiteWordsAndNoYellow() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QImage shot = r.overlay->grab().toImage();
        QCOMPARE(count(shot, Theme::isYellow), 0);
        QVERIFY(reddish(shot.pixelColor(0, shot.height() / 2)));     // the frame
        QVERIFY(reddish(shot.pixelColor(shot.width() / 2, 0)));
        QVERIFY(reddish(shot.pixelColor(shot.width() - 1, shot.height() - 1)));
        QCOMPARE(shot.pixelColor(shot.width() - 8, shot.height() / 2), colors().background);
        QVERIFY(count(shot, whitish) > 800);
        // nothing but black, white, gray and red
        int other = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
            const QColor c = shot.pixelColor(x, y);
            const bool gray = qAbs(c.red() - c.green()) < 12 && qAbs(c.green() - c.blue()) < 12;
            const bool red = c.red() >= c.green() + 12 && qAbs(c.green() - c.blue()) < 12;
            other += !gray && !red;
        }
        QCOMPARE(other, 0);
    }

    void aScreenReaderIsToldWhatItSays() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        QCOMPARE(r.overlay->accessibleName(), QString("Ring Predictor overlay"));
        QVERIFY(r.overlay->accessibleDescription().contains(r.state.results().spots[0].location));
    }
};

QTEST_MAIN(TestOverlay)
#include "tst_overlay.moc"
