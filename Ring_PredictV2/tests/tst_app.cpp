// The whole application put together, driven the way a person would: the hotkeys, the upload button, the pages,
// the overlay, the data files and the settings file. These follow the acceptance criteria of the specification.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QDropEvent>
#include <QFontInfo>
#include <QLabel>
#include <QMimeData>
#include <QRegularExpression>
#include <QScreen>
#include <QTemporaryDir>

#include "App.h"
#include "AppWindow.h"
#include "CaptureCards.h"
#include "CaptureFlow.h"
#include "DataModels.h"
#include "GameState.h"
#include "HomePage.h"
#include "HotkeyManager.h"
#include "MakeWay.h"
#include "MapRenderer.h"
#include "MapsPage.h"
#include "OverlayWindow.h"
#include "PoiDetailPage.h"
#include "ScreenshotManager.h"
#include "SettingsManager.h"
#include "SettingsPage.h"
#include "ShotKit.h"
#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {

// Plays the operating system for the hotkeys: remembers what is registered, can be told that another program owns
// a combination, and presses one.
class FakeSystem : public HotkeyBackend {
public:
    bool registerHotkey(int id, const Hotkey& key) override {
        if (taken.contains(key.toString())) return false;
        registered[id] = key.toString();
        return true;
    }
    void unregisterHotkey(int id) override { registered.remove(id); }
    bool isGlobal() const override { return true; }
    bool press(const QString& combination) {
        const int id = registered.key(combination, -1);
        if (id < 0 || !pressed) return false;
        pressed(id);
        return true;
    }
    QMap<int, QString> registered;
    QStringList taken;
};

template <typename T> T* withText(QWidget* root, const QString& text) {
    for (T* w : root->findChildren<T*>()) if (w->text() == text) return w;
    return nullptr;
}
template <typename T> bool shows(QWidget* root, const QString& text) {
    for (T* w : root->findChildren<T*>()) if (w->text() == text && w->isVisibleTo(root)) return true;
    return false;
}
// What the Home page says about the hotkeys, the way a screen reader says it
QString hotkeyHint(App* app) {
    for (KeyHints* k : app->home()->findChildren<KeyHints*>()) if (k->isVisibleTo(app->home())) return k->accessibleName();
    return {};
}
// The problems the Home page reports
QStringList problems(App* app) {
    QStringList out;
    for (Notice* n : app->home()->findChildren<Notice*>()) if (n->isVisibleTo(app->home()) && n->isProblem()) out << n->text();
    return out;
}
QString fileText(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
void writeText(const QString& path, const QString& text) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) qFatal("cannot write %s", qPrintable(path));
    f.write(text.toUtf8());
}

} // namespace

class TestApp : public QObject {
    Q_OBJECT

    std::unique_ptr<shotkit::Kit> kit_;
    QImage ring2_, desktop_;
    const QString kNoMap = QString::fromUtf8("No map detected — open the map and try again.");

    struct Rig {
        QTemporaryDir dir;
        FakeSystem* system = nullptr;
        QStringList taken;                 // combinations another program holds when the app starts
        std::unique_ptr<App> app;
        int grabs = 0;
        QList<QImage> screens;

        Rig() { start(); }
        explicit Rig(const std::function<void(Rig&)>& before) { before(*this); start(); }
        ~Rig() { app.reset(); }

        void start() {
            app.reset();
            App::Options options;
            options.dataDir = dataDir();
            options.settingsFile = settingsFile();
            options.hotkeyBackend = [this](QWidget*) {
                auto made = std::make_unique<FakeSystem>();
                made->taken = taken;
                system = made.get();
                return made;
            };
            app = std::make_unique<App>(options);
            app->home()->map()->setAnimated(false);
            app->flow()->settleMilliseconds = 10;
            app->shots()->grabScreens = [this](const QList<QRect>&) { grabs++; return screens; };
            app->shots()->moreLooks = {};
            app->window()->resize(1360, 840);
            app->window()->move(40, 40);
            app->show();
            [&] { QVERIFY(QTest::qWaitForWindowExposed(app->window())); }();
        }
        QString dataDir() const { return dir.filePath("data"); }
        QString settingsFile() const { return dir.filePath("config.json"); }
        void settle() {
            [&] { QTRY_VERIFY_WITH_TIMEOUT(!app->flow()->isBusy(), 60000); }();
            QApplication::processEvents();
        }
        void capture(const QImage& screen) {
            screens = {screen};
            [&] { QVERIFY(system->press("ALT+Z")); }();
            settle();
        }
        QWidget* w() const { return app->window(); }
    };

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        kit_ = std::make_unique<shotkit::Kit>();
        ring2_ = kit_->screen("E-DISTRICT", 1, .50, .52, 2, .53, .49);
        desktop_ = kit_->desktop();
    }

    // ---- Launch and defaults

    void itLaunchesWithTheMainWindowAndTheOverlay() {
        Rig r;
        QVERIFY(r.app->window()->isVisible());
        QVERIFY(r.app->overlay()->isVisible());
        QCOMPARE(r.app->window()->currentPage(), AppWindow::Home);
        QVERIFY(r.app->window()->windowTitle().contains("Ring Predictor"));
    }

    void theWindowOpensAsBigAsThePagesLikeUnlessItWasGivenASize() {
        Rig r;
        QCOMPARE(r.app->window()->size(), QSize(1360, 840));             // what the rig asked for
        QTemporaryDir dir;
        App::Options options;
        options.dataDir = dir.filePath("data");
        options.settingsFile = dir.filePath("config.json");
        options.hotkeyBackend = [](QWidget*) { return std::make_unique<FakeSystem>(); };
        App fresh(options);
        fresh.show();
        QCOMPARE(fresh.window()->geometry(), AppWindow::startPlace(fresh.window()->screen()->availableGeometry()));
    }

    void everyPageStartsAtTheLeftEdgeOfTheBar() {
        Rig r;
        AppWindow* window = r.app->window();
        const auto left = [&](QWidget* w) { return w ? w->mapTo(window, QPoint()).x() : -1; };
        for (const int width : {760, 1060, 1280, 1360, 1440}) {
            window->resize(width, 840);
            const auto settle = [] { for (int i = 0; i < 12; i++) QApplication::processEvents(); };
            QMap<QString, int> at;
            window->showPage(AppWindow::Home);
            settle();
            // in a window that is not tall the headline stands beside the map
            at["Home"] = std::min(left(withText<QLabel>(r.app->home(), "CALL THE LAST RING BEFORE IT CLOSES")), left(r.app->home()->map()));
            window->showPage(AppWindow::Maps);
            settle();
            at["Maps"] = left(withText<QLabel>(r.app->maps(), "MAPS"));
            emit r.app->maps()->poiChosen("E-DISTRICT", "Vibe Isle");
            settle();
            at["Detail"] = left(withText<QAbstractButton>(r.app->detail(), "BACK TO MAPS"));
            window->showPage(AppWindow::Settings);
            settle();
            at["Settings"] = left(withText<QLabel>(r.app->settingsPage(), "SETTINGS"));
            const QImage bar = window->navigationBar()->grab().toImage();
            int tile = 0;                                                // the red tile of the logo
            while (tile < 100 && bar.pixelColor(tile, bar.height() / 2).red() < 200) tile++;
            for (const QString& page : at.keys()) QVERIFY2(at[page] == tile, qPrintable(QString("%1 wide: %2 starts at %3, the bar at %4").arg(width).arg(page).arg(at[page]).arg(tile)));
        }
    }

    void aSecondCopySaysSoInTheLookOfTheApp() {
        // the font Windows keeps for message boxes, which the font of the app does not replace
        QApplication::setFont(QFont(QStringLiteral("DejaVu Serif"), 9), "QMessageBox");
        QStringList said, typefaces;
        int otherColors = 0;
        QColor ground;
        QTimer::singleShot(0, this, [&] {                            // looks only: the checks come once the box is closed
            QWidget* box = QApplication::activeModalWidget();
            if (!box) return;
            for (QLabel* l : box->findChildren<QLabel*>()) if (l->isVisible() && !l->text().isEmpty()) { said << l->text(); typefaces << QFontInfo(l->font()).family(); }
            for (QAbstractButton* b : box->findChildren<QAbstractButton*>()) if (b->isVisible()) typefaces << QFontInfo(b->font()).family();
            const QImage shot = box->grab().toImage();
            // black, red, white and what lies between them have as much green as blue, and never more than red
            for (int y = 0; y < shot.height(); y++)
                for (int x = 0; x < shot.width(); x++) {
                    const QColor c = shot.pixelColor(x, y);
                    if (qAbs(c.green() - c.blue()) > 8 || c.green() > c.red() + 8) otherColors++;
                }
            ground = shot.pixelColor(2, 2);
            box->close();
        });
        App::sayAlreadyRunning();
        QCOMPARE(ground, colors().surface);
        QCOMPARE(said, QStringList{"Ring Predictor is already running."});
        QCOMPARE(typefaces, (QStringList{"Barlow", "Barlow"}));
        QCOMPARE(otherColors, 0);
    }

    void theDefaultsAreTheOnesTheSpecificationNames() {
        Rig r;
        QCOMPARE(r.system->registered.values(), (QList<QString>{"ALT+Z", "ALT+Y"}));     // capture, overlay
        QCOMPARE(r.app->hotkeys()->binding(HotkeyAction::Capture).toString(), QString("ALT+Z"));
        QCOMPARE(r.app->hotkeys()->binding(HotkeyAction::Overlay).toString(), QString("ALT+Y"));
        QVERIFY(r.app->settings()->settings().overlayEnabled);
        QCOMPARE(r.app->settings()->settings().overlayOpacity, 70);
        r.app->overlay()->say(QString());                            // it has said what it is
        QVERIFY(qAbs(r.app->overlay()->windowOpacity() - .70) < .01);
        QCOMPARE(r.app->state()->mapName(), QString("E-DISTRICT"));
        QCOMPARE(r.app->state()->stage(), 2);
        QVERIFY(withText<QAbstractButton>(r.app->home(), "E-DISTRICT")->isChecked());
        QVERIFY(withText<QAbstractButton>(r.app->home(), "RING 2")->isChecked());
    }

    void theDataFilesAreWrittenWhereAPersonCanEditThem() {
        Rig r;
        for (const QString& name : DataStore::fileNames()) QVERIFY2(QFileInfo::exists(QDir(r.dataDir()).filePath(name)), qPrintable(name));
        QVERIFY(fileText(QDir(r.dataDir()).filePath("maps.json")).contains("\"pois\""));
    }

    void theMapAndRingItOpensOnComeFromTheSettingsFile() {
        Rig r([](Rig& rig) { writeText(rig.settingsFile(), R"({"initialMap": "olympus", "initialRing": 3})"); });
        QCOMPARE(r.app->state()->mapName(), QString("OLYMPUS"));
        QCOMPARE(r.app->state()->stage(), 3);
    }

    // ---- The overlay hotkey

    void theOverlayHotkeyShowsAndHidesTheOverlay() {
        Rig r;
        QVERIFY(r.app->overlay()->isVisible());
        QVERIFY(r.system->press("ALT+Y"));
        QVERIFY(!r.app->overlay()->isVisible());
        QVERIFY(r.system->press("ALT+Y"));
        QVERIFY(r.app->overlay()->isVisible());
        QVERIFY(!r.app->overlay()->isActiveWindow());                // it never takes the keyboard
        QVERIFY(r.app->overlay()->windowFlags() & Qt::WindowStaysOnTopHint);
        QVERIFY(r.app->overlay()->windowFlags() & Qt::WindowTransparentForInput);
    }

    void withTheOverlaySwitchedOffTheHotkeyDoesNothing() {
        Rig r;
        r.app->settings()->setOverlayEnabled(false);
        QVERIFY(!r.app->overlay()->isVisible());                     // switching it off takes it down
        r.system->press("ALT+Y");
        QVERIFY(!r.app->overlay()->isVisible());
        r.app->settings()->setOverlayEnabled(true);
        QVERIFY(r.app->overlay()->isVisible());                      // and switching it on shows it
    }

    void anOverlaySwitchedOffStaysOffAtTheNextLaunch() {
        Rig r;
        r.app->settings()->setOverlayEnabled(false);
        r.start();
        QVERIFY(r.app->window()->isVisible());
        QVERIFY(!r.app->overlay()->isVisible());
    }

    // ---- The overlay and the app's own window, which it would lie on

    void atLaunchTheOverlaySaysWhatItIsAndThenMakesWay() {
        Rig r;
        OverlayWindow* overlay = r.app->overlay();
        const QString what = "This is the overlay for your game. It steps aside where it would cover Ring Predictor.";
        QVERIFY(r.app->window()->geometry().intersects(overlay->geometry()));
        QVERIFY(overlay->isVisible());
        QVERIFY(overlay->lines().contains(what));
        QVERIFY(overlay->windowOpacity() > .95);                     // to be read on top of the page
        QTest::qWait(MakeWay::kAtLaunch - 2500);
        QVERIFY(overlay->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 6000);
        QTRY_VERIFY(!overlay->lines().contains(what));
        QVERIFY(qAbs(overlay->windowOpacity() - .70) < .01);
        QVERIFY(r.app->window()->isVisible());
    }

    void theHotkeysBringTheOverlayUpOverTheWindow() {
        Rig r;
        OverlayWindow* overlay = r.app->overlay();
        r.app->makeWay()->stayFor(0);                                // the moment at launch is over
        QVERIFY(!overlay->isVisible());
        QVERIFY(r.system->press("ALT+Y"));
        QVERIFY(overlay->isVisible());
        QVERIFY(r.system->press("ALT+Y"));
        QVERIFY(!overlay->isVisible());
        emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
        QVERIFY(!overlay->isVisible());
        r.capture(ring2_);                                           // in the app the answer is on the page
        QVERIFY(!overlay->isVisible());
        emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
        r.capture(ring2_);                                           // elsewhere it is wanted on the overlay
        QVERIFY(overlay->isVisible());
        QVERIFY(overlay->lines().contains(r.app->state()->results().spots[0].location));
        emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
        QVERIFY(!overlay->isVisible());
    }

    void anOverlayThatLiesElsewhereNeedsNoIntroduction() {
        QTemporaryDir dir;
        App::Options options;
        options.dataDir = dir.filePath("data");
        options.settingsFile = dir.filePath("config.json");
        options.hotkeyBackend = [](QWidget*) { return std::make_unique<FakeSystem>(); };
        App fresh(options);
        fresh.window()->setGeometry(0, 500, 1000, 700);              // below the overlay
        fresh.show();
        QVERIFY(!fresh.window()->frameGeometry().intersects(fresh.overlay()->geometry()));
        QVERIFY(fresh.overlay()->isVisible());
        QVERIFY(!fresh.overlay()->lines().join(' ').contains("steps aside"));
        QVERIFY(qAbs(fresh.overlay()->windowOpacity() - .70) < .01);
        QTest::qWait(MakeWay::kAtLaunch + 500);
        QVERIFY(fresh.overlay()->isVisible());                       // nothing to make way for
    }

    void whatIsChangedAboutTheOverlayCanBeSeen() {
        Rig r;
        OverlayWindow* overlay = r.app->overlay();
        const auto afterAMoment = [&] { r.app->makeWay()->stayFor(0); };
        r.app->window()->showPage(AppWindow::Settings);
        afterAMoment();
        QVERIFY(!overlay->isVisible());
        r.app->settings()->setHotkeys("F6", "F7");
        QVERIFY(!overlay->isVisible());
        r.app->settings()->setOverlayOpacity(40);
        QVERIFY(overlay->isVisible());
        afterAMoment();
        QVERIFY(!overlay->isVisible());
        r.app->settings()->setHotkeys("F8", "F9");                   // nothing about how it looks
        QVERIFY(!overlay->isVisible());
        r.app->settings()->setOverlayEnabled(false);
        QVERIFY(!overlay->isVisible());
        r.app->settings()->setOverlayEnabled(true);
        QVERIFY(overlay->isVisible());
        afterAMoment();
        QVERIFY(!overlay->isVisible());

        overlay->setAdjusting(true);
        QVERIFY(overlay->isVisible());
        QSignalSpy shown(overlay, &OverlayWindow::shownChanged);
        overlay->setAdjusting(false);                                // it can still be seen where it was put
        QVERIFY(overlay->isVisible());
        QCOMPARE(shown.count(), 0);
        afterAMoment();
        QVERIFY(!overlay->isVisible());
    }

    void anOverlayTheUserHidStaysHiddenWhenItsOpacityChanges() {
        Rig r;
        QVERIFY(r.system->press("ALT+Y"));
        QVERIFY(!r.app->overlay()->isVisible());
        r.app->settings()->setOverlayOpacity(40);
        QVERIFY(!r.app->overlay()->isVisible());
    }

    // ---- The capture hotkey

    void theCaptureHotkeyReadsTheMapOffTheScreen() {
        Rig r;
        r.capture(ring2_);
        QCOMPARE(r.grabs, 1);
        QVERIFY(r.app->flow()->isPending());
        QCOMPARE(r.app->state()->mapName(), QString("E-DISTRICT"));
        QVERIFY(r.app->state()->ring(2).has_value());
        QVERIFY(r.app->flow()->card()->isVisibleTo(r.w()));
        QVERIFY(r.app->flow()->card()->mapNote().startsWith("Match "));
        QVERIFY(r.app->overlay()->lines().contains(r.app->state()->results().spots[0].location));
        // the user confirms
        QTest::mouseClick(r.app->flow()->card()->confirmButton(), Qt::LeftButton);
        QVERIFY(!r.app->flow()->isPending());
        QVERIFY(r.app->state()->ring(2).has_value());
    }

    void withoutAMapOnTheScreenItSaysNoMapDetected() {
        Rig r;
        r.capture(desktop_);
        QCOMPARE(r.app->home()->status(), kNoMap);
        QVERIFY(shows<QLabel>(r.w(), kNoMap));
        QVERIFY(r.app->overlay()->lines().contains(kNoMap));
        QVERIFY(!r.app->flow()->isPending());
        QVERIFY(!r.app->state()->hasPlacedRings());
    }

    void pressingTheCaptureHotkeyAgainWhileItWorksIsIgnored() {
        Rig r;
        r.screens = {ring2_};
        QSignalSpy finished(r.app->shots(), &ScreenshotManager::finished);
        QVERIFY(r.system->press("ALT+Z"));
        QVERIFY(r.app->hotkeys()->isBusy(HotkeyAction::Capture));
        r.system->press("ALT+Z");
        r.system->press("ALT+Z");
        r.settle();
        r.system->press("ALT+Y");                                    // the other hotkey is not held up by it
        QCOMPARE(r.grabs, 1);
        QCOMPARE(finished.count(), 1);
        QVERIFY(!r.app->hotkeys()->isBusy(HotkeyAction::Capture));
        r.capture(ring2_);                                           // and afterwards it works again
        QCOMPARE(r.grabs, 2);
    }

    void aCaptureFromAnotherPageBringsTheHomePageUp() {
        Rig r;
        r.app->window()->showPage(AppWindow::Settings);
        r.capture(ring2_);
        QCOMPARE(r.app->window()->currentPage(), AppWindow::Home);
        r.app->window()->showPage(AppWindow::Maps);
        r.capture(desktop_);
        QCOMPARE(r.app->window()->currentPage(), AppWindow::Home);   // where the message is
    }

    void theUploadButtonsWaitWhileAPictureIsRead() {
        Rig r;
        r.screens = {ring2_};
        QAbstractButton* upload = withText<QAbstractButton>(r.app->window()->navigationBar(), "UPLOAD");
        QVERIFY(upload && upload->isEnabled());
        r.system->press("ALT+Z");
        QVERIFY(!upload->isEnabled());
        QVERIFY(!withText<QAbstractButton>(r.app->home(), "UPLOAD SCREENSHOT")->isEnabled());
        r.settle();
        QVERIFY(upload->isEnabled());
    }

    // ---- Uploading a screenshot

    void uploadAsksForAPictureAndReadsIt() {
        Rig r;
        const QString path = r.dir.filePath("my screenshot.png");
        QVERIFY(ring2_.save(path));
        int asked = 0;
        r.app->chooseScreenshot = [&] { asked++; return path; };
        r.app->window()->showPage(AppWindow::Maps);
        QTest::mouseClick(withText<QAbstractButton>(r.app->window()->navigationBar(), "UPLOAD"), Qt::LeftButton);
        QCOMPARE(asked, 1);
        QCOMPARE(r.app->window()->currentPage(), AppWindow::Home);
        r.settle();
        QCOMPARE(r.grabs, 0);                                        // the screen is not looked at
        QVERIFY(r.app->flow()->isPending());
        QCOMPARE(r.app->flow()->card()->title(), QString("Read from my screenshot.png"));
        QVERIFY(r.app->state()->ring(2).has_value());
    }

    void theSampleScreenshotsGiveWhatTheManualChecklistSays() {
        // docs/MANUAL_TEST_CHECKLIST.md, step 2, with the pictures of docs/samples
        Rig r;
        r.app->chooseScreenshot = [] { return QStringLiteral(RP_SOURCE_DIR "/docs/samples/e-district-ring-2.jpg"); };
        QTest::mouseClick(withText<QAbstractButton>(r.app->home(), "UPLOAD SCREENSHOT"), Qt::LeftButton);
        r.settle();
        QCOMPARE(r.app->home()->status(), QString("E-District, Ring 2 read from e-district-ring-2.jpg. Check it, then confirm."));
        ConfirmCard* card = r.app->flow()->card();
        QCOMPARE(card->title(), QString("Read from e-district-ring-2.jpg"));
        QVERIFY2(card->mapNote().startsWith("Match ") && card->mapNote().endsWith("% (high)"), qPrintable(card->mapNote()));
        QVERIFY2(card->ringNote().startsWith("Confidence: "), qPrintable(card->ringNote()));
        QCOMPARE(r.app->state()->mapName(), QString("E-DISTRICT"));
        QVERIFY(r.app->state()->ring(2).has_value());                // Ring 1 only anchors the reading: the odds start at Ring 2
        QVERIFY(r.app->state()->results().hasPrediction);            // a prediction is on the page at once
        QTest::mouseClick(card->confirmButton(), Qt::LeftButton);
        QCOMPARE(r.app->home()->status(), QString("Confirmed: Ring 2 on E-District."));

        r.app->chooseScreenshot = [] { return QStringLiteral(RP_SOURCE_DIR "/docs/samples/storm-point-rings-2-and-3.jpg"); };
        QTest::mouseClick(withText<QAbstractButton>(r.app->home(), "UPLOAD SCREENSHOT"), Qt::LeftButton);
        r.settle();
        QCOMPARE(r.app->home()->status(), QString("Storm Point, Rings 2 and 3 read from storm-point-rings-2-and-3.jpg. Check them, then confirm."));
        QCOMPARE(r.app->state()->mapName(), QString("STORM POINT"));
        QCOMPARE(r.app->state()->stage(), 3);
        QTest::mouseClick(r.app->flow()->card()->discardButton(), Qt::LeftButton);
        QCOMPARE(r.app->state()->mapName(), QString("E-DISTRICT"));  // back to what was confirmed before

        r.app->chooseScreenshot = [] { return QStringLiteral(RP_SOURCE_DIR "/docs/samples/no-map.jpg"); };
        QTest::mouseClick(withText<QAbstractButton>(r.app->home(), "UPLOAD SCREENSHOT"), Qt::LeftButton);
        r.settle();
        QCOMPARE(r.app->home()->status(), QString::fromUtf8("No map detected in no-map.jpg — use a screenshot of the in-game map and try again."));
        QVERIFY(!r.app->flow()->isPending());
    }

    void tappingZoomingAndOverlappingGoAsTheManualChecklistSays() {
        // docs/MANUAL_TEST_CHECKLIST.md, steps 3 to 6, done with the mouse on the running app
        Rig r;
        HomePage* home = r.app->home();
        MapRenderer* map = home->map();
        GameState* state = r.app->state();
        const auto click = [&](const char* text) {
            QAbstractButton* button = withText<QAbstractButton>(home, text);
            QVERIFY2(button && button->isVisibleTo(home), text);
            QTest::mouseClick(button, Qt::LeftButton);
        };
        const auto tap = [&](double x, double y) {
            QTest::qWait(500);                                       // two taps in quick succession are one double click
            QTest::mouseClick(map, Qt::LeftButton, Qt::NoModifier, map->toWidget(x, y).toPoint());
        };
        const auto isNear = [](const std::optional<Point>& ring, double x, double y) { return ring && std::hypot(ring->x - x, ring->y - y) < 12; };

        // step 3: tap the map
        QVERIFY(shows<QLabel>(home, "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST."));
        click("NEW GAME");
        click("TAP THE MAP");
        tap(1100, 1000);
        QVERIFY(isNear(state->ring(2), 1100, 1000));
        QVERIFY(map->isZoomedIn());                                  // a placed ring is shown close up
        QVERIFY(shows<QLabel>(home, "DRAG UNTIL THE CIRCLE MATCHES YOUR RING 2."));
        click("ZOOM OUT");
        QVERIFY(shows<QLabel>(home, "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST."));
        QCOMPARE(map->scaleLabel(), QString("250 M"));
        const QString before = state->results().spots.value(0).line;
        tap(700, 1500);
        QVERIFY(isNear(state->ring(2), 700, 1500));
        QVERIFY(state->results().hasPrediction);
        QVERIFY(state->results().spots.value(0).line != before);     // the prediction moved with the ring

        // step 4: another ring, another map
        click("RING 3");
        QCOMPARE(state->stage(), 3);
        QVERIFY(shows<QLabel>(home, "TAP INSIDE RING 2 TO PLACE RING 3."));
        click("OLYMPUS");
        QCOMPARE(state->mapName(), QString("OLYMPUS"));
        QVERIFY(!state->ring(2).has_value());                        // every map has its own rings
        click("E-DISTRICT");
        QVERIFY(isNear(state->ring(2), 700, 1500));                  // and keeps them

        // step 5: zoom in
        click("RING 2");
        if (map->isZoomedIn()) click("ZOOM OUT");
        click("ZOOM IN");
        QVERIFY(map->isZoomedIn());
        QVERIFY(withText<QAbstractButton>(home, "ZOOM OUT") != nullptr);
        QVERIFY(map->scaleLabel() != QString("250 M"));              // a smaller unit for a closer view
        click("ZOOM OUT");
        QVERIFY(!map->isZoomedIn());

        // step 6: Ring 3 placed inside Ring 2, then dragged until it sticks out
        click("RING 3");
        tap(700, 1500);
        QVERIFY(isNear(state->ring(3), 700, 1500));
        QVERIFY(state->results().warning.isEmpty());
        QVERIFY(map->isZoomedIn());
        const QPoint from = map->rect().center();
        const int far = int(260 / (map->view().span / qMin(map->width(), map->height())));   // 260 m, in pixels of the panel
        QTest::mousePress(map, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(map, from + QPoint(20, 0));
        QTest::mouseMove(map, from + QPoint(far, 0));
        QTest::mouseRelease(map, Qt::LeftButton, Qt::NoModifier, from + QPoint(far, 0));
        const QString warning = state->results().warning;
        QVERIFY2(warning.startsWith("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT "), qPrintable(warning));
        QVERIFY(warning.endsWith(" M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF."));
        QVERIFY(!state->results().hasPrediction);
        QVERIFY(r.app->overlay()->lines().join(' ').contains(warning));
        QTest::mousePress(map, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(map, from - QPoint(20, 0));
        QTest::mouseMove(map, from - QPoint(far, 0));
        QTest::mouseRelease(map, Qt::LeftButton, Qt::NoModifier, from - QPoint(far, 0));
        QVERIFY(state->results().warning.isEmpty());                 // back inside: the warning is gone
        QVERIFY(state->results().hasPrediction);
    }

    void theUploadButtonOnTheHomePageDoesTheSame() {
        Rig r;
        const QString path = r.dir.filePath("shot.png");
        QVERIFY(ring2_.save(path));
        r.app->chooseScreenshot = [&] { return path; };
        QTest::mouseClick(withText<QAbstractButton>(r.app->home(), "UPLOAD SCREENSHOT"), Qt::LeftButton);
        r.settle();
        QVERIFY(r.app->flow()->isPending());
    }

    void closingTheFileChooserWithoutAFileChangesNothing() {
        Rig r;
        r.app->chooseScreenshot = [] { return QString(); };
        r.app->upload();
        QVERIFY(!r.app->flow()->isBusy());
        QVERIFY(r.app->home()->status().isEmpty());
    }

    void aPictureDroppedOnTheWindowIsRead() {
        Rig r;
        QVERIFY(r.app->window()->acceptDrops());
        QMimeData dropped;
        dropped.setImageData(ring2_);
        QDragEnterEvent enter(QPoint(200, 200), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(r.app->window(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(200, 200), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(r.app->window(), &drop);
        r.settle();
        QVERIFY(r.app->flow()->isPending());
        QCOMPARE(r.app->flow()->card()->title(), QString("Read from the dropped picture"));
    }

    void aPictureFileDroppedOnTheWindowIsRead() {
        Rig r;
        const QString path = r.dir.filePath("dropped.png");
        QVERIFY(ring2_.save(path));
        QMimeData dropped;
        dropped.setUrls({QUrl::fromLocalFile(path)});
        QDragEnterEvent enter(QPoint(200, 200), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(r.app->window(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(200, 200), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(r.app->window(), &drop);
        r.settle();
        QVERIFY(r.app->flow()->isPending());
        QCOMPARE(r.app->flow()->card()->title(), QString("Read from dropped.png"));
    }

    void textDraggedOverTheWindowIsNotTaken() {
        Rig r;
        QMimeData dropped;
        dropped.setText("hello");
        QDragEnterEvent enter(QPoint(200, 200), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        enter.ignore();
        QApplication::sendEvent(r.app->window(), &enter);
        QVERIFY(!enter.isAccepted());
    }

    void aPictureOnTheClipboardIsReadWhenPasted() {
        Rig r;
        QGuiApplication::clipboard()->setImage(ring2_);
        if (QGuiApplication::clipboard()->image().isNull()) QSKIP("this platform has no clipboard to test with");
        r.app->paste();
        r.settle();
        QVERIFY(r.app->flow()->isPending());
        QCOMPARE(r.app->flow()->card()->title(), QString("Read from the pasted picture"));
    }

    void pastingWithoutAPictureSaysSo() {
        Rig r;
        QGuiApplication::clipboard()->setText("not a picture");
        r.app->paste();
        QVERIFY(!r.app->flow()->isBusy());
        QCOMPARE(r.app->home()->status(), QString("There is no picture on the clipboard. Copy a screenshot of your map first."));
    }

    // ---- Pages

    void aLocationOnTheMapsPageOpensItsPageAndBackReturns() {
        Rig r;
        r.app->window()->showPage(AppWindow::Maps);
        QCOMPARE(r.app->maps()->cards().size(), 5);
        for (const char* map : {"E-DISTRICT", "OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"}) QVERIFY2(r.app->maps()->card(map), map);
        MapCard* card = r.app->maps()->card("E-DISTRICT");
        card->setExpanded(true);
        QApplication::processEvents();
        PoiRow* row = withText<PoiRow>(card, "Energy Bank");
        QVERIFY(row);
        QTest::mouseClick(row, Qt::LeftButton);
        QCOMPARE(r.app->window()->currentPage(), AppWindow::Detail);
        QCOMPARE(r.app->detail()->mapName(), QString("E-DISTRICT"));
        QCOMPARE(r.app->detail()->poiName(), QString("Energy Bank"));
        for (const char* heading : {"COMMON ENDING ZONES", "APPEARANCE FREQUENCY", "PULL CENTER RELATION", "RING TRANSITIONS"})
            QVERIFY2(withText<QLabel>(r.app->detail(), heading), heading);
        emit r.app->detail()->backRequested();
        QCOMPARE(r.app->window()->currentPage(), AppWindow::Maps);
    }

    void everyFixedLabelOfTheSpecificationIsInTheApp() {
        Rig r;
        QWidget* bar = r.app->window()->navigationBar();
        QVERIFY(shows<QLabel>(bar, "RING PREDICTOR"));
        for (const char* text : {"Home", "Maps", "Settings", "UPLOAD"}) QVERIFY2(shows<QAbstractButton>(bar, text), text);

        QWidget* home = r.app->home();
        for (const char* text : {"CALL THE LAST RING BEFORE IT CLOSES", "UPLOAD A SCREENSHOT OF YOUR MAP, OR TAP THE MIDDLE OF YOUR NEWEST RING.",
                                 "HALF OF GAMES END HERE", "8 IN 10 END IN HERE", "WHERE IT SHOULD END", "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST.",
                                 "HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT"})
            QVERIFY2(shows<QLabel>(home, text), text);
        for (const char* text : {"UPLOAD SCREENSHOT", "TAP THE MAP", "ZOOM IN", "NEW GAME", "RING 2", "RING 3", "RING 4",
                                 "E-DISTRICT", "OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"})
            QVERIFY2(shows<QAbstractButton>(home, text), text);
        QCOMPARE(r.app->home()->map()->scaleLabel(), QString("250 M"));

        r.app->window()->showPage(AppWindow::Settings);
        QApplication::processEvents();
        QWidget* settings = r.app->settingsPage();
        for (const char* text : {"Capture Hotkey:", "Overlay Hotkey:", "Overlay Opacity"}) QVERIFY2(shows<QLabel>(settings, text), text);
        for (const char* text : {"Reset to Defaults", "Enable Overlay", "Import Data...", "Export Data...", "Reset Data to Defaults"})
            QVERIFY2(shows<QAbstractButton>(settings, text), text);
    }

    // ---- The data files

    void editingADataFileChangesWhatTheAppShows() {
        Rig r;
        const QString maps = QDir(r.dataDir()).filePath("maps.json"), stats = QDir(r.dataDir()).filePath("zoneStats.json");
        QString mapsText = fileText(maps), statsText = fileText(stats);
        QVERIFY(mapsText.contains("\"Resort\""));
        mapsText.replace("\"Resort\"", "\"Grand Resort\"");
        statsText.replace("\"Resort\"", "\"Grand Resort\"");
        writeText(maps, mapsText);
        writeText(stats, statsText);
        // nobody tells the app: it watches the folder
        QTRY_VERIFY_WITH_TIMEOUT(r.app->maps()->card("E-DISTRICT") && withText<PoiRow>(r.app->maps()->card("E-DISTRICT"), "Grand Resort"), 15000);
        MapCard* card = r.app->maps()->card("E-DISTRICT");
        QCOMPARE(r.app->state()->data(), r.app->store()->data());    // the session works with the new data too
        QVERIFY(!withText<PoiRow>(card, "Resort"));
        QVERIFY(r.app->home()->status().isEmpty());
    }

    void aChangedShareInZoneStatsShowsOnTheMapsPage() {
        // docs/MANUAL_TEST_CHECKLIST.md, "Data files": one number edited in one file
        Rig r;
        const auto resort = [&]() -> PoiRow* {
            MapCard* card = r.app->maps()->card("E-DISTRICT");
            return card ? withText<PoiRow>(card, "Resort") : nullptr;
        };
        QVERIFY(resort());
        QCOMPARE(resort()->figure(), QString("1.8%"));
        const QString stats = QDir(r.dataDir()).filePath("zoneStats.json");
        QString text = fileText(stats);
        const QRegularExpression row("(\"ring\":\\s*2,\\s*\"poi\":\\s*\"Resort\",\\s*\"probability\":\\s*)0\\.01815");
        QVERIFY(text.contains(row));
        text.replace(row, "\\10.5");
        writeText(stats, text);
        QTRY_VERIFY_WITH_TIMEOUT(resort() && resort()->figure() == QString("50.0%"), 15000);
    }

    void aDataFileThatCannotBeReadIsReportedAndTheLastGoodDataStays() {
        Rig r;
        const QString maps = QDir(r.dataDir()).filePath("maps.json");
        const QString good = fileText(maps);
        const auto before = r.app->store()->data();
        writeText(maps, "{ this is not what maps.json looks like");
        QVERIFY(!r.app->store()->load());
        QVERIFY2(r.app->home()->status().contains("maps.json"), qPrintable(r.app->home()->status()));
        QVERIFY(r.app->home()->status().endsWith("The last good data stays in use."));
        QCOMPARE(r.app->state()->data(), before);
        QCOMPARE(r.app->state()->mapName(), QString("E-DISTRICT"));
        writeText(maps, good);
        QVERIFY(r.app->store()->load());
        QVERIFY(r.app->home()->status().isEmpty());                  // the complaint goes when the file is good again
    }

    void aDataFileThatIsBrokenAtLaunchIsReportedToo() {
        Rig r([](Rig& rig) {
            QDir().mkpath(rig.dataDir());
            writeText(QDir(rig.dataDir()).filePath("zoneStats.json"), "[ 1, 2, 3 ]");
        });
        QVERIFY2(r.app->home()->status().contains("zoneStats.json"), qPrintable(r.app->home()->status()));
        QCOMPARE(r.app->state()->mapName(), QString("E-DISTRICT"));  // the built-in data is in use
        QCOMPARE(r.app->maps()->cards().size(), 5);
    }

    void aReadingThatWaitsIsLetGoWhenTheDataChanges() {
        Rig r;
        r.capture(ring2_);
        QVERIFY(r.app->flow()->isPending());
        QVERIFY(r.app->store()->resetToDefaults());                  // the same data again: nothing to let go of
        QVERIFY(r.app->flow()->isPending());
        const QString maps = QDir(r.dataDir()).filePath("maps.json"), stats = QDir(r.dataDir()).filePath("zoneStats.json");
        QString mapsText = fileText(maps), statsText = fileText(stats);
        mapsText.replace("\"Resort\"", "\"Grand Resort\"");
        statsText.replace("\"Resort\"", "\"Grand Resort\"");
        writeText(maps, mapsText);
        writeText(stats, statsText);
        QVERIFY(r.app->store()->load());
        QVERIFY(!r.app->flow()->isPending());
        QVERIFY(r.app->state()->ring(2).has_value());                // what it filled in stays
    }

    // ---- Settings

    void aNewHotkeyWorksAtOnceAndIsStillThereAtTheNextLaunch() {
        Rig r;
        emit r.app->settingsPage()->field(HotkeyAction::Capture)->recorded(Hotkey::parse("CTRL+SHIFT+M"));
        QCOMPARE(r.app->hotkeys()->binding(HotkeyAction::Capture).toString(), QString("CTRL+SHIFT+M"));
        QVERIFY(!r.system->registered.values().contains("ALT+Z"));
        r.screens = {ring2_};
        QVERIFY(r.system->press("CTRL+SHIFT+M"));
        r.settle();
        QCOMPARE(r.grabs, 1);
        QVERIFY(hotkeyHint(r.app.get()).contains("CTRL+SHIFT+M"));
        QVERIFY(!hotkeyHint(r.app.get()).contains("ALT+Z"));

        r.start();                                                   // the app is closed and opened again
        QCOMPARE(r.app->hotkeys()->binding(HotkeyAction::Capture).toString(), QString("CTRL+SHIFT+M"));
        QCOMPARE(r.system->registered.values(), (QList<QString>{"CTRL+SHIFT+M", "ALT+Y"}));
    }

    void aCombinationThatBelongsToTheOtherActionIsRejected() {
        Rig r;
        emit r.app->settingsPage()->field(HotkeyAction::Capture)->recorded(Hotkey::parse("ALT+Y"));
        QCOMPARE(r.app->hotkeys()->binding(HotkeyAction::Capture).toString(), QString("ALT+Z"));
        QVERIFY(r.app->settingsPage()->hotkeyNotice()->isProblem());
        QVERIFY(!r.app->settingsPage()->hotkeyNotice()->text().isEmpty());
        r.screens = {ring2_};
        QVERIFY(r.system->press("ALT+Z"));                           // the old one still works
        r.settle();
        QCOMPARE(r.grabs, 1);
    }

    void resetToDefaultsBringsBackAltZAndAltY() {
        Rig r;
        emit r.app->settingsPage()->field(HotkeyAction::Capture)->recorded(Hotkey::parse("CTRL+SHIFT+M"));
        emit r.app->settingsPage()->field(HotkeyAction::Overlay)->recorded(Hotkey::parse("F9"));
        QCOMPARE(r.system->registered.values(), (QList<QString>{"CTRL+SHIFT+M", "F9"}));
        r.app->window()->showPage(AppWindow::Settings);
        QApplication::processEvents();
        QTest::mouseClick(withText<QAbstractButton>(r.app->settingsPage(), "Reset to Defaults"), Qt::LeftButton);
        QCOMPARE(r.system->registered.values(), (QList<QString>{"ALT+Z", "ALT+Y"}));
        QCOMPARE(r.app->settings()->settings().captureHotkey, QString("ALT+Z"));
        QCOMPARE(r.app->settings()->settings().overlayHotkey, QString("ALT+Y"));
    }

    void aHotkeyAnotherProgramHoldsIsReportedInSettingsAndNotPromisedOnTheHomePage() {
        Rig r([](Rig& rig) { rig.taken = {"ALT+Z"}; });
        QVERIFY(!r.system->registered.values().contains("ALT+Z"));
        QVERIFY(!r.app->hotkeys()->registrationError(HotkeyAction::Capture).isEmpty());
        QVERIFY(r.app->settingsPage()->hotkeyNotice()->isProblem());
        QVERIFY(r.app->settingsPage()->hotkeyNotice()->text().contains("ALT+Z"));
        QCOMPARE(hotkeyHint(r.app.get()), QString("In a match: ALT+Y: Show or hide the overlay."));
        QCOMPARE(problems(r.app.get()), QStringList{"ALT+Z could not be registered. Pick another hotkey in Settings."});
        QVERIFY(r.system->press("ALT+Y"));                           // the other hotkey works all the same
        // and what a screenshot has to say does not push the problem away
        r.app->paste();
        QVERIFY(problems(r.app.get()).contains("ALT+Z could not be registered. Pick another hotkey in Settings."));
        emit r.app->settingsPage()->field(HotkeyAction::Capture)->recorded(Hotkey::parse("F8"));
        QVERIFY(!problems(r.app.get()).join(' ').contains("registered"));
        QVERIFY(hotkeyHint(r.app.get()).contains("F8"));
    }

    void bothHotkeysHeldByOthersAreNamedInOneSentence() {
        Rig r([](Rig& rig) { rig.taken = {"ALT+Z", "ALT+Y"}; });
        QVERIFY(hotkeyHint(r.app.get()).isEmpty());
        QCOMPARE(problems(r.app.get()), QStringList{"ALT+Z and ALT+Y could not be registered. Pick other hotkeys in Settings."});
    }

    void theHintOnTheHomePageNamesTheHotkeys() {
        Rig r;
        QCOMPARE(hotkeyHint(r.app.get()), QString("In a match: ALT+Z: Read the map off your screen. ALT+Y: Show or hide the overlay."));
        r.app->settings()->setOverlayEnabled(false);                 // ALT+Y does nothing now, so it is not offered
        QCOMPARE(hotkeyHint(r.app.get()), QString("In a match: ALT+Z: Read the map off your screen."));
        QVERIFY(problems(r.app.get()).isEmpty());
    }

    void theOverlayIsMovedFromSettingsAndSaysWhenItIsDone() {
        Rig r;
        r.app->window()->showPage(AppWindow::Settings);
        QApplication::processEvents();
        QAbstractButton* move = withText<QAbstractButton>(r.app->settingsPage(), "Move or Resize Overlay");
        QVERIFY(move);
        QTest::mouseClick(move, Qt::LeftButton);
        QVERIFY(r.app->overlay()->isAdjusting());
        QVERIFY(!(r.app->overlay()->windowFlags() & Qt::WindowTransparentForInput));     // it takes the mouse now
        QCOMPARE(move->text(), QString("Done Moving Overlay"));
        r.app->overlay()->setAdjusting(false);                       // DONE on the overlay itself
        QCOMPARE(move->text(), QString("Move or Resize Overlay"));
        QVERIFY(r.app->overlay()->windowFlags() & Qt::WindowTransparentForInput);
    }

    void whereTheOverlayWasPutIsRememberedAtTheNextLaunch() {
        Rig r;
        r.app->overlay()->setAdjusting(true);
        const QRect put(120, 160, 520, 230);
        r.app->settings()->setOverlayGeometry(put);
        r.app->settings()->setOverlayOpacity(45);
        r.start();
        QCOMPARE(r.app->overlay()->geometry(), put);
        r.app->overlay()->say(QString());
        QVERIFY(qAbs(r.app->overlay()->windowOpacity() - .45) < .01);
    }

    // ---- Closing

    void closingTheMainWindowTakesTheOverlayDown() {
        Rig r;
        QVERIFY(r.app->overlay()->isVisible());
        r.app->window()->close();
        QVERIFY(!r.app->window()->isVisible());
        QVERIFY(!r.app->overlay()->isVisible());
        QVERIFY(r.system->registered.isEmpty());                     // the combinations are free for other programs again
        emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);              // nothing is in its way any more
        QVERIFY(!r.app->overlay()->isVisible());
    }

    // A window that goes can make this app stop being the active program, and that would send MakeWay to the overlay
    void whatWatchesTheOverlayGoesBeforeIt() {
        Rig r;
        const QPointer<MakeWay> way = r.app->makeWay();
        QVERIFY(way);
        bool overlayWent = false, wayWasThere = false;
        connect(r.app->overlay(), &QObject::destroyed, this, [&] { overlayWent = true; wayWasThere = !way.isNull(); });
        r.app.reset();
        QVERIFY(overlayWent);
        QVERIFY(!wayWasThere);
    }

    void closingWhileAHotkeyFieldWaitsIsSafe() {
        Rig r;
        r.app->window()->showPage(AppWindow::Settings);
        QApplication::processEvents();
        HotkeyField* field = r.app->settingsPage()->field(HotkeyAction::Capture);
        r.app->window()->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(r.app->window()));
        QTest::mouseClick(field, Qt::LeftButton);
        QVERIFY(field->isRecording());
        QVERIFY(field->hasFocus());
        r.app.reset();                                               // with the window still open
    }

    void closingWhileAPictureIsBeingReadIsSafe() {
        Rig r;
        r.screens = {ring2_};
        r.system->press("ALT+Z");
        QTRY_VERIFY_WITH_TIMEOUT(r.app->shots()->isBusy(), 5000);
        r.app.reset();                                               // waits for the reading, then goes
    }
};

QTEST_MAIN(TestApp)
#include "tst_app.moc"
