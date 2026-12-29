// What stands between the hotkey manager and the system. The Windows one (RegisterHotKey) can only run on Windows;
// here the stand-in for other systems is exercised, which fires while this app has the keyboard.
#include <QtTest>

#include <QApplication>
#include <QWidget>

#include "HotkeyBackends.h"
#include "HotkeyManager.h"

using namespace rp;

class TestHotkeyBackend : public QObject {
    Q_OBJECT

    struct Rig {
        QWidget window;
        std::unique_ptr<HotkeyBackend> backend;
        QList<int> fired;
        Rig() {
            window.resize(300, 200);
            window.show();
            window.activateWindow();
            [&] { QVERIFY(QTest::qWaitForWindowActive(&window)); }();
            backend = std::make_unique<LocalHotkeyBackend>(&window);
            backend->pressed = [this](int id) { fired << id; };
        }
    };

private slots:
    void aCombinationFiresWhileTheAppHasTheKeyboard() {
        Rig r;
        QVERIFY(r.backend->registerHotkey(1, Hotkey::parse("ALT+Z")));
        QVERIFY(r.backend->registerHotkey(2, Hotkey::parse("CTRL+SHIFT+F9")));
        QTest::keyClick(&r.window, Qt::Key_Z, Qt::AltModifier);
        QCOMPARE(r.fired, QList<int>{1});
        QTest::keyClick(&r.window, Qt::Key_F9, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(r.fired, (QList<int>{1, 2}));
        QTest::keyClick(&r.window, Qt::Key_Z);                           // the key without ALT is just a key
        QCOMPARE(int(r.fired.size()), 2);
    }

    void aKeyHeldDownFiresOnce() {
        Rig r;
        QVERIFY(r.backend->registerHotkey(1, Hotkey::parse("ALT+Z")));
        QTest::simulateEvent(&r.window, true, Qt::Key_Z, Qt::AltModifier, QString(), false);
        for (int i = 0; i < 5; i++) QTest::simulateEvent(&r.window, true, Qt::Key_Z, Qt::AltModifier, QString(), true);   // the keyboard repeating
        QTest::simulateEvent(&r.window, false, Qt::Key_Z, Qt::AltModifier, QString(), false);
        QCOMPARE(r.fired, QList<int>{1});
    }

    void aReleasedCombinationNoLongerFires() {
        Rig r;
        QVERIFY(r.backend->registerHotkey(1, Hotkey::parse("ALT+Z")));
        r.backend->unregisterHotkey(1);
        r.backend->unregisterHotkey(7);                                  // never registered: nothing to do
        QTest::keyClick(&r.window, Qt::Key_Z, Qt::AltModifier);
        QVERIFY(r.fired.isEmpty());
        QVERIFY(r.backend->registerHotkey(1, Hotkey::parse("ALT+X")));   // the id can be used again
        QTest::keyClick(&r.window, Qt::Key_X, Qt::AltModifier);
        QCOMPARE(r.fired, QList<int>{1});
    }

    void registeringAnIdAgainReplacesItsCombination() {
        Rig r;
        QVERIFY(r.backend->registerHotkey(1, Hotkey::parse("ALT+Z")));
        QVERIFY(r.backend->registerHotkey(1, Hotkey::parse("ALT+K")));
        QTest::keyClick(&r.window, Qt::Key_Z, Qt::AltModifier);
        QVERIFY(r.fired.isEmpty());
        QTest::keyClick(&r.window, Qt::Key_K, Qt::AltModifier);
        QCOMPARE(r.fired, QList<int>{1});
    }

    void theWindowGoingBeforeTheHotkeysIsSafe() {
        auto host = std::make_unique<QWidget>();
        auto backend = std::make_unique<LocalHotkeyBackend>(host.get());
        QVERIFY(backend->registerHotkey(1, Hotkey::parse("ALT+Z")));
        QVERIFY(backend->registerHotkey(2, Hotkey::parse("ALT+Y")));
        host.reset();                                                // the window is deleted first, and its shortcuts with it
        backend->unregisterHotkey(1);
        QVERIFY(!backend->registerHotkey(1, Hotkey::parse("ALT+Z")));    // nothing left to hang it on
        backend.reset();                                             // and nothing is deleted twice
    }

    void somethingThatIsNotACombinationIsRefused() {
        Rig r;
        QVERIFY(!r.backend->registerHotkey(1, Hotkey()));
        QVERIFY(!r.backend->registerHotkey(1, Hotkey::parse("ALT+")));
    }

    void itSaysThatItOnlyWorksInsideTheApp() {
        Rig r;
        QVERIFY(!r.backend->isGlobal());
    }

    void itWorksThroughTheManager() {
        Rig r;
        r.backend.reset();
        HotkeyManager manager(std::make_unique<LocalHotkeyBackend>(&r.window));
        QSignalSpy triggered(&manager, &HotkeyManager::triggered);
        manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        QVERIFY(manager.registrationError(HotkeyAction::Capture).isEmpty());
        QTest::keyClick(&r.window, Qt::Key_Y, Qt::AltModifier);
        QCOMPARE(triggered.count(), 1);
        QCOMPARE(triggered[0][0].value<HotkeyAction>(), HotkeyAction::Overlay);
        manager.suspend();                                               // a Settings field is recording
        QTest::keyClick(&r.window, Qt::Key_Y, Qt::AltModifier);
        QCOMPARE(triggered.count(), 1);
        manager.resume();
        QTest::keyClick(&r.window, Qt::Key_Z, Qt::AltModifier);
        QCOMPARE(triggered.count(), 2);
        QCOMPARE(triggered[1][0].value<HotkeyAction>(), HotkeyAction::Capture);
    }

    void thisSystemGetsTheBackendThatSuitsIt() {
        Rig r;
        const std::unique_ptr<HotkeyBackend> backend = makeHotkeyBackend(&r.window);
        QVERIFY(backend != nullptr);
#ifdef Q_OS_WIN
        QVERIFY(backend->isGlobal());
#else
        QVERIFY(!backend->isGlobal());
#endif
    }
};

QTEST_MAIN(TestHotkeyBackend)
#include "tst_hotkeybackend.moc"
