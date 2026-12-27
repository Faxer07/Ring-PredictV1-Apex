// The overlay: a small window that lies over the game, lets every click and key through, and says where the ring
// is likely to close. Its place, size and opacity are remembered.
#include <QtTest>

#include <algorithm>

#include <QAction>
#include <QApplication>
#include <QPainter>
#include <QScreen>
#include <QTemporaryDir>

#include "DataModels.h"
#include "GameState.h"
#include "OverlayWindow.h"
#include "SettingsManager.h"
#include "Theme.h"
#include "Widgets.h"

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

// What is cut, stands outside the panel or lies on something else; empty when nothing does
QString trouble(const OverlayWindow& overlay) {
    const OverlayWindow::Scene scene = overlay.scene();
    if (scene.panel.isEmpty()) return "there is no panel";
    if (!QRectF(overlay.rect()).contains(scene.panel)) return "the panel sticks out of the window";
    if (!scene.panel.contains(scene.gauge)) return "the gauge sticks out of the panel";
    QList<QPair<QString, QRectF>> placed{{"the gauge", scene.gauge}};
    if (overlay.isAdjusting()) placed.append({"the button", QRectF(overlay.doneRect())});
    for (const OverlayWindow::Text& t : scene.texts) {
        const QFontMetricsF m(t.font);
        QRectF ink(t.box.left(), t.box.center().y() - m.capHeight() / 2, m.horizontalAdvance(t.text), m.capHeight());
        if (t.wraps) ink = m.boundingRect(QRectF(t.box.topLeft(), QSizeF(t.box.width(), 10000)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, t.text);
        if (ink.width() > t.box.width() + .5 || ink.height() > t.box.height() + .5) return QString("\"%1\" is cut: %2x%3 in %4x%5").arg(t.text).arg(ink.width()).arg(ink.height()).arg(t.box.width()).arg(t.box.height());
        if (!scene.panel.adjusted(-.5, -.5, .5, .5).contains(ink)) return QString("\"%1\" stands outside the panel").arg(t.text);
        for (const auto& other : placed) if (ink.intersects(other.second)) return QString("\"%1\" lies on %2").arg(t.text, other.first);
        placed.append({"\"" + t.text + "\"", ink});
    }
    return {};
}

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

    // Rings all over three maps, those with the longest location names first: from one word to "BETWEEN TERRAFORMER AND QUARANTINE ZONE"
    struct Place { const char* map; double x, y; int letters; };
    QList<Place> places() {
        QList<Place> out;
        GameState state(data_);
        for (const char* map : {"BROKEN MOON", "STORM POINT", "E-DISTRICT"}) {
            state.setMapByName(map);
            for (int i = 0; i < 24; i++) {
                const Place place{map, 650. + 140 * (i % 6), 650. + 190 * (i / 6), 0};
                state.newGame();
                state.placeRing(2, place.x, place.y);
                const Results& r = state.results();
                if (r.hasPrediction) out << Place{map, place.x, place.y, int(std::max({r.spots[0].location.size() + 6, r.spots.value(1).line.size(), r.spots.value(2).line.size()}))};
            }
        }
        std::sort(out.begin(), out.end(), [](const Place& a, const Place& b) { return a.letters > b.letters; });
        return out;
    }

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

    // What it says about itself at launch lies on the app's own page, where two sets of words would mix
    void whatItSaysAboutItselfStandsOnSolidGround() {
        Rig r(data_);
        r.show();
        const auto opacity = [&] { return r.overlay->windowOpacity(); };
        QVERIFY(qAbs(opacity() - .70) < .01);
        r.overlay->introduce("This is the overlay.", 300);
        QVERIFY(r.all().contains("This is the overlay."));
        QVERIFY(opacity() > .95 && opacity() < 1);                   // a hair under 1 keeps the clicks going through
        QTRY_VERIFY_WITH_TIMEOUT(!r.all().contains("This is the overlay."), 2000);
        QVERIFY(qAbs(opacity() - .70) < .01);

        r.overlay->introduce("This is the overlay.", 60000);
        r.overlay->say("Reading the map...");                        // the game goes on: as see-through as ever
        QVERIFY(qAbs(opacity() - .70) < .01);
        r.overlay->introduce("This is the overlay.", 60000);
        r.overlay->setConcealed(true);
        QCOMPARE(opacity(), 0.0);
        r.overlay->setConcealed(false);
        QVERIFY(opacity() > .95);
        r.overlay->say(QString());
        QVERIFY(qAbs(opacity() - .70) < .01);

        r.overlay->introduce("This is the overlay.", 60000);
        r.settings.setOverlayOpacity(40);                           // who picks another one wants to see that
        QVERIFY(qAbs(opacity() - .40) < .01);
        QVERIFY(r.all().contains("This is the overlay."));
    }

    void itMakesWayAndIsBackWhereItWas() {
        Rig r(data_);
        r.overlay->reveal();
        const QRect place = r.overlay->geometry();
        r.overlay->setMakingWay(true);
        QVERIFY(!r.overlay->isVisible());
        r.overlay->setMakingWay(true);
        QVERIFY(!r.overlay->isVisible());
        r.overlay->setMakingWay(false);
        QVERIFY(r.overlay->isVisible());
        QCOMPARE(r.overlay->geometry(), place);
    }

    void hiddenItDoesNotComeBackAfterMakingWay() {
        Rig r(data_);
        r.overlay->setMakingWay(true);                               // never shown
        r.overlay->setMakingWay(false);
        QVERIFY(!r.overlay->isVisible());
        r.overlay->toggle();
        r.overlay->toggle();                                         // shown, and hidden again
        r.overlay->setMakingWay(true);
        r.overlay->setMakingWay(false);
        QVERIFY(!r.overlay->isVisible());
        r.overlay->toggle();
        r.overlay->setMakingWay(true);
        r.settings.setOverlayEnabled(false);                         // switched off while it made way
        r.overlay->setMakingWay(false);
        QVERIFY(!r.overlay->isVisible());
        r.settings.setOverlayEnabled(true);
        QVERIFY(!r.overlay->isVisible());
    }

    // Whether it is in the way depends on where it lies, so that has to be known before it is on the screen
    void whileItMakesWayItHasItsPlaceAlready() {
        Rig seen(data_), unseen(data_);
        seen.show();
        unseen.overlay->setMakingWay(true);
        unseen.overlay->reveal();
        QVERIFY(!unseen.overlay->isVisible());
        QCOMPARE(unseen.overlay->geometry(), seen.overlay->geometry());
    }

    void aScreenThatIsGoneDoesNotTakeItAlong() {
        Rig r(data_);
        r.show();
        const auto onAScreen = [&] { return QGuiApplication::primaryScreen()->availableGeometry().contains(r.overlay->geometry()); };
        QVERIFY(onAScreen());
        r.overlay->toggle();
        r.overlay->move(9000, 200);                                  // where a second screen was
        r.overlay->toggle();
        QVERIFY(onAScreen());
        r.overlay->setMakingWay(true);
        r.overlay->move(9000, 200);
        r.overlay->setMakingWay(false);
        QVERIFY(onAScreen());
    }

    void shownWhileItMakesWayItIsThereAfterwards() {
        for (const bool byHotkey : {true, false}) {
            Rig r(data_);
            r.overlay->setMakingWay(true);
            if (byHotkey) r.overlay->toggle(); else r.overlay->reveal();
            QVERIFY(!r.overlay->isVisible());
            r.overlay->setMakingWay(false);
            QVERIFY(r.overlay->isVisible());
        }
    }

    void whileItIsMovedItMakesNoWay() {
        Rig r(data_);
        r.overlay->reveal();
        r.overlay->setMakingWay(true);
        r.overlay->setAdjusting(true);
        QVERIFY(r.overlay->isVisible());
        r.overlay->setAdjusting(false);
        QVERIFY(!r.overlay->isVisible());
        // Whoever hears that the moving is over may let it stay, and it does not go out for a moment first
        r.overlay->setAdjusting(true);
        connect(r.overlay.get(), &OverlayWindow::adjustingChanged, this, [&r](bool on) { if (!on) r.overlay->setMakingWay(false); });
        QSignalSpy shown(r.overlay.get(), &OverlayWindow::shownChanged);
        r.overlay->setAdjusting(false);
        QVERIFY(r.overlay->isVisible());
        QCOMPARE(shown.count(), 0);
    }

    void itSaysTheRingTheBestSpotAndTheNextBest() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        const Results& res = r.state.results();
        QVERIFY(res.hasPrediction && res.spots.size() == 3);
        r.show();
        const QStringList lines = r.overlay->lines();
        QCOMPARE(lines.value(0), QString("Ring 2 on E-District"));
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
        QCOMPARE(r.overlay->lines().value(0), QString("Ring 3 on E-District"));
        r.state.setMapByName("OLYMPUS");
        QCOMPARE(r.overlay->lines().value(0), QString("Ring Predictor"));       // no ring on this map yet
        r.state.placeRing(2, 1000, 1000);
        QCOMPARE(r.overlay->lines().value(0), QString("Ring 2 on Olympus"));
    }

    void beforeARingIsPlacedItShowsNoOdds() {
        Rig r(data_);
        r.show();
        QVERIFY(r.state.isExample());
        const QString all = r.all();
        QVERIFY2(all.contains("No ring yet"), qPrintable(all));
        QVERIFY(!all.contains("%"));                                  // the example ring's odds are not the player's
        QVERIFY2(!all.contains("E-District"), qPrintable(all));       // and neither is its map
        QCOMPARE(r.overlay->scene().share, 0.0);
        QCOMPARE(r.overlay->scene().figure, QString());
        QCOMPARE(count(r.overlay->grab().toImage(), reddish), 0);
        r.overlay->setIdleText("No ring yet. Open the map and press ALT+Z.");
        QVERIFY(r.all().contains("Open the map and press ALT+Z"));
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
        QCOMPARE(r.overlay->scene().figure, QString());               // the gauge stands empty
        QCOMPARE(trouble(*r.overlay), QString());
    }

    // ---- How it looks

    void theOddsAreTheGaugeOfTheHomePage() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const SpotLine best = r.state.results().spots[0];
        const OverlayWindow::Scene scene = r.overlay->scene();
        QCOMPARE(scene.share, best.p);
        QCOMPARE(scene.figure, best.percent);
        QVERIFY(scene.gauge.width() >= 96 && scene.gauge.width() == scene.gauge.height());
        const QImage shot = r.overlay->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        QImage gauge(shot.size(), QImage::Format_ARGB32);
        gauge.fill(colors().background);
        QPainter p(&gauge);
        paintGauge(p, scene.gauge, best.p, best.percent);
        p.end();
        QCOMPARE(shot.copy(scene.gauge.toAlignedRect()), gauge.copy(scene.gauge.toAlignedRect()));
    }

    void thePanelIsRoundedAndOnlyAsTallAsWhatItSays() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QRectF panel = r.overlay->scene().panel;
        QCOMPARE(panel.topLeft(), QPointF(0, 0));
        QCOMPARE(panel.width(), 440.0);
        QVERIFY2(panel.height() < 160, qPrintable(QString::number(panel.height())));
        const QImage shot = r.overlay->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(shot.pixelColor(0, 0).alpha(), 0);                   // the corners are clear
        QCOMPARE(shot.pixelColor(shot.width() - 1, 0).alpha(), 0);
        QCOMPARE(shot.pixelColor(0, int(panel.height()) - 1).alpha(), 0);
        QCOMPARE(shot.pixelColor(shot.width() / 2, int(panel.height()) + 2).alpha(), 0);      // and so is all below the panel
        QCOMPARE(shot.pixelColor(shot.width() - 8, int(panel.height()) / 2), colors().background);
        QCOMPARE(shot.pixelColor(shot.width() / 2, 4).alpha(), 255);
    }

    void aMessageMakesThePanelLongerAndMovesNothing() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const OverlayWindow::Scene before = r.overlay->scene();
        QVERIFY(before.strip.isEmpty());
        for (const QString& message : {QString::fromUtf8("No map detected — open the map and try again."), QString("Broken Moon, but no ring found. Move Ring Predictor's window off the map and read it again.")}) {
            r.overlay->say(message, true);
            const OverlayWindow::Scene after = r.overlay->scene();
            QCOMPARE(after.panel.topLeft(), before.panel.topLeft());
            QVERIFY(after.panel.height() >= before.panel.height() + 20);
            QCOMPARE(after.gauge, before.gauge);
            QCOMPARE(after.texts.size(), before.texts.size() + 1);
            for (int i = 0; i < before.texts.size(); i++) QCOMPARE(after.texts[i].box, before.texts[i].box);
            QCOMPARE(after.strip.bottom(), after.panel.bottom());
            QCOMPARE(after.strip.width(), after.panel.width());
            QCOMPARE(trouble(*r.overlay), QString());
        }
    }

    void aProblemHasARedLineBesideIt() {
        Rig r(data_);
        r.show();
        const QString message = QString::fromUtf8("No map detected — open the map and try again.");
        for (const bool problem : {true, false}) {
            r.overlay->say(message, problem);
            const OverlayWindow::Scene scene = r.overlay->scene();
            const QImage strip = r.overlay->grab().toImage().copy(scene.strip.toAlignedRect());
            QCOMPARE(count(strip, reddish) > 20, problem);
        }
    }

    void theHeaderEndsBeforeTheButton() {
        // a map the user added can have a name of any length
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QRectF before = r.overlay->scene().texts[0].box;
        QCOMPARE(r.overlay->scene().texts[0].text, QString("Ring 2 on E-District"));
        r.overlay->setAdjusting(true);
        QVERIFY(r.overlay->doneRect().isValid() && r.overlay->doneRect().left() < before.right());
        QVERIFY(r.overlay->scene().texts[0].box.right() < r.overlay->doneRect().left());
        r.overlay->setAdjusting(false);
        QCOMPARE(r.overlay->scene().texts[0].box, before);
    }

    void nothingIsCutAtAnySize_data() {
        QTest::addColumn<QSize>("size");
        for (const QSize& s : {OverlayWindow::smallest(), kOverlaySize, QSize(660, 285), QSize(1760, 760), QSize(900, 152), QSize(352, 500)})
            QTest::addRow("%dx%d", s.width(), s.height()) << s;
    }
    void nothingIsCutAtAnySize() {
        QFETCH(QSize, size);
        Rig r(data_);
        r.show();
        r.overlay->resize(size);
        const QString name = "Kings Canyon After Dark";
        const auto look = [&](const QString& what) {
            for (const QString& message : {QString(), QString("Reading the map..."), QString::fromUtf8("No map detected — open the map and try again."),
                                           name + ", but no ring found. Move Ring Predictor's window off the map and read it again, or tap the map to place it."}) {
                for (bool problem : {false, true}) {
                    r.overlay->say(message, problem);
                    const QString found = trouble(*r.overlay);
                    if (!found.isEmpty()) return QString("%1, with \"%2\": %3").arg(what, message, found);
                }
            }
            r.overlay->say(QString());
            r.overlay->setNote("Match 86% (high). Part of the map was hidden. Not confirmed yet.");
            const QString found = trouble(*r.overlay);
            r.overlay->setNote(QString());
            return found.isEmpty() ? found : QString("%1, with a note: %2").arg(what, found);
        };
        r.overlay->setIdleText("No ring yet. Open the map and press CTRL+SHIFT+F12.");
        QCOMPARE(look("no ring"), QString());
        static const QList<Place> all = places();
        QVERIFY2(all.size() > 40 && all[8].letters > 38, qPrintable(QString("%1 places, letters %2 to %3").arg(all.size()).arg(all.first().letters).arg(all[8].letters)));
        for (int i = 0; i < 12; i++) {
            const Place& place = i < 9 ? all[i] : all[all.size() - 1 - (i - 9)];         // the longest names, and the shortest
            r.state.newGame();
            r.state.setMapByName(place.map);
            r.state.placeRing(2, place.x, place.y);
            QCOMPARE(look(r.all()), QString());
        }
        r.state.newGame();
        r.state.setMapByName("E-DISTRICT");
        r.state.placeRing(2, 1534.6, 947.1);
        r.state.setStage(3);
        r.state.placeRing(3, 400, 400);
        QVERIFY(!r.state.results().warning.isEmpty());
        QCOMPARE(look("a warning"), QString());
        r.overlay->setAdjusting(true);
        QCOMPARE(look("a warning while it is moved"), QString());
        r.state.newGame();
        QCOMPARE(look("no ring while it is moved"), QString());
        r.state.placeRing(2, 1534.6, 947.1);
        QCOMPARE(look("odds while it is moved"), QString());
    }

    void allOfItCanBeGrabbedWhileItIsMoved() {
        // On Windows a click on a clear pixel of the overlay lands on the window beneath it
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        r.overlay->resize(500, 320);
        r.overlay->setAdjusting(true);
        const QImage shot = r.overlay->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        int clear = 0;
        for (int y = 12; y < shot.height() - 12; y++) for (int x = 0; x < shot.width(); x++) clear += shot.pixelColor(x, y).alpha() < 100;
        QCOMPARE(clear, 0);
        QVERIFY(shot.pixelColor(shot.width() / 2, 0).alpha() >= 100 && shot.pixelColor(shot.width() / 2, shot.height() - 1).alpha() >= 100);
    }

    void theButtonThatEndsTheMoveAnswersToTheMouse() {
        Rig r(data_);
        r.show();
        r.overlay->setAdjusting(true);
        const QRect done = r.overlay->doneRect();
        const QPoint corner = done.topLeft() + QPoint(6, 4);
        QTest::mouseMove(r.overlay.get(), QPoint(30, 100));
        const QColor idle = r.overlay->grab().toImage().pixelColor(corner);
        QTest::mouseMove(r.overlay.get(), done.center());
        const QColor under = r.overlay->grab().toImage().pixelColor(corner);
        QVERIFY(reddish(idle));
        QVERIFY2(under != idle, "the button looks the same under the mouse");
        QTest::mouseMove(r.overlay.get(), QPoint(30, 100));
        QCOMPARE(r.overlay->grab().toImage().pixelColor(corner), idle);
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
        QVERIFY(r.all().contains("Drag to move"));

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
        const QString rest = " After Dark, but no ring found. Move Ring Predictor's window off the map and read it again, or tap the map to place it.";
        r.overlay->say("Kings Canyon" + rest, true);
        const QImage one = r.overlay->grab().toImage();
        r.overlay->say("Kings Garden" + rest, true);
        QVERIFY(r.overlay->grab().toImage() != one);                 // two names, two pictures: the first words can be read
    }

    void aNoteStaysUntilItIsTakenAway() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QString note = "Match 86% (high). Not confirmed yet.";
        r.overlay->setNote(note);
        QVERIFY(r.overlay->lines().contains(note));
        r.overlay->say("Reading the map...", false, 200);            // a message stands in front of the note
        QVERIFY(!r.overlay->lines().contains(note));
        QTRY_VERIFY_WITH_TIMEOUT(r.overlay->lines().contains(note), 3000);
        r.overlay->setNote(QString());
        QVERIFY(!r.all().contains("Not confirmed"));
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

    // A see-through window's picture and opacity go to the screen together, so not every system takes a new opacity
    // without a new painting
    void aNewOpacityComesWithANewPainting() {
        struct Counter : QObject {
            int paints = 0;
            bool eventFilter(QObject*, QEvent* e) override { paints += e->type() == QEvent::Paint; return false; }
        };
        Rig r(data_);
        r.show();
        QTest::qWait(50);
        Counter counter;
        r.overlay->installEventFilter(&counter);
        const auto painted = [&] { QTest::qWait(50); return std::exchange(counter.paints, 0) > 0; };
        QVERIFY(!painted());
        r.overlay->setConcealed(true);
        QVERIFY(painted());
        r.overlay->setConcealed(false);
        QVERIFY(painted());
        r.settings.setOverlayOpacity(35);
        QVERIFY(painted());
    }

    void itIsBlackWithARedGaugeWhiteWordsAndNoYellow() {
        Rig r(data_);
        r.state.placeRing(2, 1534.6, 947.1);
        r.show();
        const QImage shot = r.overlay->grab().toImage();
        QCOMPARE(count(shot, Theme::isYellow), 0);
        QVERIFY(count(shot, reddish) > 500);                         // the gauge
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
