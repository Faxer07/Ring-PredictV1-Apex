// Settings: the defaults from the specification, what is kept between sessions, and what happens to a damaged
// or out-of-range config file.
#include <QtTest>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "SettingsManager.h"

using namespace rp;

static void writeFile(const QString& path, const QByteArray& text) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}

class TestSettings : public QObject {
    Q_OBJECT
private slots:
    void everySettingHasTheSpecsDefault() {
        QTemporaryDir dir;
        SettingsManager s(dir.filePath("config.json"));
        s.load();                                                 // no file yet
        QCOMPARE(s.settings().captureHotkey, QString("ALT+Z"));
        QCOMPARE(s.settings().overlayHotkey, QString("ALT+Y"));
        QCOMPARE(s.settings().overlayEnabled, true);
        QCOMPARE(s.settings().overlayOpacity, 70);
        QCOMPARE(s.settings().initialMap, QString("E-DISTRICT"));
        QCOMPARE(s.settings().initialRing, 2);
        QVERIFY(!s.settings().overlayGeometry.isValid());         // not placed yet: the app picks a spot
    }
    void changesSurviveARestart() {
        QTemporaryDir dir;
        const QString file = dir.filePath("nested/config.json"); // the folder does not exist yet
        {
            SettingsManager s(file);
            s.load();
            s.setHotkeys("ALT+X", "CTRL+F8");
            s.setOverlayEnabled(false);
            s.setOverlayOpacity(35);
            s.setOverlayGeometry(QRect(120, 80, 400, 170));
        }
        SettingsManager again(file);
        again.load();
        QCOMPARE(again.settings().captureHotkey, QString("ALT+X"));
        QCOMPARE(again.settings().overlayHotkey, QString("CTRL+F8"));
        QCOMPARE(again.settings().overlayEnabled, false);
        QCOMPARE(again.settings().overlayOpacity, 35);
        QCOMPARE(again.settings().overlayGeometry, QRect(120, 80, 400, 170));
    }
    void theConfigFileIsReadableJson() {
        QTemporaryDir dir;
        SettingsManager s(dir.filePath("config.json"));
        s.load();
        s.setOverlayOpacity(55);
        QFile f(dir.filePath("config.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        QVERIFY2(text.contains("\"overlayOpacity\": 55"), text.constData());
        QVERIFY(text.contains("\"captureHotkey\": \"ALT+Z\""));
        QVERIFY(text.contains("\n"));
    }
    void opacityStaysBetween0And100() {
        QTemporaryDir dir;
        SettingsManager s(dir.filePath("config.json"));
        s.load();
        s.setOverlayOpacity(250);
        QCOMPARE(s.settings().overlayOpacity, 100);
        s.setOverlayOpacity(-4);
        QCOMPARE(s.settings().overlayOpacity, 0);
    }
    void aDamagedFileFallsBackToDefaults() {
        QTemporaryDir dir;
        writeFile(dir.filePath("config.json"), "{ \"overlayOpacity\": 4");
        SettingsManager s(dir.filePath("config.json"));
        s.load();
        QCOMPARE(s.settings().overlayOpacity, 70);
        QCOMPARE(s.settings().captureHotkey, QString("ALT+Z"));
    }
    void outOfRangeAndWrongTypedValuesAreRepaired() {
        QTemporaryDir dir;
        writeFile(dir.filePath("config.json"), R"({
            "captureHotkey": "banana", "overlayHotkey": 12, "overlayEnabled": "yes", "overlayOpacity": 900,
            "initialRing": 9, "initialMap": "", "overlayGeometry": {"x": 10, "y": 10, "width": -5, "height": 0}})");
        SettingsManager s(dir.filePath("config.json"));
        s.load();
        QCOMPARE(s.settings().captureHotkey, QString("ALT+Z"));
        QCOMPARE(s.settings().overlayHotkey, QString("ALT+Y"));
        QCOMPARE(s.settings().overlayEnabled, true);
        QCOMPARE(s.settings().overlayOpacity, 100);
        QCOMPARE(s.settings().initialRing, 2);
        QCOMPARE(s.settings().initialMap, QString("E-DISTRICT"));
        QVERIFY(!s.settings().overlayGeometry.isValid());
    }
    void twoActionsOnTheSameKeyInTheFileGoBackToDefaults() {
        QTemporaryDir dir;
        writeFile(dir.filePath("config.json"), R"({"captureHotkey": "ALT+Q", "overlayHotkey": "alt+q"})");
        SettingsManager s(dir.filePath("config.json"));
        s.load();
        QCOMPARE(s.settings().captureHotkey, QString("ALT+Z"));
        QCOMPARE(s.settings().overlayHotkey, QString("ALT+Y"));
    }
    void aSaveThatFailsSaysWhyAndTheChangeStillCounts() {
        QTemporaryDir dir;
        writeFile(dir.filePath("taken"), "a file where the folder should be");
        SettingsManager s(dir.filePath("taken/config.json"));
        s.load();
        QVERIFY(s.saveError().isEmpty());                         // nothing was saved yet
        QSignalSpy changed(&s, &SettingsManager::changed);
        s.setOverlayOpacity(40);
        QCOMPARE(s.settings().overlayOpacity, 40);
        QCOMPARE(changed.count(), 1);
        QVERIFY2(s.saveError().contains("config.json") && s.saveError().contains("folder"), qPrintable(s.saveError()));

        QVERIFY(QFile::remove(dir.filePath("taken")));            // the way is clear: the next save works and the error goes
        s.setOverlayOpacity(45);
        QVERIFY2(s.saveError().isEmpty(), qPrintable(s.saveError()));
        QVERIFY(QFile::exists(dir.filePath("taken/config.json")));
    }
    void settingsAnnounceChanges() {
        QTemporaryDir dir;
        SettingsManager s(dir.filePath("config.json"));
        s.load();
        QSignalSpy changed(&s, &SettingsManager::changed);
        s.setOverlayOpacity(40);
        s.setOverlayOpacity(40);                                  // no change, no announcement
        s.setOverlayEnabled(false);
        QCOMPARE(int(changed.count()), 2);
    }

    // ---- Where the overlay goes
    void theOverlayStartsHorizontallyCenteredInTheUpperPartOfTheScreen() {
        const QRect screen(0, 0, 1920, 1080);
        const QRect r = defaultOverlayRect(screen);
        QCOMPARE(r.size(), QSize(440, 190));                       // room for the odds, the ring and two alternatives
        QCOMPARE(r.size(), kOverlaySize);
        QVERIFY(screen.contains(r));
        QVERIFY(std::abs(r.center().x() - screen.center().x()) <= 1);
        QVERIFY(r.bottom() < screen.center().y() - 100);          // clear of the crosshair
    }
    void aSavedPositionOnAScreenThatIsGoneComesBackOntoAScreen() {
        const QList<QRect> screens{QRect(0, 0, 1920, 1080)};
        const QRect lost(2600, 300, 460, 200);                    // was on a second monitor
        const QRect r = fitToScreens(lost, screens);
        QVERIFY(screens[0].contains(r));
        QCOMPARE(r.size(), lost.size());
    }
    void aPositionThatIsStillVisibleIsLeftAlone() {
        const QList<QRect> screens{QRect(0, 0, 1920, 1080), QRect(1920, 0, 1920, 1080)};
        const QRect kept(2500, 300, 460, 200);
        QCOMPARE(fitToScreens(kept, screens), kept);
    }
    void anOverlayBiggerThanTheScreenIsShrunkToFit() {
        const QList<QRect> screens{QRect(0, 0, 1280, 720)};
        const QRect r = fitToScreens(QRect(-50, -50, 5000, 3000), screens);
        QVERIFY(screens[0].contains(r));
    }
    void withNoPlacementYetTheDefaultSpotIsUsed() {
        const QList<QRect> screens{QRect(0, 0, 1920, 1080)};
        QCOMPARE(fitToScreens(QRect(), screens), defaultOverlayRect(screens[0]));
        QVERIFY(fitToScreens(QRect(), {}).isValid());             // no screen at all: still a usable size
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
