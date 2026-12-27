// The Home page: its exact wording, what it opens on, and what its controls do to the session.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>

#include "Crowded.h"
#include "GameState.h"
#include "HomePage.h"
#include "MapPictures.h"
#include "MapRenderer.h"
#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {

std::string readText(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll().toStdString();
}

template <typename T> T* withText(QWidget* root, const QString& text) {
    for (T* w : root->findChildren<T*>()) if (w->text() == text) return w;
    return nullptr;
}
QLabel* label(QWidget* root, const QString& text) { return withText<QLabel>(root, text); }
QAbstractButton* button(QWidget* root, const QString& text) { return withText<QAbstractButton>(root, text); }
bool shows(QWidget* root, QWidget* w) { return w && w->isVisibleTo(root); }
QLabel* labelMatching(QWidget* root, const QRegularExpression& pattern) {
    for (QLabel* w : root->findChildren<QLabel*>()) if (w->isVisibleTo(root) && pattern.match(w->text()).hasMatch()) return w;
    return nullptr;
}

} // namespace

class TestHome : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;

    struct Home {
        std::unique_ptr<GameState> state;
        std::unique_ptr<MapPictures> pictures;
        std::unique_ptr<HomePage> page;
        MapRenderer* map() const { return page->map(); }
    };
    Home home(QSize size = {1280, 744}, std::shared_ptr<const DataSet> data = nullptr) {
        Home h;
        h.state = std::make_unique<GameState>(data ? data : data_);
        h.pictures = std::make_unique<MapPictures>();
        h.page = std::make_unique<crowded::AnySize<HomePage>>(h.state.get(), h.pictures.get());
        h.page->map()->setAnimated(false);
        h.page->resize(size);
        h.page->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(h.page.get())); }();
        return h;
    }

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
    }

    static RingGauge* gauge(QWidget* page) { return page->findChildren<RingGauge*>().value(0); }
    static QRect placeOf(QWidget* page, QWidget* w) { return {w->mapTo(page, QPoint()), w->size()}; }

    // ---- Wording

    void everySpecifiedLabelIsThereLetterForLetter() {
        Home h = home();
        QWidget* p = h.page.get();
        for (const char* text : {"CALL THE LAST RING BEFORE IT CLOSES", "UPLOAD A SCREENSHOT OF YOUR MAP, OR TAP THE MIDDLE OF YOUR NEWEST RING.",
                                 "HALF OF GAMES END HERE", "8 IN 10 END IN HERE", "WHERE IT SHOULD END", "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST."})
            QVERIFY2(shows(p, label(p, text)), text);
        for (const char* text : {"UPLOAD SCREENSHOT", "TAP THE MAP", "ZOOM IN", "NEW GAME", "RING 2", "RING 3", "RING 4",
                                 "E-DISTRICT", "OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"})
            QVERIFY2(shows(p, button(p, text)), text);
        QCOMPARE(h.map()->scaleLabel(), QString("250 M"));
    }

    void theHeadlineIsTheBiggestLineOfTheIntroduction() {
        Home h = home();
        QLabel* headline = label(h.page.get(), "CALL THE LAST RING BEFORE IT CLOSES");
        QLabel* subtext = label(h.page.get(), "UPLOAD A SCREENSHOT OF YOUR MAP, OR TAP THE MIDDLE OF YOUR NEWEST RING.");
        QVERIFY(headline->font().pixelSize() >= 34);
        QVERIFY(headline->font().bold());
        QVERIFY2(headline->height() < 2 * QFontMetrics(headline->font()).height(), "one line");
        QVERIFY(subtext->font().pixelSize() <= 16);
        QVERIFY(headline->mapTo(h.page.get(), QPoint()).y() < subtext->mapTo(h.page.get(), QPoint()).y());
    }

    void uploadIsFilledAndTapTheMapIsOutlinedSideBySide() {
        Home h = home();
        Button* upload = qobject_cast<Button*>(button(h.page.get(), "UPLOAD SCREENSHOT"));
        Button* tap = qobject_cast<Button*>(button(h.page.get(), "TAP THE MAP"));
        QVERIFY(upload && tap);
        QCOMPARE(upload->style(), Button::Filled);
        QCOMPARE(tap->style(), Button::Outlined);
        const QPoint a = upload->mapTo(h.page.get(), QPoint()), b = tap->mapTo(h.page.get(), QPoint());
        QCOMPARE(a.y(), b.y());
        QVERIFY(b.x() >= a.x() + upload->width());
        // the main action is red
        QImage shot(upload->size(), QImage::Format_RGB32);
        upload->render(&shot);
        const QColor fill = shot.pixelColor(4, 4);
        QVERIFY(fill.red() > 200 && fill.green() < 110 && fill.blue() < 110);
    }

    // ---- What it opens on

    void itOpensOnEDistrictAndRing2() {
        Home h = home();
        QWidget* p = h.page.get();
        QCOMPARE(h.state->mapName(), QString("E-DISTRICT"));
        QCOMPARE(h.state->stage(), 2);
        QVERIFY(button(p, "E-DISTRICT")->isChecked());
        for (const char* other : {"OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"}) QVERIFY(!button(p, other)->isChecked());
        QVERIFY(button(p, "RING 2")->isChecked());
        QVERIFY(!button(p, "RING 3")->isChecked());
        QVERIFY(!button(p, "RING 4")->isChecked());
        QVERIFY(!h.map()->isZoomedIn());
        QVERIFY(!button(p, "NEW GAME")->isEnabled());                    // nothing to clear yet
    }

    void theMapButtonsStandInTwoRows() {
        Home h = home();
        QWidget* p = h.page.get();
        QList<int> rows;
        for (const char* name : {"E-DISTRICT", "OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"}) rows << button(p, name)->mapTo(p, QPoint()).y();
        QCOMPARE(rows[0], rows[1]);
        QCOMPARE(rows[1], rows[2]);
        QCOMPARE(rows[3], rows[4]);
        QVERIFY(rows[3] > rows[0]);
        QVERIFY(rows[3] < h.map()->mapTo(p, QPoint()).y());              // above the map they choose
    }

    // Maps can be added to the data files. Their buttons get more rows, and no button ever lies on another.
    void moreMapsGetMoreRowsOfButtons() {
        const QStringList more{"KINGS CANYON", "SKULL TOWN", "PHASE RUNNER", "PARTY CRASHER", "THE OLD SHIPYARD AT NIGHT", "ENCORE", "OVERFLOW", "HABITAT 4", "DROP OFF"};
        for (int count : {6, 8, 9, 14}) {
            DataSet d = *data_;
            for (int i = 5; i < count; i++) {
                d.maps.push_back(data_->maps[size_t(i % 5)]);
                d.maps.back().name = more[i - 5].toStdString();
            }
            Home h = home({1440, 796}, std::make_shared<const DataSet>(d));
            for (const QSize size : {QSize(1440, 796), QSize(760, 504), QSize(1120, 576), QSize(1280, 656), QSize(1920, 950)}) {
                h.page->resize(size);
                for (int i = 0; i < 12; i++) QApplication::processEvents();
                QCOMPARE(h.page->size(), size);
                QList<QRect> buttons;
                QMap<int, int> rows;
                for (const MapInfo& m : d.maps) {
                    QAbstractButton* b = button(h.page.get(), QString::fromStdString(m.name));
                    QVERIFY2(b && b->isVisible(), m.name.c_str());
                    const QRect place(b->mapTo(h.page.get(), QPoint()), b->size());
                    const QString where = QString("%1 maps, %2x%3: %4").arg(count).arg(size.width()).arg(size.height()).arg(QString::fromStdString(m.name));
                    for (const QRect& other : buttons) QVERIFY2(!place.intersects(other), qPrintable(where));
                    QVERIFY2(place.right() <= h.map()->mapTo(h.page.get(), QPoint()).x() + h.map()->width(), qPrintable(where));       // nor beyond the map
                    buttons << place;
                    rows[place.y()]++;
                }
                QCOMPARE(int(rows.size()), count <= 8 ? 2 : (count + 3) / 4);
            }
        }
    }

    void theWarningIsHiddenAtFirst() {
        Home h = home();
        const QList<WarningPanel*> panels = h.page->findChildren<WarningPanel*>();
        QCOMPARE(panels.size(), 1);
        QVERIFY(!panels.first()->isVisibleTo(h.page.get()));
    }

    // ---- Rings that do not fit

    void aRingThatSticksOutBringsUpTheWarningAndTakesTheOddsAway() {
        Home h = home();
        QWidget* p = h.page.get();
        const MapInfo& m = *h.state->map();
        WarningPanel* warning = h.page->findChildren<WarningPanel*>().first();
        h.state->placeRing(2, 1000, 1000);
        QVERIFY(!warning->isVisibleTo(p));
        QVERIFY(labelMatching(p, QRegularExpression("^BASED ON THE ")));
        h.state->setStage(3);
        h.state->placeRing(3, 1000 + 345 + m.ringRadii[1] - m.ringRadii[2], 1000);
        QVERIFY(warning->isVisibleTo(p));
        QCOMPARE(warning->text(), QString("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF."));
        // no prediction while the rings are wrong
        QVERIFY(!h.state->results().hasPrediction);
        QVERIFY(!labelMatching(p, QRegularExpression("^BASED ON THE ")));
        QVERIFY(!gauge(p)->isVisibleTo(p));
        QCOMPARE(h.page->findChildren<BarChart*>().first()->isVisibleTo(p), false);
        // moved back inside, the odds return
        h.state->placeRing(3, 1040, 1010);
        QVERIFY(!warning->isVisibleTo(p));
        QVERIFY(labelMatching(p, QRegularExpression("^BASED ON THE ")));
        QVERIFY(gauge(p)->isVisibleTo(p));
        QCOMPARE(gauge(p)->text(), h.state->results().spots[0].percent);
    }

    // ---- The answer

    void thePredictionLeadsWithItsBestSpot() {
        Home h = home();
        QWidget* p = h.page.get();
        h.state->placeRing(2, 1534.6, 947.1);
        const Results& r = h.state->results();
        QVERIFY(r.hasPrediction);
        QVERIFY(r.spots.size() >= 3);
        // its odds are a ring that has closed that far, and nothing else in the answer is as big
        RingGauge* ring = gauge(p);
        QVERIFY(shows(p, ring));
        QCOMPARE(ring->text(), r.spots[0].percent);
        QVERIFY(ring->width() >= 140 && ring->height() == ring->width());
        QLabel* place = label(p, r.spots[0].location);
        QVERIFY(shows(p, place));
        QVERIFY(place->font().pixelSize() >= 26);
        QVERIFY(shows(p, label(p, r.spots[0].offset)));
        QVERIFY(placeOf(p, place).left() > placeOf(p, ring).right());
        QVERIFY(placeOf(p, place).top() > placeOf(p, ring).top() && placeOf(p, place).bottom() < placeOf(p, ring).bottom());
        QVERIFY(QRegularExpression("^(\\d+ M [A-Z-]+ OF CENTER|RIGHT IN THE MIDDLE OF RING 2)$").match(r.spots[0].offset).hasMatch());
        // rank badges 1, 2 and 3
        QList<int> ranks;
        for (Badge* b : p->findChildren<Badge*>()) if (b->isVisibleTo(p)) {
            ranks << b->accessibleName().mid(5).toInt();
            // the first one stands before the best spot's name
            if (ranks.last() == 1) QVERIFY(std::abs(placeOf(p, b).center().y() - placeOf(p, place).center().y()) <= 3 && placeOf(p, b).right() < placeOf(p, place).left());
        }
        std::sort(ranks.begin(), ranks.end());
        QCOMPARE(ranks, QList<int>({1, 2, 3}));
        // the alternatives: "25% — LOCATION"
        for (int i = 1; i < 3; i++) {
            QCOMPARE(r.spots[i].line, r.spots[i].percent + QString::fromUtf8(" \u2014 ") + r.spots[i].location);
            QLabel* line = label(p, r.spots[i].line);
            QVERIFY2(shows(p, line), qPrintable(r.spots[i].line));
            QVERIFY(line->font().pixelSize() < place->font().pixelSize());
            QVERIFY(shows(p, label(p, r.spots[i].offset)));
        }
        QVERIFY(shows(p, label(p, r.explanation)));
        QVERIFY(r.explanation.contains("pull center"));
    }

    // What the ring and the badges show can also be heard
    void aScreenReaderHearsTheAnswerAsOneText() {
        Home h = home();
        h.state->placeRing(2, 1534.6, 947.1);
        const Results& r = h.state->results();
        QStringList names;
        for (QWidget* w : h.page->findChildren<QWidget*>()) names << w->accessibleName();
        const QString said = QStringLiteral("Spot 1: %1, %2, %3").arg(r.spots[0].percent, r.spots[0].location, r.spots[0].offset);
        QVERIFY2(!names.filter(said).isEmpty(), qPrintable(said));
        QVERIFY(names.filter(said).first().contains("Spot 3: "));
    }

    void theBasisAndTheAccuracyHeadingReadAsSpecified() {
        Home h = home();
        QWidget* p = h.page.get();
        h.state->placeRing(2, 1534.6, 947.1);
        QLabel* basis = labelMatching(p, QRegularExpression("^BASED ON THE [\\d,]+ RECORDED GAMES THAT ENDED WHERE THIS RING CAN STILL CLOSE, OUT OF 4,022 ON E-DISTRICT$"));
        QVERIFY(basis);
        QVERIFY(shows(p, label(p, "HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT")));
        h.state->setMap(1);
        h.state->setStage(3);
        QVERIFY(shows(p, label(p, "HOW OFTEN IT'S RIGHT FROM RING 2 ON OLYMPUS")));    // the example ring is a Ring 2
        h.state->placeRing(3, 900, 900);
        QVERIFY(shows(p, label(p, "HOW OFTEN IT'S RIGHT FROM RING 3 ON OLYMPUS")));
    }

    // No text is cut short, and nothing lies on anything else, in any window and whatever the page has to say
    void nothingIsCutOrCoveredAtAnySize() {
        for (const QSize& size : {QSize(760, 504), QSize(900, 700), QSize(1040, 700), QSize(1060, 800), QSize(1260, 570), QSize(1280, 664), QSize(1366, 640), QSize(1440, 884), QSize(1920, 976), QSize(2560, 1300)}) {
            Home h = home(size.boundedTo({1440, 884}));                      // Windows opens none bigger than the screen
            h.page->resize(size);
            const auto check = [&](const char* when) {
                for (int i = 0; i < 12; i++) QApplication::processEvents();      // a round for every layout in another one
                QCOMPARE(h.page->size(), size);
                const QString found = crowded::trouble(h.page.get());
                QVERIFY2(found.isEmpty(), qPrintable(QString("%1x%2, %3: %4").arg(size.width()).arg(size.height()).arg(QLatin1String(when), found)));
            };
            h.page->setHotkeyHints("In a match", {{"CTRL+SHIFT+F11", "Read the map off your screen"}, {"CTRL+SHIFT+F12", "Show or hide the overlay"}},
                                   "ALT+Z and ALT+Y could not be registered. Pick other hotkeys in Settings.");
            check("at the start");
            for (const char* map : {"WORLD'S EDGE", "OLYMPUS", "E-DISTRICT"}) {
                h.state->setMapByName(map);
                h.state->placeRing(2, 1534.6, 947.1);
                check(map);
            }
            h.page->setStatus("E-District, Ring 2 read off your screen. Ring Predictor's window hid part of the map: check the ring, then confirm.");
            check("with a message");
            h.state->setStage(3);
            h.state->placeRing(3, 400, 400);
            check("with rings that cannot be right");
        }
    }

    void theAlternativesStandBesideEachOtherWhereThereIsRoom() {
        const auto places = [](const Home& h) {
            QList<QPoint> out;
            for (int i : {1, 2}) out << label(h.page.get(), h.state->results().spots[i].line)->mapTo(h.page.get(), QPoint());
            return out;
        };
        Home wide = home({1440, 884});
        wide.state->placeRing(2, 1534.6, 947.1);
        QCOMPARE(places(wide)[0].y(), places(wide)[1].y());
        QVERIFY(places(wide)[0].x() + 150 < places(wide)[1].x());
        Home narrow = home({1060, 800});                                 // a column of 480 pixels, 160 of them the gauge's
        narrow.state->placeRing(2, 1534.6, 947.1);
        QCOMPARE(places(narrow)[0].x(), places(narrow)[1].x());
        QVERIFY(places(narrow)[0].y() + 30 < places(narrow)[1].y());
    }

    void theChartsShowTheSessionsNumbers() {
        Home h = home();
        QWidget* p = h.page.get();
        h.state->placeRing(2, 1534.6, 947.1);
        const Results& r = h.state->results();
        BarChart* chart = p->findChildren<BarChart*>().first();
        QVERIFY(chart->isVisibleTo(p));
        QCOMPARE(chart->rows(), int(r.histogram.size()));
        QVERIFY(chart->rows() >= 2);
        QCOMPARE(chart->rowText(0), r.histogram[0].label + ": " + r.histogram[0].percent);
        MeterList* meters = p->findChildren<MeterList*>().first();
        QVERIFY(meters->isVisibleTo(p));
        QCOMPARE(meters->count(), 3);
        QVERIFY(meters->accessibleName().contains("Spot 1: 60%"));
        // the third is what guessing the middle would get: the one to beat is not in the predictor's color
        const QImage drawn = meters->grab().toImage();
        const auto isRed = [&](int row) { const QColor c = drawn.pixelColor(meters->fillRect(row).center().toPoint()); return c.red() > 200 && c.green() < 60; };
        QVERIFY(isRed(0) && isRed(1) && !isRed(2));
        QVERIFY(shows(p, labelMatching(p, QRegularExpression("^Tested on 4,022 recorded games"))));
        // each on a card of its own, under its heading
        for (QWidget* w : {static_cast<QWidget*>(chart), static_cast<QWidget*>(meters)}) {
            Card* card = nullptr;
            for (QWidget* up = w->parentWidget(); up && !card; up = up->parentWidget()) card = qobject_cast<Card*>(up);
            QVERIFY(card);
            QCOMPARE(card->heading(), w == chart ? QString("ODDS BY LOCATION") : r.accuracyHeading);
        }
    }

    void aMapWithoutNumbersSaysSoInsteadOfGuessing() {
        DataSet bare;
        MapInfo m;
        m.name = "TEST RANGE";
        m.sizeMeters = 2000;
        m.ringRadii = {600, 300, 180, 90, 45};
        m.pullCenter = {1000, 1000};
        m.pullInner = 700; m.pullOuter = 900;
        m.viewCenter = {1000, 1000}; m.viewSpan = 2000;
        m.exampleRing = {900, 900};
        m.pois = {{"Firing Line", 600, 500, {}}};
        bare.maps = {m};
        bare.stats = {{"TEST RANGE", 2, "Firing Line", 0.0, 0}};
        Home h = home({1280, 744}, std::make_shared<const DataSet>(bare));
        QWidget* p = h.page.get();
        QVERIFY(shows(p, button(p, "TEST RANGE")));
        WarningPanel* warning = p->findChildren<WarningPanel*>().first();
        QVERIFY(warning->isVisibleTo(p));
        QVERIFY(warning->text().contains("PLACEHOLDERS"));
        QVERIFY(!gauge(p)->isVisibleTo(p));
        QVERIFY(shows(p, labelMatching(p, QRegularExpression("^N/A \\(PLACEHOLDER\\)"))));
        QVERIFY(!p->findChildren<MeterList*>().first()->isVisibleTo(p));
        // far from the pull center there is still something to say, but no figure to say it with
        h.state->placeRing(2, 1700, 1400);
        QVERIFY(shows(p, labelMatching(p, QRegularExpression("^By the pull rule alone, lean "))));
        QVERIFY(!gauge(p)->isVisibleTo(p));
    }

    // ---- Choosing

    void aMapButtonChoosesTheMap() {
        Home h = home();
        QWidget* p = h.page.get();
        button(p, "STORM POINT")->click();
        QCOMPARE(h.state->mapName(), QString("STORM POINT"));
        QVERIFY(button(p, "STORM POINT")->isChecked());
        QVERIFY(!button(p, "E-DISTRICT")->isChecked());
        button(p, "STORM POINT")->click();                               // pressing the chosen one again changes nothing
        QVERIFY(button(p, "STORM POINT")->isChecked());
        QCOMPARE(h.state->mapName(), QString("STORM POINT"));
        h.state->setMap(2);                                              // and the buttons follow the session
        QVERIFY(button(p, "BROKEN MOON")->isChecked());
        QVERIFY(!button(p, "STORM POINT")->isChecked());
    }

    void aRingCardChoosesTheRing() {
        Home h = home();
        QWidget* p = h.page.get();
        h.state->placeRing(2, 1000, 1000);
        button(p, "RING 3")->click();
        QCOMPARE(h.state->stage(), 3);
        QVERIFY(button(p, "RING 3")->isChecked());
        QVERIFY(!button(p, "RING 2")->isChecked());
        QVERIFY(shows(p, label(p, "TAP INSIDE RING 2 TO PLACE RING 3.")));
        button(p, "RING 3")->click();
        QVERIFY(button(p, "RING 3")->isChecked());
        QCOMPARE(h.state->stage(), 3);
    }

    void theRingCardsSayWhatIsOnTheMap() {
        Home h = home();
        QWidget* p = h.page.get();
        RingCard* two = qobject_cast<RingCard*>(button(p, "RING 2"));
        RingCard* three = qobject_cast<RingCard*>(button(p, "RING 3"));
        QVERIFY(two && three);
        QCOMPARE(two->caption(), QString("Right 60% of the time"));
        QVERIFY(!two->isPlaced());
        h.state->placeRing(2, 1000, 1000);
        QVERIFY(two->isPlaced());
        QVERIFY(two->caption().startsWith("Placed "));
        QVERIFY(!three->isPlaced());
    }

    // ---- The map's buttons

    void zoomInBringsTheRingCloseAndTurnsIntoZoomOut() {
        Home h = home();
        QWidget* p = h.page.get();
        QAbstractButton* zoom = button(p, "ZOOM IN");
        QVERIFY(zoom->parentWidget() == h.map());                        // it lies on the map
        zoom->click();
        QVERIFY(h.map()->isZoomedIn());
        QCOMPARE(zoom->text(), QString("ZOOM OUT"));
        QVERIFY(shows(p, label(p, "DRAG UNTIL THE CIRCLE MATCHES YOUR RING 2.")));
        zoom->click();
        QVERIFY(!h.map()->isZoomedIn());
        QCOMPARE(zoom->text(), QString("ZOOM IN"));
        QVERIFY(shows(p, label(p, "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST.")));
    }

    void zoomInGoesAwayWhenThereIsNoRingToZoomOn() {
        Home h = home();
        QWidget* p = h.page.get();
        h.state->placeRing(2, 1000, 1000);
        h.state->setStage(3);                                            // Ring 3 is not on the map yet
        QVERIFY(!button(p, "ZOOM IN")->isVisibleTo(p));
        h.state->placeRing(3, 1010, 1010);
        QVERIFY(shows(p, button(p, "ZOOM IN")));
        QTest::mouseClick(h.map(), Qt::LeftButton, Qt::NoModifier, h.map()->rect().center());
        QVERIFY(shows(p, button(p, "ZOOM OUT")));                        // a ring tapped into place shows close up
    }

    void undoShowsOnceThereIsAStepToTakeBack() {
        Home h = home();
        QWidget* p = h.page.get();
        QAbstractButton* undo = button(p, "UNDO");
        QVERIFY(undo && !undo->isVisibleTo(p));
        QTest::mouseClick(h.map(), Qt::LeftButton, Qt::NoModifier, QPoint(h.map()->width() / 3, h.map()->height() / 2));
        QVERIFY(h.state->hasPlacedRings());
        QVERIFY(undo->isVisibleTo(p));
        undo->click();
        QVERIFY(!h.state->hasPlacedRings());
        QVERIFY(!undo->isVisibleTo(p));
    }

    void theMapsButtonsStayClearOfItsLettering() {
        Home h = home();
        QAbstractButton* zoom = button(h.page.get(), "ZOOM IN");
        const QRect at = zoom->geometry();
        QVERIFY(at.left() >= 12 && at.bottom() <= h.map()->height() - 12);
        QVERIFY(at.top() > h.map()->height() / 2);                       // in a bottom corner
    }

    void noPlaceNameIsWrittenUnderTheMapsButtons() {
        int inTheWay = 0;
        for (int i = 0; i < int(data_->maps.size()); i++) {
            Home h = home({1440, 884});
            h.map()->setPicturesShown(false);
            h.state->setMap(i);
            h.state->placeRing(2, 1000, 1000);                           // for UNDO in the other corner
            h.map()->setZoomedIn(false);
            const QList<QRect> places{button(h.page.get(), "ZOOM IN")->geometry(), button(h.page.get(), "UNDO")->geometry()};
            const auto map = [&] {                                       // without the buttons that lie on it
                QImage out(h.map()->size(), QImage::Format_RGB32);
                h.map()->render(&out, QPoint(), QRegion(), QWidget::DrawWindowBackground);
                return out;
            };
            const QImage page = map();
            h.map()->setCoveredAreas({QRectF(h.map()->rect())});
            const QImage noNames = map();
            h.map()->setCoveredAreas({});
            const QImage allNames = map();
            for (const QRect& at : places) {
                QVERIFY2(page.copy(at) == noNames.copy(at), qPrintable(h.state->mapName()));
                inTheWay += allNames.copy(at) != noNames.copy(at);
            }
        }
        QVERIFY(inTheWay > 0);                                           // there are names that would stand there
    }

    // In the one column the wheel is for the page, and the map lies in its way
    void theWheelZoomsTheMapOnlyWhereThePageDoesNotScroll() {
        for (const QSize size : {QSize(1440, 884), QSize(760, 900)}) {
            Home h = home(size);
            h.state->placeRing(2, 1000, 1000);
            h.map()->setZoomedIn(false);
            const QPointF middle(h.map()->rect().center());
            for (int turn : {120, -120}) {
                QWheelEvent wheel(middle, h.map()->mapToGlobal(middle), QPoint(), QPoint(0, turn), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QApplication::sendEvent(h.map(), &wheel);
                QCOMPARE(h.map()->isZoomedIn(), h.page->isWide() && turn > 0);
                QCOMPARE(wheel.isAccepted(), h.page->isWide());          // what the map leaves alone, Qt gives to the page
            }
        }
    }

    void newGameClearsTheRings() {
        Home h = home();
        QWidget* p = h.page.get();
        QAbstractButton* fresh = button(p, "NEW GAME");
        h.state->placeRing(2, 1000, 1000);
        h.state->setStage(3);
        h.state->placeRing(3, 1010, 1010);
        QVERIFY(fresh->isEnabled());
        fresh->click();
        QVERIFY(!h.state->hasPlacedRings());
        QCOMPARE(h.state->stage(), 2);
        QVERIFY(button(p, "RING 2")->isChecked());
        QVERIFY(!fresh->isEnabled());
        QVERIFY(shows(p, label(p, "TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST.")));
    }

    // ---- The two big buttons

    void uploadScreenshotAsksForAPicture() {
        Home h = home();
        QSignalSpy asked(h.page.get(), &HomePage::uploadRequested);
        button(h.page.get(), "UPLOAD SCREENSHOT")->click();
        QCOMPARE(asked.count(), 1);
        h.page->setBusy(true);                                           // while a screenshot is being read
        QVERIFY(!button(h.page.get(), "UPLOAD SCREENSHOT")->isEnabled());
        h.page->setBusy(false);
        QVERIFY(button(h.page.get(), "UPLOAD SCREENSHOT")->isEnabled());
    }

    void tapTheMapHandsTheKeyboardToTheMap() {
        Home h = home();
        h.page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(h.page.get()));
        QVERIFY(!h.map()->hasFocus());
        button(h.page.get(), "TAP THE MAP")->click();
        QVERIFY(h.map()->hasFocus());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Right);     // and an arrow key moves the ring into place
        QVERIFY(h.state->hasPlacedRings());
    }

    void theStatusLineSpeaksOnlyWhenThereIsSomethingToSay() {
        Home h = home();
        QWidget* p = h.page.get();
        QCOMPARE(h.page->status(), QString());
        const QString none = QString::fromUtf8("No map detected \u2014 open the map and try again.");
        QVERIFY(!label(p, none));
        h.page->setStatus(none, true);
        QVERIFY(shows(p, label(p, none)));
        QCOMPARE(h.page->status(), none);
        h.page->setStatus(QString());
        QVERIFY(!shows(p, label(p, none)));
    }

    void aCardCanBePutOnThePageTakenOffAndPutBack() {
        Home h = home();
        QLabel* card = new QLabel("CHECK THIS");
        card->hide();                                                // as it is before there is anything to ask
        h.page->setConfirmCard(card);
        QApplication::processEvents();
        QVERIFY(card->isVisible());
        QVERIFY(h.page->isAncestorOf(card));
        h.page->setConfirmCard(card);                                // again: nothing changes
        QVERIFY(card->isVisible());
        h.page->setConfirmCard(nullptr);
        QVERIFY(!card->isVisible());
        QVERIFY(!h.page->isAncestorOf(card));                        // the page gave it back
        h.page->setConfirmCard(card);
        QApplication::processEvents();
        QVERIFY(card->isVisible());
        h.page->setConfirmCard(nullptr);
        delete card;
    }

    void aNewCardIsBroughtIntoView() {
        for (const QSize size : {QSize(760, 640), QSize(1400, 600)}) {   // in the one column, and in the answer's
            Home h = home(size);
            QWidget* p = h.page.get();
            QScrollBar* bar = nullptr;
            for (QScrollArea* area : p->findChildren<QScrollArea*>()) if (area->isVisible()) bar = area->verticalScrollBar();
            for (int i = 0; i < 12; i++) QApplication::processEvents();
            QVERIFY(bar && bar->maximum() > 0);
            bar->setValue(bar->maximum());
            QLabel card("CHECK THIS");
            card.setFixedHeight(60);
            h.page->setConfirmCard(&card);
            for (int i = 0; i < 12; i++) QApplication::processEvents();
            QVERIFY2(p->rect().contains(placeOf(p, &card)), qPrintable(QString("%1 wide: %2 to %3").arg(size.width()).arg(placeOf(p, &card).top()).arg(placeOf(p, &card).bottom())));
            // an answered one takes nobody away from what they read
            bar->setValue(bar->maximum());
            h.page->setConfirmCard(nullptr);
            QVERIFY(bar->value() > 0);
        }
    }

    void theHotkeysAreShownAsKeys() {
        Home h = home();
        QWidget* p = h.page.get();
        h.page->setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
        KeyHints* keys = p->findChildren<KeyHints*>().value(0);
        QVERIFY(shows(p, keys));
        QCOMPARE(keys->count(), 2);
        QVERIFY(keys->accessibleName().contains("ALT+Z: Read the map off your screen"));
        h.page->setHotkeyHints(QString(), {});
        QVERIFY(!shows(p, keys));
    }

    // A hotkey the system refused is a problem, and it is said apart from what happened to a screenshot
    void aRefusedHotkeyIsAProblemOfItsOwn() {
        Home h = home();
        QWidget* p = h.page.get();
        const QString refused = "ALT+Z could not be registered. Pick another hotkey in Settings.";
        h.page->setHotkeyHints("In a match", {{"ALT+Y", "Show or hide the overlay"}}, refused);
        h.page->setStatus("Reading your screen...");
        QVERIFY(shows(p, label(p, refused)));
        QVERIFY(shows(p, label(p, "Reading your screen...")));
        for (Notice* n : p->findChildren<Notice*>()) QCOMPARE(n->isProblem(), n->text() == refused);
        h.page->setStatus(QString());
        QVERIFY(shows(p, label(p, refused)));
        h.page->setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
        QVERIFY(!shows(p, label(p, refused)));
    }

    // ---- Layout

    void aWideWindowPutsTheMapBesideTheAnswer() {
        Home h = home({1440, 860});
        QWidget* p = h.page.get();
        QVERIFY(h.page->isWide());
        const QRect map(h.map()->mapTo(p, QPoint()), h.map()->size());
        QCOMPARE(map.width(), map.height());
        QVERIFY(map.width() >= 520);
        QVERIFY(map.bottom() < p->height());                             // all of the map shows without scrolling
        for (QWidget* w : {static_cast<QWidget*>(button(p, "RING 2")), static_cast<QWidget*>(gauge(p)), static_cast<QWidget*>(p->findChildren<BarChart*>().first())})
            QVERIFY(placeOf(p, w).left() > map.right());
        QAbstractButton* fresh = button(p, "NEW GAME");
        QVERIFY(fresh->mapTo(p, QPoint()).y() + fresh->height() <= p->height());
        QVERIFY(fresh->mapTo(p, QPoint()).x() + fresh->width() <= map.right() + 1);
    }

    // The headline and the two ways in lie across the top, over the map and the answer
    void aTallWindowHasTheIntroductionAcrossTheTop() {
        Home h = home({1440, 884});
        QWidget* p = h.page.get();
        h.page->setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
        QCoreApplication::processEvents();
        QVERIFY(h.page->isWide());
        const QRect headline = placeOf(p, label(p, "CALL THE LAST RING BEFORE IT CLOSES")), upload = placeOf(p, button(p, "UPLOAD SCREENSHOT")), tap = placeOf(p, button(p, "TAP THE MAP"));
        const QRect map = placeOf(p, h.map()), names = placeOf(p, button(p, "E-DISTRICT")), card = placeOf(p, button(p, "RING 2")), last = placeOf(p, button(p, "RING 4"));
        QVERIFY(headline.bottom() < names.top() && upload.bottom() < names.top());
        QVERIFY(upload.left() > headline.left() + QFontMetrics(label(p, "CALL THE LAST RING BEFORE IT CLOSES")->font()).horizontalAdvance("CALL THE LAST RING BEFORE IT CLOSES"));
        QVERIFY(std::abs(upload.center().y() - headline.center().y()) <= 6);
        // what stands under one another ends on the same line
        QCOMPARE(headline.left(), map.left());
        QCOMPARE(tap.right(), last.right());
        QCOMPARE(card.top(), names.top());
        QVERIFY(map.width() >= 520);
    }
    // Other hotkeys take more or less room beside the headline, and nobody has to resize the window for that
    void otherHotkeysFindTheirRoomAtOnce() {
        const QList<KeyHint> hints{{"CTRL+SHIFT+F11", "Read the map off your screen"}, {"CTRL+SHIFT+F12", "Show or hide the overlay"}};
        int moved = 0;
        for (int wide = 1040; wide <= 1480; wide += 40) {
            Home h = home({wide, 884});
            QWidget* p = h.page.get();
            const auto places = [&] {
                for (int i = 0; i < 12; i++) QApplication::processEvents();
                QList<QRect> out;
                for (QWidget* w : {static_cast<QWidget*>(label(p, "CALL THE LAST RING BEFORE IT CLOSES")), static_cast<QWidget*>(button(p, "UPLOAD SCREENSHOT")),
                                   static_cast<QWidget*>(h.map()), static_cast<QWidget*>(button(p, "RING 2"))}) out << placeOf(p, w);
                return out;
            };
            const QList<QRect> before = places();
            h.page->setHotkeyHints("In a match", hints);
            const QList<QRect> with = places();
            p->resize(wide + 1, 884);
            places();
            p->resize(wide, 884);
            QVERIFY2(places() == with, qPrintable(QString("%1 wide").arg(wide)));
            moved += with[0].size() != before[0].size() || with[2] != before[2];
        }
        QVERIFY(moved > 0);
    }
    // Where that would leave the map small, the introduction makes way and tops the answer's column
    void aLowWindowKeepsTheMapBig() {
        Home h = home({1400, 720});
        QWidget* p = h.page.get();
        QVERIFY(h.page->isWide());
        const QRect map = placeOf(p, h.map());
        QVERIFY2(map.width() >= 480, qPrintable(QString::number(map.width())));
        QVERIFY(placeOf(p, label(p, "CALL THE LAST RING BEFORE IT CLOSES")).left() > map.right());
        QVERIFY(placeOf(p, button(p, "UPLOAD SCREENSHOT")).bottom() < placeOf(p, button(p, "RING 2")).top());
    }
    // A laptop at 1920 by 1080 with Windows' scaling at 150 % has 1280 by 672 to give, less the taskbar
    void aLaptopScreenShowsTheMapAndTheAnswerTogether() {
        for (const QSize& size : {QSize(1260, 570), QSize(1280, 585)}) {  // as the window opens there, and over the whole screen
            Home h = home(size);
            QWidget* p = h.page.get();
            h.page->setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
            h.state->placeRing(2, 1000, 1000);
            for (int i = 0; i < 12; i++) QApplication::processEvents();
            QCOMPARE(p->size(), size);
            QVERIFY(h.page->isWide());
            for (QWidget* w : {static_cast<QWidget*>(h.map()), static_cast<QWidget*>(button(p, "NEW GAME")), static_cast<QWidget*>(gauge(p))})
                QVERIFY2(p->rect().contains(placeOf(p, w)), qPrintable(QString("%1 at %2x%3").arg(w->metaObject()->className()).arg(size.width()).arg(size.height())));
        }
    }
    // The window as the program opens it on an ordinary monitor
    void theWholePageFitsTheWindowItOpensWith() {
        for (int i = 0; i < int(data_->maps.size()); i++) {
            Home h = home({1440, 884});
            QWidget* p = h.page.get();
            h.page->setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
            h.state->setMap(i);
            QCoreApplication::processEvents();
            QVERIFY(h.state->results().hasPrediction);
            for (QScrollArea* area : p->findChildren<QScrollArea*>())
                if (area->isVisible()) QVERIFY2(area->verticalScrollBar()->maximum() == 0, qPrintable(QString("%1: %2 px too tall").arg(h.state->mapName()).arg(area->verticalScrollBar()->maximum())));
        }
    }

    void aNarrowWindowStacksEverythingInReadingOrder() {
        Home h = home({760, 900});
        QWidget* p = h.page.get();
        QVERIFY(!h.page->isWide());
        const auto top = [&](QWidget* w) { return w->mapTo(p, QPoint()).y(); };
        QVERIFY(top(label(p, "CALL THE LAST RING BEFORE IT CLOSES")) < top(button(p, "UPLOAD SCREENSHOT")));
        QVERIFY(top(button(p, "UPLOAD SCREENSHOT")) < top(button(p, "RING 2")));
        QVERIFY(top(button(p, "RING 2")) < top(button(p, "E-DISTRICT")));
        QVERIFY(top(button(p, "E-DISTRICT")) < top(h.map()));
        QVERIFY(top(h.map()) < top(label(p, "HALF OF GAMES END HERE")));
        QVERIFY(top(label(p, "HALF OF GAMES END HERE")) < top(button(p, "NEW GAME")));
        QVERIFY(top(button(p, "NEW GAME")) < top(gauge(p)));
        QVERIFY(top(gauge(p)) < top(label(p, "HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT")));
        QCOMPARE(h.map()->width(), h.map()->height());
        QVERIFY(h.map()->width() <= 760);
    }

    void theLayoutFollowsTheWindow() {
        Home h = home({1440, 860});
        h.state->placeRing(2, 1000, 1000);
        h.page->resize(760, 900);
        QCoreApplication::processEvents();
        QVERIFY(!h.page->isWide());
        QVERIFY(shows(h.page.get(), button(h.page.get(), "NEW GAME")));
        h.page->resize(1440, 860);
        QCoreApplication::processEvents();
        QVERIFY(h.page->isWide());
        QVERIFY(h.state->ring(2).has_value());                           // nothing of the session is lost on the way
        QVERIFY(shows(h.page.get(), button(h.page.get(), "UPLOAD SCREENSHOT")));
    }
    // Whatever moves to another place is there in the next picture of the page, not in the one after it
    void nothingBlinksWhenTheLayoutChanges() {
        Home h = home({1440, 884});
        QWidget* p = h.page.get();
        for (const QSize size : {QSize(1400, 720), QSize(1440, 884), QSize(760, 900), QSize(1400, 720), QSize(760, 900), QSize(1440, 884)}) {
            h.page->resize(size);
            QCOMPARE(p->size(), size);
            for (const char* text : {"UPLOAD SCREENSHOT", "RING 2", "E-DISTRICT", "NEW GAME"})
                QVERIFY2(button(p, text)->isVisible(), qPrintable(QString("%1 at %2x%3").arg(text).arg(size.width()).arg(size.height())));
            QVERIFY(gauge(p)->isVisible() && h.map()->isVisible() && label(p, "CALL THE LAST RING BEFORE IT CLOSES")->isVisible());
            QCoreApplication::processEvents();
        }
    }
    // Moved to the other layout, what is being said stays on the page and what is hidden stays hidden
    void aMessageOutlivesAChangeOfTheLayout() {
        Home h = home({1440, 884});
        QWidget* p = h.page.get();
        const QString none = QString::fromUtf8("No map detected \u2014 open the map and try again.");
        h.page->setStatus(none, true);
        h.state->placeRing(2, 1000, 1000);
        h.state->placeRing(3, 1600, 1000);
        WarningPanel* warning = p->findChildren<WarningPanel*>().first();
        for (const QSize size : {QSize(760, 900), QSize(1400, 720), QSize(1440, 884)}) {
            h.page->resize(size);
            QCoreApplication::processEvents();
            QCOMPARE(p->size(), size);
            QVERIFY(label(p, none)->isVisible());
            QVERIFY(warning->isVisible());
        }
        h.page->setStatus(QString());
        h.state->undo();
        for (const QSize size : {QSize(760, 900), QSize(1400, 720), QSize(1440, 884)}) {
            h.page->resize(size);
            QCoreApplication::processEvents();
            QCOMPARE(p->size(), size);
            QVERIFY(!warning->isVisible());
            for (Notice* n : p->findChildren<Notice*>()) QVERIFY(!n->isVisible());
        }
    }

    // ---- Color

    void nothingOnThePageIsYellow() {
        for (const QSize size : {QSize(1440, 860), QSize(760, 1900)}) {
            Home h = home(size);
            h.map()->setPicturesShown(false);                            // the game's own map art is not ours to recolor
            h.state->placeRing(2, 1534.6, 947.1);
            const QImage shot = h.page->grab().toImage();
            int yellow = 0, red = 0;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
                const QColor c = shot.pixelColor(x, y);
                yellow += Theme::isYellow(c);
                red += c.red() > 200 && c.green() < 60 && c.blue() < 60;
            }
            QCOMPARE(yellow, 0);
            QVERIFY(red > 5000);                                         // and red is the accent
        }
    }
};

QTEST_MAIN(TestHome)
#include "tst_home.moc"
