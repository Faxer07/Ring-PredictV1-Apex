// The Maps page (five cards that open to a list of locations) and the page for one location.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QCursor>
#include <QLabel>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>

#include "GameState.h"
#include "MapPictures.h"
#include "MapRenderer.h"
#include "MapsPage.h"
#include "PoiCopy.h"
#include "PoiDetailPage.h"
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
template <typename T> QList<T*> shown(QWidget* root) {
    QList<T*> out;
    for (T* w : root->findChildren<T*>()) if (w->isVisible()) out << w;
    return out;
}
QStringList labelTexts(QWidget* root) {
    QStringList out;
    for (QLabel* l : shown<QLabel>(root)) out << l->text();
    return out;
}
int top(QWidget* w) { return w->mapTo(w->window(), QPoint()).y(); }
int left(QWidget* w) { return w->mapTo(w->window(), QPoint()).x(); }
int yellow(const QImage& image) {
    int n = 0;
    for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) n += Theme::isYellow(image.pixelColor(x, y));
    return n;
}
bool reddish(const QColor& c) { return c.red() > 200 && c.green() < 110 && c.blue() < 110; }
} // namespace

class TestMaps : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;
    MapPictures pictures_;

    // E-DISTRICT with one location that has no point and no statistics yet, and a map nobody has recorded games for
    std::shared_ptr<const DataSet> withPlaceholders() const {
        DataSet d = *data_;
        d.maps[0].pois.push_back({"Unknown Yet", 0, 0, {}});
        d.stats.push_back({"E-DISTRICT", 2, "Unknown Yet", 0, 0});
        MapInfo extra = d.maps[1];
        extra.name = "NEW MAP";
        extra.pois = {{"First Stop", 600, 600, {}}};
        extra.accuracy.clear();
        d.maps.push_back(extra);
        return std::make_shared<const DataSet>(d);
    }

    std::unique_ptr<MapsPage> maps(QSize size = {1200, 800}, std::shared_ptr<const DataSet> data = nullptr) {
        auto page = std::make_unique<MapsPage>(data ? data : data_, &pictures_);
        page->resize(size);
        page->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(page.get())); }();
        return page;
    }
    std::unique_ptr<PoiDetailPage> detail(const QString& map, const QString& poi, QSize size = {1360, 800}, std::shared_ptr<const DataSet> data = nullptr) {
        auto page = std::make_unique<PoiDetailPage>(data ? data : data_, &pictures_);
        page->map()->setAnimated(false);
        page->resize(size);
        page->showPoi(map, poi);
        page->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(page.get())); }();
        QApplication::processEvents();
        return page;
    }

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
    }

    // ---- Maps page

    void fiveMapsAreCardsWithUppercaseNames() {
        auto page = maps();
        const QStringList names{"E-DISTRICT", "OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"};
        QCOMPARE(int(page->cards().size()), 5);
        int above = -1;
        for (int i = 0; i < 5; i++) {
            MapCard* card = page->cards()[i];
            QCOMPARE(card->mapName(), names[i]);
            QVERIFY(card->isVisible());
            QCOMPARE(card->header()->text(), names[i]);                  // the name and the expand control are one button
            QVERIFY(top(card) > above);
            above = top(card);
            QVERIFY(!card->isExpanded());
            for (PoiRow* row : card->rows()) QVERIFY(!row->isVisible());
        }
        QVERIFY(page->card("OLYMPUS") == page->cards()[1]);
        QVERIFY(!page->card("KINGS CANYON"));
    }

    void expandingACardListsItsLocationsInNormalCase() {
        auto page = maps();
        MapCard* card = page->card("E-DISTRICT");
        QVERIFY(card->header()->accessibleName().contains("20 locations"));
        QVERIFY(card->header()->accessibleName().contains("Closed"));
        QTest::mouseClick(card->header(), Qt::LeftButton);
        QVERIFY(card->isExpanded());
        QVERIFY(card->header()->accessibleName().contains("Open"));
        QCOMPARE(int(card->rows().size()), int(data_->maps[0].pois.size()));
        QStringList names;
        for (PoiRow* row : card->rows()) { QVERIFY(row->isVisible()); names << row->text(); }
        QVERIFY(names.contains("Resort"));
        QVERIFY(names.contains("City Hall"));
        QVERIFY(names.contains("Energy Bank"));
        QStringList sorted = names;
        sorted.sort(Qt::CaseInsensitive);
        QCOMPARE(names, sorted);                                         // in alphabetical order, to look one up
        QVERIFY(!page->card("OLYMPUS")->isExpanded());                   // the others stay as they were
        QTest::mouseClick(card->header(), Qt::LeftButton);
        QVERIFY(!card->isExpanded());
        QVERIFY(!card->rows()[0]->isVisible());
    }

    void theKeyboardOpensACardAndPicksALocation() {
        auto page = maps();
        MapCard* card = page->card("OLYMPUS");
        QVERIFY(card->header()->focusPolicy() & Qt::TabFocus);
        card->header()->setFocus(Qt::TabFocusReason);
        QTest::keyClick(card->header(), Qt::Key_Return);
        QVERIFY(card->isExpanded());
        QSignalSpy chosen(page.get(), &MapsPage::poiChosen);
        PoiRow* row = card->rows()[0];
        QVERIFY(row->focusPolicy() & Qt::TabFocus);
        QTest::keyClick(row, Qt::Key_Return);
        QCOMPARE(chosen.count(), 1);
        QTest::keyClick(card->header(), Qt::Key_Space);
        QVERIFY(!card->isExpanded());
    }

    void choosingALocationSaysWhichOneOnWhichMap() {
        auto page = maps();
        page->card("E-DISTRICT")->setExpanded(true);
        QSignalSpy chosen(page.get(), &MapsPage::poiChosen);
        PoiRow* row = withText<PoiRow>(page->card("E-DISTRICT"), "City Hall");
        QVERIFY(row);
        QTest::mouseClick(row, Qt::LeftButton);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen[0][0].toString(), QString("E-DISTRICT"));
        QCOMPARE(chosen[0][1].toString(), QString("City Hall"));
    }

    void aRowShowsHowOftenGamesEndThere() {
        auto page = maps();
        MapCard* card = page->card("E-DISTRICT");
        card->setExpanded(true);
        QApplication::processEvents();
        PoiRow* most = withText<PoiRow>(card, "Energy Bank");            // the most frequent ending on the map
        PoiRow* less = withText<PoiRow>(card, "Resort");
        QCOMPARE(most->figure(), shareText(data_->stat("E-DISTRICT", 2, "Energy Bank")->probability));
        QVERIFY(most->accessibleName().contains(most->figure()));
        QVERIFY(most->barRect().width() > 60);
        QVERIFY(std::abs(most->barRect().width() - most->trackRect().width()) < 1.5);    // the longest bar fills its track
        const double ratio = data_->stat("E-DISTRICT", 2, "Resort")->probability / data_->stat("E-DISTRICT", 2, "Energy Bank")->probability;
        QVERIFY(std::abs(less->barRect().width() / most->barRect().width() - ratio) < .03);
        const QImage shot = most->grab().toImage();
        QVERIFY(reddish(shot.pixelColor(most->barRect().center().toPoint())));
    }

    void locationsRunDownTheColumnsOfAWideCard() {
        auto page = maps({1300, 900});
        MapCard* card = page->card("E-DISTRICT");
        card->setExpanded(true);
        QApplication::processEvents();
        const QList<PoiRow*> rows = card->rows();
        QCOMPARE(left(rows[1]), left(rows[0]));
        QVERIFY(top(rows[1]) > top(rows[0]));
        QVERIFY(left(rows.last()) > left(rows[0]) + 200);                // more than one column
        QVERIFY(rows[0]->width() >= 240);
        for (PoiRow* row : rows) QVERIFY(left(row) + row->width() <= page->width());
    }

    void aLocationThatWasNotMeasuredIsLabelledAsAPlaceholder() {
        auto page = maps({1200, 800}, withPlaceholders());
        QCOMPARE(int(page->cards().size()), 6);
        MapCard* card = page->card("E-DISTRICT");
        card->setExpanded(true);
        PoiRow* row = withText<PoiRow>(card, "Unknown Yet");
        QVERIFY(row);
        QCOMPARE(row->figure(), QString("N/A (PLACEHOLDER)"));
        QVERIFY(row->barRect().isEmpty());
        QVERIFY(page->card("NEW MAP")->header()->accessibleName().contains("1 location"));
    }

    void newDataRebuildsTheCardsAndKeepsOpenOnesOpen() {
        auto page = maps();
        page->card("OLYMPUS")->setExpanded(true);
        page->setData(withPlaceholders());
        QCOMPARE(int(page->cards().size()), 6);
        QVERIFY(page->card("OLYMPUS")->isExpanded());
        QVERIFY(!page->card("E-DISTRICT")->isExpanded());
        QVERIFY(withText<PoiRow>(page->card("E-DISTRICT"), "Unknown Yet"));
        QSignalSpy chosen(page.get(), &MapsPage::poiChosen);            // the new cards are wired like the first ones
        QTest::mouseClick(page->card("OLYMPUS")->rows()[0], Qt::LeftButton);
        QCOMPARE(chosen.count(), 1);
    }

    void newDataLeavesThePageAndTheKeyboardWhereTheyWere() {
        auto page = maps({1000, 500});
        page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(page.get()));
        QTest::mouseClick(page->card("OLYMPUS")->header(), Qt::LeftButton);                   // open, and with the keyboard
        QScrollBar* bar = page->findChild<QScrollArea*>()->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 200);
        bar->setValue(80);
        page->setData(withPlaceholders());                                                    // the file was edited while the page shows
        QTest::qWait(50);
        QCOMPARE(bar->value(), 80);
        QCOMPARE(QApplication::focusWidget(), page->card("OLYMPUS")->header());
        page->card("E-DISTRICT")->setExpanded(true);
        page->card("E-DISTRICT")->rows()[3]->setFocus(Qt::TabFocusReason);
        page->setData(data_);
        QTest::qWait(50);
        QCOMPARE(QApplication::focusWidget(), page->card("E-DISTRICT")->rows()[3]);
        QCOMPARE(bar->value(), 80);
    }
    void newDataLightsOnlyWhatIsUnderTheMouse() {
        auto page = maps({1000, 500});
        page->card("E-DISTRICT")->setExpanded(true);
        QTest::qWait(20);
        QScrollBar* bar = page->findChild<QScrollArea*>()->verticalScrollBar();
        bar->setValue(120);
        for (const int down : {60, 170, 290, 440}) {
            const QPoint mouse(300, down);
            const auto inPlace = [&] { return (QCursor::pos() - page->mapToGlobal(mouse)).manhattanLength() <= 2; };
            QStringList wrong;
            bool undisturbed = false;                                    // on a desktop, something else may move the mouse meanwhile: then once more
            for (int attempt = 0; attempt < 20 && !undisturbed; attempt++) {
                QTest::mouseMove(page.get(), mouse);
                QTest::qWait(20);
                undisturbed = inPlace();
                page->setData(down % 20 ? withPlaceholders() : data_);
                QTest::qWait(50);
                wrong.clear();
                for (MapCard* c : page->cards()) {
                    QList<QAbstractButton*> lines{c->header()};
                    for (PoiRow* row : c->rows()) lines << row;
                    for (QAbstractButton* line : lines)
                        if (line->underMouse() != (line->isVisible() && line->rect().contains(line->mapFrom(page.get(), mouse)))) wrong << line->text();
                }
                undisturbed = undisturbed && inPlace();
            }
            QVERIFY2(undisturbed, "Something else keeps moving the mouse pointer.");
            QVERIFY2(wrong.isEmpty(), qPrintable(QString("%1, with the mouse at %2").arg(wrong.join(", ")).arg(down)));
        }
    }

    void withoutMapsThePageSaysHowToGetThemBack() {
        auto page = maps({1000, 700}, std::make_shared<const DataSet>());
        QVERIFY(page->cards().isEmpty());
        QVERIFY(labelTexts(page.get()).join(' ').contains("Reset Data to Defaults"));
    }

    void theMapsPageIsBlackAndRedWithNoYellow() {
        auto page = maps();
        page->card("E-DISTRICT")->setExpanded(true);
        page->setThumbnailsShown(false);                                 // the game's own map art is not the app's palette
        QApplication::processEvents();
        const QImage shot = page->grab().toImage();
        QCOMPARE(yellow(shot), 0);
        QCOMPARE(shot.pixelColor(4, 4), colors().background);
        int red = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) red += reddish(shot.pixelColor(x, y));
        QVERIFY(red > 500);
    }

    // ---- Location page

    void theTitleIsTheLocationOnItsMap() {
        auto page = detail("E-DISTRICT", "Energy Bank");
        QLabel* title = withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)");
        QVERIFY(title && title->isVisible());
        for (QLabel* l : shown<QLabel>(page.get())) QVERIFY(l->font().pixelSize() <= title->font().pixelSize());
        QCOMPARE(page->mapName(), QString("E-DISTRICT"));
        QCOMPARE(page->poiName(), QString("Energy Bank"));
    }

    void theFourSectionsComeInOrderUnderUppercaseHeadings() {
        auto page = detail("E-DISTRICT", "Energy Bank", {760, 3200});    // one column, everything on show
        QList<int> down;
        for (const char* heading : {"COMMON ENDING ZONES", "APPEARANCE FREQUENCY", "PULL CENTER RELATION", "RING TRANSITIONS"}) {
            QLabel* label = withText<QLabel>(page.get(), heading);
            QVERIFY2(label && label->isVisible(), heading);
            down << top(label);
        }
        QVERIFY(down[0] < down[1] && down[1] < down[2] && down[2] < down[3]);
        QVERIFY(down[0] > top(withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)")));
    }

    void endingZonesAreThePredictorsAnswerForARing2CenteredThere() {
        auto page = detail("E-DISTRICT", "Vibe Isle");
        const MapInfo& m = data_->maps[0];
        const Poi& poi = m.pois[size_t(m.poiIndex("Vibe Isle"))];
        QVERIFY(page->preview()->ring(2).has_value());
        QCOMPARE(page->preview()->ring(2)->x, poi.x);
        QCOMPARE(page->preview()->ring(2)->y, poi.y);
        const Results& r = page->preview()->results();
        QVERIFY(r.hasPrediction);
        const QStringList texts = labelTexts(page.get());
        QVERIFY(texts.contains("WHERE THE LAST RING CLOSES WHEN RING 2 IS CENTERED ON VIBE ISLE:"));
        for (const SpotLine& spot : r.spots) {
            QVERIFY2(texts.contains(spot.line), qPrintable(spot.line));
            QVERIFY(QRegularExpression("^\\d+% — .+$").match(spot.line).hasMatch());
            QVERIFY(texts.contains(spot.offset));
        }
        QCOMPARE(int(page->findChildren<Badge*>().size()), int(r.spots.size()));
        QVERIFY(texts.contains(r.basis));
        QVERIFY(r.basis.endsWith("OUT OF 4,022 ON E-DISTRICT"));
        BarChart* byLocation = page->findChild<BarChart*>("zones");
        QVERIFY(byLocation && byLocation->isVisible());
        QCOMPARE(byLocation->rows(), int(r.histogram.size()));
    }

    void theMapShowsTheRingCloseUpAndCannotBeChanged() {
        auto page = detail("E-DISTRICT", "Vibe Isle");
        MapRenderer* map = page->map();
        QVERIFY(map->isVisible());
        QVERIFY(map->isZoomedIn());
        QCOMPARE(map->focusPolicy(), Qt::NoFocus);
        const Point before = *page->preview()->ring(2);
        QTest::mouseClick(map, Qt::LeftButton, Qt::NoModifier, QPoint(30, 30));
        QCOMPARE(*page->preview()->ring(2), before);
        const QStringList texts = labelTexts(page.get());               // the same legend as on the Home page
        QVERIFY(texts.contains("WHERE IT SHOULD END"));
        QVERIFY(texts.contains("HALF OF GAMES END HERE"));
        QVERIFY(texts.contains("8 IN 10 END IN HERE"));
    }

    void appearanceFrequencyIsTheShareOfGamesEndingThere() {
        auto page = detail("E-DISTRICT", "Energy Bank");
        const PoiCopy copy = poiCopy(*data_, 0, data_->maps[0].poiIndex("Energy Bank"));
        const QStringList texts = labelTexts(page.get());
        QVERIFY(texts.contains(copy.frequency.figure));
        QVERIFY(copy.frequency.figure.endsWith('%'));
        QVERIFY(texts.contains(copy.frequency.caption));
        QVERIFY(texts.contains(copy.frequency.lines[0]));
        BarChart* compare = page->findChild<BarChart*>("frequency");
        QVERIFY(compare && compare->rows() == 2);
        QCOMPARE(compare->rowText(1), QString("EVEN SPLIT: 5.0%"));
    }

    void pullCenterRelationGivesTheAverageDistance() {
        auto page = detail("E-DISTRICT", "Heights");
        const PoiCopy copy = poiCopy(*data_, 0, data_->maps[0].poiIndex("Heights"));
        const QStringList texts = labelTexts(page.get());
        QVERIFY(QRegularExpression("^[\\d,]+ M$").match(copy.pull.figure).hasMatch());
        QVERIFY(texts.contains(copy.pull.figure));
        QVERIFY(texts.contains(copy.pull.caption));
        QVERIFY(copy.pull.caption.startsWith("AVERAGE DISTANCE FROM THE PULL CENTER"));
        for (const QString& line : copy.pull.lines) QVERIFY2(texts.contains(line), qPrintable(line));
    }

    void ringTransitionsAreTwoStepsWithPercentages() {
        auto page = detail("E-DISTRICT", "Vibe Isle");
        const PoiCopy copy = poiCopy(*data_, 0, data_->maps[0].poiIndex("Vibe Isle"));
        const QStringList texts = labelTexts(page.get());
        QVERIFY(texts.contains("FROM RING 3 TO RING 4"));
        QVERIFY(texts.contains("FROM RING 4 TO THE LAST RING"));
        for (int i = 0; i < 2; i++) {
            QVERIFY(texts.contains(copy.steps[i].lead));
            QVERIFY(texts.contains(copy.steps[i].note));
            BarChart* chart = page->findChild<BarChart*>(QStringLiteral("step%1").arg(i + 1));
            QVERIFY(chart && chart->isVisible());
            QCOMPARE(chart->rows(), int(copy.steps[i].bars.size()));
            QVERIFY(chart->rowText(0).endsWith('%'));
        }
    }

    void aLocationWithNothingMeasuredShowsLabelledPlaceholdersInEverySection() {
        auto page = detail("E-DISTRICT", "Unknown Yet", {760, 2000}, withPlaceholders());
        QVERIFY(withText<QLabel>(page.get(), "Unknown Yet (on E-DISTRICT)"));
        const QStringList texts = labelTexts(page.get());
        QCOMPARE(int(texts.count("N/A (PLACEHOLDER)")), 4);              // one per section
        for (const char* heading : {"COMMON ENDING ZONES", "APPEARANCE FREQUENCY", "PULL CENTER RELATION", "RING TRANSITIONS"}) QVERIFY(texts.contains(heading));
        QVERIFY(texts.join(' ').contains("ZONESTATS.JSON"));
        QVERIFY(texts.join(' ').contains("MAPS.JSON"));
        QVERIFY(!page->map()->isVisible());                              // there is no ring to draw
        QVERIFY(page->findChildren<Badge*>().isEmpty());
    }

    void aMapWithoutRecordedGamesStillHasFigures() {
        auto page = detail("NEW MAP", "First Stop", {760, 2000}, withPlaceholders());
        const QStringList texts = labelTexts(page.get());
        QVERIFY(withText<QLabel>(page.get(), "First Stop (on NEW MAP)"));
        QVERIFY(texts.count("N/A (PLACEHOLDER)") >= 2);                  // no share measured, no ring paths recorded
        QVERIFY(texts.join(' ').contains("RECORDEDGAMES.JSON"));
        QVERIFY(texts.join(' ').contains("FROM THE PULL CENTER"));       // its distance is known all the same
    }

    void backToMapsAsksToGoBack() {
        auto page = detail("E-DISTRICT", "Energy Bank");
        QSignalSpy back(page.get(), &PoiDetailPage::backRequested);
        QAbstractButton* button = withText<QAbstractButton>(page.get(), "BACK TO MAPS");
        QVERIFY(button && button->isVisible());
        QTest::mouseClick(button, Qt::LeftButton);
        QCOMPARE(back.count(), 1);
    }

    void showingAnotherLocationReplacesEverything() {
        auto page = detail("E-DISTRICT", "Energy Bank");
        QVERIFY(page->showPoi("OLYMPUS", QString::fromStdString(data_->maps[1].pois[0].name)));
        QApplication::processEvents();
        QVERIFY(!withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)"));
        QVERIFY(withText<QLabel>(page.get(), QString::fromStdString(data_->maps[1].pois[0].name) + " (on OLYMPUS)"));
        QCOMPARE(page->preview()->mapName(), QString("OLYMPUS"));
        QCOMPARE(int(labelTexts(page.get()).count("COMMON ENDING ZONES")), 1);
        QVERIFY(!page->showPoi("OLYMPUS", "No Such Place"));
        QApplication::processEvents();
        QVERIFY(labelTexts(page.get()).join(' ').contains("IS NOT IN THE DATA FILES"));
        QVERIFY(withText<QAbstractButton>(page.get(), "BACK TO MAPS")->isVisible());
    }

    void newDataKeepsTheLocationOnShow() {
        auto page = detail("E-DISTRICT", "Energy Bank");
        page->setData(withPlaceholders());
        QApplication::processEvents();
        QVERIFY(withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)"));
        DataSet without = *data_;
        std::erase_if(without.maps[0].pois, [](const Poi& p) { return p.name == "Energy Bank"; });
        std::erase_if(without.stats, [](const ZoneStat& s) { return s.poi == "Energy Bank"; });
        page->setData(std::make_shared<const DataSet>(without));
        QApplication::processEvents();
        QVERIFY(labelTexts(page.get()).join(' ').contains("IS NOT IN THE DATA FILES"));
    }

    void aWideWindowKeepsTheMapBesideTheFigures() {
        auto page = detail("E-DISTRICT", "Energy Bank", {1440, 860});
        QVERIFY(page->isWide());
        MapRenderer* map = page->map();
        QCOMPARE(map->width(), map->height());
        QVERIFY(map->width() >= 360);
        QLabel* heading = withText<QLabel>(page.get(), "COMMON ENDING ZONES");
        QVERIFY(left(heading) > left(map) + map->width());
        QVERIFY(top(map) + map->height() <= page->height());
        page->resize(760, 1000);
        QApplication::processEvents();
        QVERIFY(!page->isWide());
        QVERIFY(top(withText<QLabel>(page.get(), "COMMON ENDING ZONES")) > top(withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)")));
        QVERIFY(left(map) < 100);
    }

    void theLocationPageIsBlackAndRedWithNoYellow() {
        for (const QSize size : {QSize(1440, 860), QSize(760, 2600)}) {
            auto page = detail("E-DISTRICT", "Vibe Isle", size);
            page->map()->setPicturesShown(false);
            QApplication::processEvents();
            const QImage shot = page->grab().toImage();
            QCOMPARE(yellow(shot), 0);
            QCOMPARE(shot.pixelColor(3, 3), colors().background);
            int red = 0;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) red += reddish(shot.pixelColor(x, y));
            QVERIFY(red > 1500);
        }
    }
};

QTEST_MAIN(TestMaps)
#include "tst_maps.moc"
