// The app on a real desktop, beside a stand-in for the game: another program that fills the screen with a real screenshot
// and has the keyboard, as the game does in Borderless Window mode. Checked here is what only Windows can show: that the
// capture hotkey reads the map off the screen, that the overlay is seen on top of the game, that clicks and keys go past
// it, and that the app's own picture of the screen is without it. CTest runs this on Windows only, like tst_desktop.
//
// No key is pressed here and no mouse is moved: a hotkey is the message that Windows posts when the registered keys go
// down, and Windows is asked where a click would land.
//
// With RP_PICTURES set to a folder, pictures of the screen are left there, to look at.
#include <QtTest>

#include <iostream>
#include <string>
#include <thread>

#include <QApplication>
#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>

#include <opencv2/imgcodecs.hpp>

#include "App.h"
#include "AppWindow.h"
#include "CaptureCards.h"
#include "CaptureFlow.h"
#include "DesktopKit.h"
#include "GameState.h"
#include "HomePage.h"
#include "HotkeyManager.h"
#include "MakeWay.h"
#include "MapRenderer.h"
#include "OverlayWindow.h"
#include "RealScreens.h"
#include "ScreenGrab.h"
#include "ShotKit.h"
#include "Theme.h"

#include <qt_windows.h>

using namespace rp;
using desktopkit::agreement;
using realscreens::kScreens;

namespace {

// ---- The stand-in for the game. It runs in a process of its own and does what it is told on its standard input:
// "show <file>" paints a picture over the whole screen, "front" brings it to the front with the keyboard, and
// "hand over to <window>" brings another program's window to the front, which only the program in front may do.

int playGame(int argc, char** argv) {
    QGuiApplication game(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    desktopkit::Picture window;
    window.setFlags(Qt::FramelessWindowHint);
    window.setGeometry(QGuiApplication::primaryScreen()->geometry());
    window.painted = [] { std::cout << "painted" << std::endl; };
    const auto obey = [&window](const QString& order) {
        if (order.startsWith(QLatin1String("show "))) {
            window.image = QImage(order.mid(5));
            window.show();
            window.update();
        } else if (order == QLatin1String("front")) {
            window.raise();
            SetForegroundWindow(reinterpret_cast<HWND>(window.winId()));
        } else if (order.startsWith(QLatin1String("hand over to "))) {
            SetForegroundWindow(reinterpret_cast<HWND>(order.mid(13).toLongLong()));
        }
    };
    std::thread orders([&] {
        std::string line;
        while (std::getline(std::cin, line)) QMetaObject::invokeMethod(&game, [&obey, order = QString::fromStdString(line).trimmed()] { obey(order); });
        QMetaObject::invokeMethod(&game, [] { QCoreApplication::quit(); });       // the test is over, or gone
    });
    const int code = QGuiApplication::exec();
    orders.join();
    return code;
}

// ---- Asking Windows

HWND handleOf(const QWidget* window) { return reinterpret_cast<HWND>(window->winId()); }
qint64 programOf(HWND window) {
    DWORD id = 0;
    GetWindowThreadProcessId(window, &id);
    return id;
}
// In pixels on the desktop
QRect placeOf(HWND window) {
    RECT r{};
    GetWindowRect(window, &r);
    return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}
// The window that a click there goes to
HWND underTheMouse(QPoint at) { return WindowFromPoint(POINT{at.x(), at.y()}); }
bool isAbove(HWND upper, HWND lower) {
    for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT)) {
        if (w == upper) return true;
        if (w == lower) return false;
    }
    return false;
}
bool isWine() { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; }

QImage pictureOfTheScreen() {
    ScreenGrabber grabber;
    const ScreenGrab grab = grabber.grab({});
    const qsizetype here = QGuiApplication::screens().indexOf(QGuiApplication::primaryScreen());
    return here < grab.pictures.size() ? grab.pictures[here].convertToFormat(QImage::Format_RGB32) : QImage();
}
// Time for a change to get to the screen. Wine brings a see-through window's change there only with the next look at it.
void settle(int milliseconds) {
    QTest::qWait(milliseconds);
    if (!isWine()) return;
    pictureOfTheScreen();
    QTest::qWait(300);
}
// The way a person sees it, once everything has been drawn
QImage screenAsSeen() {
    settle(300);
    return pictureOfTheScreen();
}
void keep(const QString& name, const QImage& picture) {
    const QString folder = qEnvironmentVariable("RP_PICTURES");
    if (folder.isEmpty()) return;
    QDir().mkpath(folder);
    const QString scale = QGuiApplication::primaryScreen()->devicePixelRatio() == 1 ? QString() : QStringLiteral("-scaled");
    if (!picture.save(QDir(folder).filePath(name + scale + QStringLiteral(".png")))) qWarning() << "Could not keep the picture" << name;
}

// A real screenshot as the game would show it here: as wide as the screen, with nothing below it
QImage gameScreen(const char* file) {
    const QImage shot = shotkit::toImage(cv::imread(std::string(RP_FIXTURES_DIR "/screens/") + file + ".webp", cv::IMREAD_COLOR));
    QImage out(desktopkit::pixelsOf(QGuiApplication::primaryScreen()), QImage::Format_RGB32);
    out.fill(Qt::black);
    QPainter(&out).drawImage(0, 0, shot.scaled(out.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    return out;
}
// The game without its map: ground, sky and some shapes, bright enough to see the overlay on
QImage gameWithoutMap() {
    QImage out(desktopkit::pixelsOf(QGuiApplication::primaryScreen()), QImage::Format_RGB32);
    QPainter p(&out);
    p.fillRect(out.rect(), QColor(150, 180, 210));
    p.fillRect(0, out.height() / 2, out.width(), out.height(), QColor(120, 130, 90));
    for (int i = 0; i < 9; i++) p.fillRect(i * out.width() / 9 + 20, out.height() / 2 - 60 - i * 37 % 90, out.width() / 18, 200, QColor(90 + i * 15, 100, 110));
    return out;
}

} // namespace

class TestDesktopApp : public QObject {
    Q_OBJECT

    // The stand-in, running
    struct Game {
        QTemporaryDir dir;
        QProcess process;
        QImage picture;                                      // what it shows
        QByteArray said;
        HWND window = nullptr;
        int files = 0;

        explicit Game(const QImage& first) {
            process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
            process.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--game")});
            [&] { QVERIFY2(process.waitForStarted(), qPrintable(process.errorString())); }();
            show(first);
            AllowSetForegroundWindow(DWORD(process.processId()));
            order(QStringLiteral("front"));
            [&] { QTRY_VERIFY2_WITH_TIMEOUT(hasKeyboard(), "the stand-in for the game does not get to the front", 10000); }();
            window = GetForegroundWindow();
            QTest::qWait(300);                               // on the monitor
        }
        ~Game() {
            process.closeWriteChannel();
            if (process.waitForFinished(5000)) return;
            process.kill();
            process.waitForFinished();
        }
        void order(const QString& what) { process.write(what.toUtf8() + '\n'); }
        QString file(const QImage& shown) {
            const QString out = dir.filePath(QStringLiteral("%1.png").arg(++files));
            [&] { QVERIFY(shown.save(out)); }();
            return out;
        }
        void show(const QImage& shown) {
            process.readAllStandardOutput();
            said.clear();
            order(QStringLiteral("show ") + file(shown));
            [&] { QTRY_VERIFY_WITH_TIMEOUT(hasPainted(), 10000); }();
            picture = shown;
        }
        bool hasPainted() {
            said += process.readAllStandardOutput();
            return said.contains("painted");
        }
        bool hasKeyboard() const { return programOf(GetForegroundWindow()) == process.processId(); }
        bool getsAClickAt(QPoint at) const { return programOf(underTheMouse(at)) == process.processId(); }
    };

    // The app as it starts on a PC, with files of its own
    struct Rig {
        QTemporaryDir dir;
        std::unique_ptr<App> app;

        Rig() {
            App::Options options;
            options.dataDir = dir.filePath(QStringLiteral("data"));
            options.settingsFile = dir.filePath(QStringLiteral("config.json"));
            app = std::make_unique<App>(options);
            app->home()->map()->setAnimated(false);
            app->show();
            [&] { QVERIFY(QTest::qWaitForWindowExposed(app->window())); }();
        }
        OverlayWindow* overlay() const { return app->overlay(); }
        // What Windows posts to the app when the keys go down
        void press(HotkeyAction action) {
            const QString refused = app->hotkeys()->registrationError(action);
            [&] { QVERIFY2(refused.isEmpty(), qPrintable(refused)); }();
            const Hotkey key = app->hotkeys()->binding(action);
            [&] { QVERIFY(PostThreadMessageW(GetCurrentThreadId(), WM_HOTKEY, WPARAM(int(action)), MAKELPARAM(key.nativeModifiers(), key.nativeKey()))); }();
        }
        // Presses the capture hotkey and waits for the answer: whether a map was found
        bool capture() {
            QSignalSpy answered(app->flow(), &CaptureFlow::answered);
            QElapsedTimer took;
            took.start();
            press(HotkeyAction::Capture);
            [&] { QTRY_COMPARE_WITH_TIMEOUT(answered.count(), 1, 60000); }();
            qInfo().noquote() << "After" << took.elapsed() << "ms:" << app->home()->status();
            return !answered.isEmpty() && answered[0][0].toBool();
        }
    };

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        const QScreen* screen = QGuiApplication::primaryScreen();
        qInfo().noquote() << "Screen:" << desktopkit::pixelsOf(screen) << "pixels, scaled by" << screen->devicePixelRatio() << "|" << QSysInfo::prettyProductName() << QSysInfo::kernelVersion() << (isWine() ? "(Wine)" : "");
    }

    void theCaptureHotkeyReadsTheMapOffTheGame_data() {
        QTest::addColumn<int>("at");
        for (size_t i = 0; i < kScreens.size(); i++) QTest::newRow(kScreens[i].file) << int(i);
    }
    void theCaptureHotkeyReadsTheMapOffTheGame() {
        QFETCH(int, at);
        const realscreens::Screen& screen = kScreens[size_t(at)];
        Rig r;
        Game game(gameScreen(screen.file));
        if (QTest::currentTestFailed()) return;
        QVERIFY(r.overlay()->isVisible());                       // it lies over the map, as in a match
        const bool found = r.capture();
        if (qEnvironmentVariableIsSet("RP_PICTURES")) keep(QStringLiteral("game-") + QLatin1String(screen.file), screenAsSeen());
        QVERIFY2(found, qPrintable(r.app->home()->status()));

        const GameState* state = r.app->state();
        QCOMPARE(state->mapName(), QString::fromUtf8(screen.map));
        for (const realscreens::Circle& ring : screen.rings) {
            if (ring.n < 2) continue;                            // the odds start at Ring 2
            const auto placed = state->ring(ring.n);
            QVERIFY2(placed, qPrintable(r.app->home()->status()));
            const double size = state->map()->sizeMeters, off = std::hypot(placed->x - ring.u * size, placed->y - ring.v * size);
            QVERIFY2(off < 20, qPrintable(QStringLiteral("Ring %1 is %2 m off").arg(ring.n).arg(off)));
        }
        QCOMPARE(state->hasPlacedRings(), screen.rings.back().n >= 2);
        QVERIFY(r.overlay()->isVisible());
        QVERIFY(game.hasKeyboard());                             // the match goes on
        QVERIFY(isAbove(game.window, handleOf(r.app->window())));
    }

    void withoutAMapItSaysSoAndShowsWhatItSaw() {
        Rig r;
        Game game(gameWithoutMap());
        if (QTest::currentTestFailed()) return;
        QVERIFY(!r.capture());
        QCOMPARE(r.app->home()->status(), QString::fromUtf8("No map detected — open the map and try again."));
        const QList<QImage> seen = r.app->flow()->missCard()->pictures();
        const qsizetype here = QGuiApplication::screens().indexOf(QGuiApplication::primaryScreen());
        QVERIFY(here < seen.size());
        const double share = agreement("What the app says it saw", seen[here].convertToFormat(QImage::Format_RGB32), game.picture);
        QVERIFY2(share > .97, qPrintable(QString::number(share)));
        QVERIFY(game.hasKeyboard());
    }

    // The map slides in when it opens, and the keys are often down before it is there
    void aMapThatOpensAMomentAfterTheKeysIsStillRead() {
        Rig r;
        Game game(gameWithoutMap());
        if (QTest::currentTestFailed()) return;
        const QString map = game.file(gameScreen("storm-point-2-closing"));
        QTimer::singleShot(420, &game.process, [&] { game.order(QStringLiteral("show ") + map); });
        QVERIFY2(r.capture(), qPrintable(r.app->home()->status()));
        // all of the map was to be seen: the overlay stays away until the last look
        QCOMPARE(r.app->home()->status(), QStringLiteral("Storm Point, Ring 2 read off your screen. Check it, then confirm."));
        QVERIFY(r.app->state()->ring(2));
        QVERIFY(r.overlay()->windowOpacity() > .6);
    }

    void theOverlayLiesOnTopOfTheGameAndTakesNothingFromIt() {
        Rig r;
        Game game(gameWithoutMap());
        if (QTest::currentTestFailed()) return;
        const auto handle = [&] { return handleOf(r.overlay()); };
        const auto middle = [&] { return placeOf(handle()).center(); };
        QVERIFY(r.overlay()->isVisible());
        QVERIFY(isAbove(handle(), game.window));
        QVERIFY(game.getsAClickAt(middle()));

        // ALT+Y, twice
        r.press(HotkeyAction::Overlay);
        QTRY_VERIFY(!r.overlay()->isVisible());
        QVERIFY(game.hasKeyboard());
        r.press(HotkeyAction::Overlay);
        QTRY_VERIFY(r.overlay()->isVisible());
        QTest::qWait(200);
        QVERIFY(isAbove(handle(), game.window));
        QVERIFY(game.getsAClickAt(middle()));
        QVERIFY(game.hasKeyboard());

        // While it is moved, the mouse is the overlay's, wherever it is grabbed. The keyboard stays with the game.
        r.overlay()->setAdjusting(true);
        QTest::qWait(200);
        const QRect place = placeOf(handle());
        for (int i = 1; i < 10; i++) for (int j = 1; j < 6; j++) {
            const QPoint at(place.x() + place.width() * i / 10, place.y() + place.height() * j / 6);
            QVERIFY2(underTheMouse(at) == handle(), qPrintable(QStringLiteral("a click at %1, %2 goes past it").arg(at.x()).arg(at.y())));
        }
        QVERIFY(game.hasKeyboard());
        keep(QStringLiteral("overlay-adjusting"), screenAsSeen());
        r.overlay()->setAdjusting(false);
        QTest::qWait(200);
        QVERIFY(game.getsAClickAt(middle()));
        QVERIFY(game.hasKeyboard());
    }

    void theOverlayIsSeenByThePlayerAndNotByTheApp() {
        Rig r;
        Game game(gameWithoutMap());
        if (QTest::currentTestFailed()) return;
        OverlayWindow* overlay = r.overlay();
        QVERIFY(overlay->isVisible());
        overlay->say(QString());                                 // what it says at launch would go away in the middle of this
        const QRect place = placeOf(handleOf(overlay));
        const QImage behind = game.picture.copy(place);
        qInfo() << "The overlay lies at" << place;
        // It hides from no screenshot, recording or stream ...
        DWORD affinity = 1;
        QVERIFY(GetWindowDisplayAffinity(handleOf(overlay), &affinity));
        QCOMPARE(affinity, DWORD(WDA_NONE));
        // ... and is gone from the screen by the time the app looks at it
        overlay->setConcealed(true);
        settle(r.app->flow()->settleMilliseconds);
        double share = agreement("The app's picture, with the overlay stepped aside", pictureOfTheScreen().copy(place), behind);
        QVERIFY2(share > .97, qPrintable(QString::number(share)));
        overlay->setConcealed(false);

        // And yet it is on the screen, as see-through as Settings says, with the game untouched beside its round corners
        QImage drawn = overlay->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        drawn.setDevicePixelRatio(1);                            // pixel for pixel from here on
        QCOMPARE(drawn.size(), place.size());
        QImage expected = behind.convertToFormat(QImage::Format_RGB32);
        QPainter p(&expected);
        p.setOpacity(.7);
        p.drawImage(0, 0, drawn);
        p.end();
        const QImage screen = screenAsSeen();
        keep(QStringLiteral("overlay"), screen);
        share = agreement("The overlay as it is seen", screen.copy(place), expected);
        QVERIFY2(share > .97, qPrintable(QString::number(share)));
        QVERIFY(agreement("The overlay is there", expected, behind) < .6);
    }

    // On Windows, and only there, Qt raises a window to the height its layout would like as soon as a text in it wraps
    void theWindowTakesEverySizeItIsGiven() {
        Rig r;
        AppWindow* window = r.app->window();
        const QSize most = (window->screen()->availableGeometry().size() - QSize(20, 60)).boundedTo({1500, 940}), least = window->minimumSize();
        QStringList refused;
        for (const AppWindow::Page page : {AppWindow::Home, AppWindow::Maps, AppWindow::Settings}) {
            window->showPage(page);
            for (const QSize& size : {most, QSize(most.width(), 640), QSize(most.width(), least.height()), most, QSize(1040, most.height()), QSize(1040, least.height()), QSize(least.width(), most.height()), most, least}) {
                window->resize(size);
                QTest::qWait(50);
                if (window->size() != size) refused << QString("page %1: %2x%3 became %4x%5").arg(page).arg(size.width()).arg(size.height()).arg(window->width()).arg(window->height());
            }
        }
        QVERIFY2(refused.isEmpty(), qPrintable(refused.join("; ")));
        window->showMaximized();
        QTRY_VERIFY(window->width() >= most.width() && window->height() >= most.height());
        window->showNormal();
        QTRY_COMPARE(window->size(), least);                     // back at the size it had
    }

    // On the app's own window the overlay would only be in the way
    void theOverlayMakesWayForTheMainWindowAndIsBackInTheGame() {
        Rig r;
        const HWND window = handleOf(r.app->window());
        const auto appIsInFront = [&] { return GetForegroundWindow() == window; };
        SetForegroundWindow(window);
        QTRY_VERIFY(appIsInFront());
        QVERIFY(placeOf(window).intersects(placeOf(handleOf(r.overlay()))));
        QVERIFY(r.overlay()->isVisible());                       // for a moment at launch
        r.app->makeWay()->stayFor(0);
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay()->isVisible(), 2000);

        Game game(gameWithoutMap());
        if (QTest::currentTestFailed()) return;
        for (int i = 0; i < 3; i++) {
            QTRY_VERIFY_WITH_TIMEOUT(r.overlay()->isVisible(), 2000);
            QTest::qWait(600);
            QVERIFY(r.overlay()->isVisible());
            QVERIFY(isAbove(handleOf(r.overlay()), game.window));
            QVERIFY(game.hasKeyboard());

            game.order(QStringLiteral("hand over to %1").arg(qint64(window)));       // back to the app, as with ALT+TAB
            QTRY_VERIFY_WITH_TIMEOUT(appIsInFront(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!r.overlay()->isVisible(), 2000);
            QTest::qWait(600);
            QVERIFY(!r.overlay()->isVisible());

            AllowSetForegroundWindow(DWORD(game.process.processId()));
            game.order(QStringLiteral("front"));                 // and to the game again
            QTRY_VERIFY_WITH_TIMEOUT(game.hasKeyboard(), 5000);
        }
        // The answer to a capture is on the overlay, whatever is in front
        game.show(gameScreen("storm-point-2-closing"));
        QVERIFY2(r.capture(), qPrintable(r.app->home()->status()));
        QVERIFY(r.overlay()->isVisible());
        QVERIFY(game.hasKeyboard());
    }

    void theMainWindowOpensWholeAndShowsWhatItPainted() {
        Rig r;
        AppWindow* window = r.app->window();
        SetForegroundWindow(handleOf(window));
        QTRY_COMPARE(programOf(GetForegroundWindow()), QCoreApplication::applicationPid());
        r.app->makeWay()->stayFor(0);                            // the overlay's moment at launch is over
        QTest::qWait(600);
        const QRect room = window->screen()->availableGeometry();
        qInfo() << "The window opens at" << window->frameGeometry() << "on" << room;
        if (room.width() >= window->minimumWidth() && room.height() >= window->minimumHeight() + 40)
            QVERIFY2(room.contains(window->frameGeometry()), "a part of the window is off the screen");

        const QImage screen = pictureOfTheScreen(), painted = window->grab().toImage().convertToFormat(QImage::Format_RGB32);
        keep(QStringLiteral("main-window"), screen);
        POINT corner{0, 0};
        ClientToScreen(handleOf(window), &corner);
        const QRect inside = QRect(QPoint(corner.x, corner.y), painted.size()) & screen.rect();
        const double share = agreement("The main window on the screen", screen.copy(inside), painted.copy(inside.translated(-corner.x, -corner.y)));
        QVERIFY2(share > .95, qPrintable(QString::number(share)));
    }
};

int main(int argc, char** argv) {
    if (argc > 1 && !qstrcmp(argv[1], "--game")) return playGame(argc, argv);
    QApplication app(argc, argv);
    TestDesktopApp test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}
#include "tst_desktopapp.moc"
