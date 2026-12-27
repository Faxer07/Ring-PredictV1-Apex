// The overlay lies on top of everything, for the game's sake. On the app's own window it would only be in the way: there it
// goes off the screen, and it is back as soon as another program is in front of the window.
#include <QtTest>

#include <memory>

#include <QGuiApplication>
#include <QTemporaryDir>

#include "DataModels.h"
#include "GameState.h"
#include "MakeWay.h"
#include "OverlayWindow.h"
#include "OwnWindows.h"
#include "SettingsManager.h"
#include "Theme.h"

using namespace rp;

namespace {

std::string readText(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}

} // namespace

class TestMakeWay : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;

    struct Rig {
        QTemporaryDir dir;
        SettingsManager settings{dir.filePath("config.json")};
        GameState state;
        OverlayWindow overlay{&state, &settings};
        QWidget window;
        MakeWay way{&window, &overlay};
        bool inView = true;                // the app's window can be seen where the overlay lies
        QList<QRect> askedAbout;

        explicit Rig(const std::shared_ptr<const DataSet>& data) : state(data) {
            way.windowShowsIn = [this](const QRect& place) {
                askedAbout << place;
                return inView;
            };
            overlay.reveal();
        }
        void comeBackToTheApp() { emit qGuiApp->applicationStateChanged(Qt::ApplicationActive); }
        void leaveForAnotherProgram() { emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive); }
    };

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
    }

    // Has to be the first: from the first window on that can have the keyboard, Qt takes this program for the active one
    void aWindowIsSeenWhereItLiesWhileTheAppIsTheActiveProgram() {
        QWidget window(nullptr, Qt::ToolTip);                        // this kind never has the keyboard
        window.setGeometry(60, 70, 300, 200);
        const QRect inside(100, 100, 50, 50);
        QVERIFY(!canBeSeenIn(inside, &window));                      // not open yet
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(QGuiApplication::applicationState() != Qt::ApplicationActive);
        QVERIFY(!canBeSeenIn(inside, &window));                      // for all this program knows, another one is in front
        QWidget other;
        other.show();
        QTRY_COMPARE(QGuiApplication::applicationState(), Qt::ApplicationActive);
        QVERIFY(canBeSeenIn(inside, &window));
        QVERIFY(canBeSeenIn(QRect(340, 250, 500, 500), &window));    // a corner of it
        QVERIFY(!canBeSeenIn(QRect(400, 100, 50, 50), &window));     // beside it
        window.showMinimized();
        QVERIFY(!canBeSeenIn(inside, &window));
        window.showNormal();
        QVERIFY(canBeSeenIn(inside, &window));
        window.hide();
        QVERIFY(!canBeSeenIn(inside, &window));
        QVERIFY(!canBeSeenIn(inside, nullptr));
    }

    void itMakesWayForTheWindowAndIsBackWithTheGame() {
        Rig r(data_);
        const QRect place = r.overlay.geometry();
        QVERIFY(r.overlay.isVisible());
        r.way.look();
        QVERIFY(!r.overlay.isVisible());
        QCOMPARE(r.askedAbout.value(0), place);
        QTest::qWait(700);
        QVERIFY(!r.overlay.isVisible());

        r.inView = false;                                            // the game comes to the front. Nobody says so.
        QTRY_VERIFY_WITH_TIMEOUT(r.overlay.isVisible(), 1000);
        QCOMPARE(r.overlay.geometry(), place);
        r.inView = true;
        r.comeBackToTheApp();
        QVERIFY(!r.overlay.isVisible());
    }

    void aWindowSomewhereElseIsNotInTheWay() {
        Rig r(data_);
        r.inView = false;
        r.way.look();
        QVERIFY(r.overlay.isVisible());
    }

    void duringAMatchNothingIsLookedAt() {
        Rig r(data_);
        r.comeBackToTheApp();
        QVERIFY(!r.overlay.isVisible());
        r.leaveForAnotherProgram();
        r.inView = false;
        QTRY_VERIFY_WITH_TIMEOUT(r.overlay.isVisible(), 1000);
        const qsizetype before = r.askedAbout.size();
        QTest::qWait(700);
        QCOMPARE(r.askedAbout.size(), before);

        r.comeBackToTheApp();                                        // the window may be moved under the overlay now
        QTest::qWait(700);
        QVERIFY(r.askedAbout.size() > before + 1);
        r.inView = true;
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay.isVisible(), 1000);
    }

    void atLaunchItStaysForAMoment() {
        Rig r(data_);
        r.way.stayFor(500);
        r.way.look();
        QVERIFY(r.overlay.isVisible());
        r.comeBackToTheApp();
        QVERIFY(r.overlay.isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay.isVisible(), 2000);
        r.way.stayFor(60000);                                        // and once more while its settings are changed
        QVERIFY(r.overlay.isVisible());
        r.way.stayFor(0);
        QVERIFY(!r.overlay.isVisible());
    }

    void aStayEndsWithoutAWordWhenNothingIsInTheWay() {
        Rig r(data_);
        r.inView = false;
        r.way.stayFor(50);
        QTest::qWait(400);
        QVERIFY(r.overlay.isVisible());
    }

    // Windows may leave another program in front when this one starts. Then nothing but the end of the stay is heard.
    void theEndOfAStayCountsInAnotherProgramToo() {
        Rig r(data_);
        r.inView = false;
        r.leaveForAnotherProgram();
        r.way.stayFor(300);
        r.inView = true;
        QTest::qWait(150);
        QVERIFY(r.overlay.isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay.isVisible(), 1000);
    }

    void askedForItStaysUntilTheUserComesBackToTheApp() {
        Rig r(data_);
        r.way.look();
        QVERIFY(!r.overlay.isVisible());
        r.way.askedFor();
        QVERIFY(r.overlay.isVisible());
        QTest::qWait(700);
        QVERIFY(r.overlay.isVisible());
        r.comeBackToTheApp();
        QVERIFY(!r.overlay.isVisible());
    }

    void askedForItStaysUntilTheGameHasBeenInFront() {
        Rig r(data_);
        r.way.look();
        r.way.askedFor();
        r.inView = false;
        QTRY_VERIFY_WITH_TIMEOUT(!r.askedAbout.isEmpty(), 1000);
        r.way.look();
        QVERIFY(r.overlay.isVisible());
        r.inView = true;
        r.way.look();
        QVERIFY(!r.overlay.isVisible());
    }

    // In a match the answer to a capture is on the overlay. In the app it is on the page, which the overlay would cover.
    void anAnswerBringsItUpExceptInTheApp() {
        Rig r(data_);
        r.comeBackToTheApp();
        QVERIFY(!r.overlay.isVisible());
        r.way.askedForAnAnswer();
        QVERIFY(!r.overlay.isVisible());
        r.leaveForAnotherProgram();
        QVERIFY(!r.overlay.isVisible());                             // the window can still be seen beside the other program
        r.way.askedForAnAnswer();
        QVERIFY(r.overlay.isVisible());
        r.comeBackToTheApp();
        QVERIFY(!r.overlay.isVisible());
    }

    void onceTheProgramClosesItStaysAway() {
        Rig r(data_);
        r.way.look();
        QVERIFY(!r.overlay.isVisible());
        r.way.stop();
        r.inView = false;
        QTest::qWait(700);
        r.way.look();
        r.way.askedFor();
        r.way.stayFor(1000);
        r.comeBackToTheApp();
        QVERIFY(!r.overlay.isVisible());
    }

    // Without a word from outside: the window as it is
    void withoutAnAnswerFromOutsideTheWindowItselfIsLookedAt() {
        Rig r(data_);
        MakeWay way(&r.window, &r.overlay);
        r.window.setGeometry(r.overlay.geometry().adjusted(-50, -50, 50, 50));
        way.look();
        QVERIFY(r.overlay.isVisible());                              // the window is not even open
        r.window.show();
        r.window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&r.window));
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay.isVisible(), 1000);
        r.window.move(r.overlay.geometry().bottomRight() + QPoint(200, 200));
        QTRY_VERIFY_WITH_TIMEOUT(r.overlay.isVisible(), 1000);
        r.window.move(r.overlay.geometry().topLeft() - QPoint(20, 20));
        QTRY_VERIFY_WITH_TIMEOUT(!r.overlay.isVisible(), 1000);
        r.window.hide();
        QTRY_VERIFY_WITH_TIMEOUT(r.overlay.isVisible(), 1000);
    }
};

QTEST_MAIN(TestMakeWay)
#include "tst_makeway.moc"
