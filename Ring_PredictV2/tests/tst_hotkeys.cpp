// Hotkeys: reading and writing key combinations, which ones are refused, and how the manager behaves when the
// system refuses one or an action is still running. A stand-in backend plays the operating system.
#include <QtTest>
#include <QSignalSpy>

#include "Hotkey.h"
#include "HotkeyManager.h"

using namespace rp;

// Plays the operating system: remembers what is registered and can be told that another program owns a combination
class FakeSystem : public HotkeyBackend {
public:
    bool registerHotkey(int id, const Hotkey& key) override {
        if (taken.contains(key.toString())) return false;
        registered[id] = key.toString();
        return true;
    }
    void unregisterHotkey(int id) override { registered.remove(id); }
    bool isGlobal() const override { return true; }
    void press(const QString& combination) {
        for (auto it = registered.cbegin(); it != registered.cend(); ++it) if (it.value() == combination) { pressed(it.key()); return; }
    }
    QMap<int, QString> registered;
    QStringList taken;
};

struct Rig {
    FakeSystem* system = new FakeSystem;
    HotkeyManager manager{std::unique_ptr<HotkeyBackend>(system)};
};

class TestHotkeys : public QObject {
    Q_OBJECT
private slots:
    void combinationsAreWrittenTheWayTheSpecWritesThem() {
        QCOMPARE(Hotkey::parse("ALT+Z").toString(), QString("ALT+Z"));
        QCOMPARE(Hotkey::parse("alt + y").toString(), QString("ALT+Y"));
        QCOMPARE(Hotkey::parse("Shift+Ctrl+F5").toString(), QString("CTRL+SHIFT+F5"));
        QCOMPARE(Hotkey::parse("CTRL+ALT+SHIFT+7").toString(), QString("CTRL+ALT+SHIFT+7"));
        QCOMPARE(Hotkey::parse("Control+PageUp").toString(), QString("CTRL+PAGEUP"));
    }
    void nonsenseIsNotAHotkey() {
        for (const char* text : {"", "ALT+", "ALT", "ALT+ZZ", "HYPER+Z", "ALT+Z+Y", "+", "CTRL+SHIFT"})
            QVERIFY2(!Hotkey::parse(text).isValid(), text);
    }
    void defaultsAreAltZAndAltY() {
        QCOMPARE(HotkeyManager::defaultFor(HotkeyAction::Capture).toString(), QString("ALT+Z"));
        QCOMPARE(HotkeyManager::defaultFor(HotkeyAction::Overlay).toString(), QString("ALT+Y"));
    }
    void windowsCodesMatchTheKeys() {
        const Hotkey z = Hotkey::parse("ALT+Z");
        QCOMPARE(z.nativeModifiers(), 0x0001u);                   // MOD_ALT
        QCOMPARE(z.nativeKey(), 0x5Au);                           // 'Z'
        const Hotkey f5 = Hotkey::parse("CTRL+SHIFT+F5");
        QCOMPARE(f5.nativeModifiers(), 0x0002u | 0x0004u);        // MOD_CONTROL | MOD_SHIFT
        QCOMPARE(f5.nativeKey(), 0x74u);                          // VK_F5
    }
    void keyEventsBecomeCombinations() {
        QCOMPARE(Hotkey::fromKeyEvent(Qt::Key_X, Qt::AltModifier).toString(), QString("ALT+X"));
        QCOMPARE(Hotkey::fromKeyEvent(Qt::Key_F9, Qt::ControlModifier | Qt::ShiftModifier).toString(), QString("CTRL+SHIFT+F9"));
        QVERIFY(!Hotkey::fromKeyEvent(Qt::Key_Alt, Qt::AltModifier).isValid());          // a modifier on its own is not a combination yet
        QVERIFY(!Hotkey::fromKeyEvent(Qt::Key_unknown, Qt::AltModifier).isValid());
    }

    void conflictsAndUnsafeCombinationsAreRefused_data() {
        QTest::addColumn<QString>("candidate");
        QTest::addColumn<bool>("accepted");
        QTest::addColumn<QString>("mentions");
        QTest::newRow("a free combination") << "ALT+X" << true << "";
        QTest::newRow("ctrl shift f5") << "CTRL+SHIFT+F5" << true << "";
        QTest::newRow("a function key alone") << "F8" << true << "";
        QTest::newRow("the other hotkey") << "ALT+Y" << false << "Overlay Hotkey";
        QTest::newRow("alt tab") << "ALT+TAB" << false << "Windows";
        QTest::newRow("alt f4") << "ALT+F4" << false << "Windows";
        QTest::newRow("ctrl c") << "CTRL+C" << false << "Windows";
        QTest::newRow("ctrl alt delete") << "CTRL+ALT+DELETE" << false << "Windows";
        QTest::newRow("ctrl shift esc") << "CTRL+SHIFT+ESC" << false << "Windows";
        QTest::newRow("windows key") << "WIN+Z" << false << "Windows";
        QTest::newRow("a letter alone") << "Z" << false << "CTRL or ALT";
        QTest::newRow("shift letter") << "SHIFT+Z" << false << "CTRL or ALT";
        QTest::newRow("nothing") << "" << false << "";
    }
    void conflictsAndUnsafeCombinationsAreRefused() {
        QFETCH(QString, candidate); QFETCH(bool, accepted); QFETCH(QString, mentions);
        const QString why = validateHotkey(Hotkey::parse(candidate), Hotkey::parse("ALT+Y"), "Overlay Hotkey");
        QCOMPARE(why.isEmpty(), accepted);
        if (!accepted) QVERIFY2(why.contains(mentions), qPrintable(why));
    }

    // ---- The manager
    void startRegistersBothHotkeysAndPressesReachTheApp() {
        Rig rig;
        QSignalSpy fired(&rig.manager, &HotkeyManager::triggered);
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        QCOMPARE(int(rig.system->registered.size()), 2);
        rig.system->press("ALT+Z");
        rig.system->press("ALT+Y");
        QCOMPARE(int(fired.count()), 2);
        QCOMPARE(fired[0][0].value<HotkeyAction>(), HotkeyAction::Capture);
        QCOMPARE(fired[1][0].value<HotkeyAction>(), HotkeyAction::Overlay);
        QVERIFY(rig.manager.registrationError(HotkeyAction::Capture).isEmpty());
    }
    void rebindingMovesTheHotkey() {
        Rig rig;
        QSignalSpy fired(&rig.manager, &HotkeyManager::triggered);
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        QCOMPARE(rig.manager.rebind(HotkeyAction::Capture, Hotkey::parse("ALT+X")), QString());
        QCOMPARE(rig.manager.binding(HotkeyAction::Capture).toString(), QString("ALT+X"));
        rig.system->press("ALT+Z");                               // the old combination is free again
        QCOMPARE(int(fired.count()), 0);
        rig.system->press("ALT+X");
        QCOMPARE(int(fired.count()), 1);
        QCOMPARE(fired[0][0].value<HotkeyAction>(), HotkeyAction::Capture);
    }
    void aRefusedRebindKeepsTheOldHotkeyWorking() {
        Rig rig;
        QSignalSpy fired(&rig.manager, &HotkeyManager::triggered);
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        // the other action's combination, an operating-system shortcut, and a key with no modifier
        for (const char* bad : {"ALT+Y", "ALT+TAB", "Z"}) {
            QVERIFY2(!rig.manager.rebind(HotkeyAction::Capture, Hotkey::parse(bad)).isEmpty(), bad);
            QCOMPARE(rig.manager.binding(HotkeyAction::Capture).toString(), QString("ALT+Z"));
        }
        rig.system->press("ALT+Z");
        QCOMPARE(int(fired.count()), 1);
    }
    void aCombinationAnotherProgramOwnsIsRefusedAndTheOldOneStays() {
        Rig rig;
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        rig.system->taken << "ALT+Q";
        const QString why = rig.manager.rebind(HotkeyAction::Capture, Hotkey::parse("ALT+Q"));
        QVERIFY2(why.contains("ALT+Q") && why.contains("another program"), qPrintable(why));
        QCOMPARE(rig.manager.binding(HotkeyAction::Capture).toString(), QString("ALT+Z"));
        QCOMPARE(rig.system->registered.value(int(HotkeyAction::Capture)), QString("ALT+Z"));
    }
    void aHotkeyTheSystemRefusesAtStartIsReportedForSettings() {
        Rig rig;
        rig.system->taken << "ALT+Z";
        QSignalSpy changed(&rig.manager, &HotkeyManager::registrationChanged);
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        QVERIFY2(rig.manager.registrationError(HotkeyAction::Capture).contains("ALT+Z"), qPrintable(rig.manager.registrationError(HotkeyAction::Capture)));
        QVERIFY(rig.manager.registrationError(HotkeyAction::Overlay).isEmpty());
        QVERIFY(changed.count() >= 1);
        // once the other program lets go, a rebind to the same combination works
        rig.system->taken.clear();
        QCOMPARE(rig.manager.rebind(HotkeyAction::Capture, Hotkey::parse("ALT+Z")), QString());
        QVERIFY(rig.manager.registrationError(HotkeyAction::Capture).isEmpty());
    }
    void resetRestoresAltZAndAltY() {
        Rig rig;
        rig.manager.start(Hotkey::parse("CTRL+F7"), Hotkey::parse("CTRL+F8"));
        rig.manager.resetToDefaults();
        QCOMPARE(rig.manager.binding(HotkeyAction::Capture).toString(), QString("ALT+Z"));
        QCOMPARE(rig.manager.binding(HotkeyAction::Overlay).toString(), QString("ALT+Y"));
        QCOMPARE(rig.system->registered.value(int(HotkeyAction::Capture)), QString("ALT+Z"));
        QCOMPARE(rig.system->registered.value(int(HotkeyAction::Overlay)), QString("ALT+Y"));
    }
    void hotkeysCanBeSwappedThroughAFreeCombination() {
        Rig rig;
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        QCOMPARE(rig.manager.rebind(HotkeyAction::Capture, Hotkey::parse("ALT+X")), QString());
        QCOMPARE(rig.manager.rebind(HotkeyAction::Overlay, Hotkey::parse("ALT+Z")), QString());
        QCOMPARE(rig.manager.rebind(HotkeyAction::Capture, Hotkey::parse("ALT+Y")), QString());
        QCOMPARE(rig.manager.binding(HotkeyAction::Capture).toString(), QString("ALT+Y"));
        QCOMPARE(rig.manager.binding(HotkeyAction::Overlay).toString(), QString("ALT+Z"));
    }
    void pressesAreIgnoredWhileTheActionIsStillRunning() {
        Rig rig;
        QSignalSpy fired(&rig.manager, &HotkeyManager::triggered);
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        rig.system->press("ALT+Z");
        rig.manager.setBusy(HotkeyAction::Capture, true);         // the capture has started
        rig.system->press("ALT+Z");
        rig.system->press("ALT+Z");
        rig.system->press("ALT+Y");                               // the other action is not held up
        QCOMPARE(int(fired.count()), 2);
        rig.manager.setBusy(HotkeyAction::Capture, false);
        rig.system->press("ALT+Z");
        QCOMPARE(int(fired.count()), 3);
    }
    void nothingFiresWhileAFieldIsRecording() {
        Rig rig;
        QSignalSpy fired(&rig.manager, &HotkeyManager::triggered);
        rig.manager.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+Y"));
        rig.manager.suspend();                                    // a Settings field is waiting for a combination
        QVERIFY(rig.system->registered.isEmpty());                // so the keys reach the field instead of the system
        rig.manager.resume();
        QCOMPARE(int(rig.system->registered.size()), 2);
        rig.system->press("ALT+Y");
        QCOMPARE(int(fired.count()), 1);
    }
};

QTEST_GUILESS_MAIN(TestHotkeys)
#include "tst_hotkeys.moc"
