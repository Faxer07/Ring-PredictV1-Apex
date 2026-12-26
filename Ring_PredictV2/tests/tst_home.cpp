// The Home page: its exact wording, what it opens on, and what its controls do to the session.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QRegularExpression>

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
        h.page = std::make_unique<HomePage>(h.state.get(), h.pictures.get());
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
        QVERIFY(!labelMatching(p, QRegularExpression("^\\d+%$")));
        QCOMPARE(h.page->findChildren<BarChart*>().first()->isVisibleTo(p), false);
        // moved back inside, the odds return
        h.state->placeRing(3, 1040, 1010);
        QVERIFY(!warning->isVisibleTo(p));
        QVERIFY(labelMatching(p, QRegularExpression("^BASED ON THE ")));
        QVERIFY(labelMatching(p, QRegularExpression("^\\d+%$")));
    }

    // ---- The answer

    void thePredictionLeadsWithItsBestSpot() {
        Home h = home();
        QWidget* p = h.page.get();
        h.state->placeRing(2, 1534.6, 947.1);
        const Results& r = h.state->results();
        QVERIFY(r.hasPrediction);
        QVERIFY(r.spots.size() >= 3);
        QLabel* figure = label(p, r.spots[0].percent);
        QVERIFY(shows(p, figure));
        QVERIFY2(figure->font().pixelSize() >= 72, "the best spot's figure is the biggest thing on the page");
        QVERIFY(shows(p, label(p, r.spots[0].location)));
        QVERIFY(shows(p, label(p, r.spots[0].offset)));
        QVERIFY(QRegularExpression("^(\\d+ M [A-Z-]+ OF CENTER|RIGHT IN THE MIDDLE OF RING 2)$").match(r.spots[0].offset).hasMatch());
        // rank badges 1, 2 and 3
        QList<int> ranks;
        for (Badge* b : p->findChildren<Badge*>()) if (b->isVisibleTo(p)) ranks << b->accessibleName().mid(5).toInt();
        std::sort(ranks.begin(), ranks.end());
        QCOMPARE(ranks, QList<int>({1, 2, 3}));
        // the alternatives: "25% — LOCATION"
        for (int i = 1; i < 3; i++) {
            QCOMPARE(r.spots[i].line, r.spots[i].percent + QString::fromUtf8(" \u2014 ") + r.spots[i].location);
            QLabel* line = label(p, r.spots[i].line);
            QVERIFY2(shows(p, line), qPrintable(r.spots[i].line));
            QVERIFY(line->font().pixelSize() < figure->font().pixelSize());
        }
        QVERIFY(shows(p, label(p, r.explanation)));
        QVERIFY(r.explanation.contains("PULL CENTER"));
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
        MeterRow* meters = p->findChildren<MeterRow*>().first();
        QVERIFY(meters->isVisibleTo(p));
        QCOMPARE(meters->count(), 3);
        QVERIFY(meters->accessibleName().contains("SPOT 1: 60%"));
        QVERIFY(shows(p, labelMatching(p, QRegularExpression("^TESTED ON 4,022 RECORDED GAMES"))));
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
        QVERIFY(!labelMatching(p, QRegularExpression("^\\d+%$")));
        QVERIFY(shows(p, labelMatching(p, QRegularExpression("^N/A \\(PLACEHOLDER\\)"))));
        QVERIFY(!p->findChildren<MeterRow*>().first()->isVisibleTo(p));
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
        QCOMPARE(two->caption(), QString("SPOT 1 IS RIGHT 60% OF THE TIME, TO WITHIN 100 M"));
        QVERIFY(!two->isPlaced());
        h.state->placeRing(2, 1000, 1000);
        QVERIFY(two->isPlaced());
        QVERIFY(two->caption().startsWith("PLACED "));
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
    void theHintNamesTheHotkeys() {
        Home h = home();
        QWidget* p = h.page.get();
        h.page->setHotkeyHint("IN A MATCH, PRESS ALT+Z TO READ THE MAP OFF YOUR SCREEN AND ALT+Y TO SHOW OR HIDE THE OVERLAY.");
        QVERIFY(shows(p, label(p, "IN A MATCH, PRESS ALT+Z TO READ THE MAP OFF YOUR SCREEN AND ALT+Y TO SHOW OR HIDE THE OVERLAY.")));
        h.page->setHotkeyHint(QString());
        QVERIFY(!labelMatching(p, QRegularExpression("ALT\\+Z")));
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
        QLabel* headline = label(p, "CALL THE LAST RING BEFORE IT CLOSES");
        QVERIFY(headline->mapTo(p, QPoint()).x() > map.right());
        QAbstractButton* fresh = button(p, "NEW GAME");
        QVERIFY(fresh->mapTo(p, QPoint()).y() + fresh->height() <= p->height());
        QVERIFY(fresh->mapTo(p, QPoint()).x() + fresh->width() <= map.right() + 1);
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
        QVERIFY(top(button(p, "NEW GAME")) < top(label(p, "HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT")));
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
