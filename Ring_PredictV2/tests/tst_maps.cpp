// The Maps page (five cards that open to a list of locations) and the page for one location.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QCursor>
#include <QLabel>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>

#include "Crowded.h"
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
// Lines that stand in capitals although neither the specification nor a name asks for it
QStringList shouted(QWidget* root, const QStringList& meant) {
    QStringList out;
    for (const QString& text : labelTexts(root)) {
        bool allowed = text.size() < 12 || text != text.toUpper();
        for (const QString& part : meant) allowed = allowed || text.contains(part);
        if (!allowed) out << text;
    }
    return out;
}
// Nested layouts settle over a few rounds of events
void settle() { for (int i = 0; i < 12; i++) QApplication::processEvents(); }
const QList<QSize> kSizes{{760, 504}, {900, 700}, {1060, 740}, {1280, 656}, {1440, 796}, {1920, 950}, {2560, 1300}};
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
        page->setMinimumSize(1, 1);                                  // in the app's window a page takes the size it is given
        page->resize(size);
        page->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(page.get())); }();
        return page;
    }
    std::unique_ptr<PoiDetailPage> detail(const QString& map, const QString& poi, QSize size = {1360, 800}, std::shared_ptr<const DataSet> data = nullptr) {
        auto page = std::make_unique<PoiDetailPage>(data ? data : data_, &pictures_);
        page->map()->setAnimated(false);
        page->setMinimumSize(1, 1);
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
        QCOMPARE(row->accessibleName(), QString("Unknown Yet. Not measured yet, a placeholder."));
        QVERIFY(row->barRect().isEmpty());
        settle();
        // in gray where the others have their figure in white
        const auto brightest = [](PoiRow* r) {
            const QImage shot = r->grab(QRect(r->width() - 60, 0, 60, 34)).toImage();
            int most = 0;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) most = std::max(most, shot.pixelColor(x, y).lightness());
            return most;
        };
        QVERIFY(brightest(row) <= colors().textSecondary.lightness());
        QVERIFY(brightest(withText<PoiRow>(card, "Resort")) > 240);
        QVERIFY(page->card("NEW MAP")->header()->accessibleName().contains("1 location"));
    }

    void aNameTooLongForItsLineEndsBeforeTheFigure() {
        PoiRow row("Between Shipyard Arcade and Humbert Labs", "12.3%", .5);
        row.move(300, 200);
        row.resize(260, 48);
        row.show();
        QVERIFY(QTest::qWaitForWindowExposed(&row));
        const QImage shot = row.grab().toImage();
        int free = 0, widest = 0;                                        // the widest gap in the right half, in columns
        for (int x = 130; x < shot.width() - 14; x++) {
            bool lit = false;
            for (int y = 6; y < 32; y++) lit = lit || shot.pixelColor(x, y).lightness() > 90;
            free = lit ? 0 : free + 1;
            widest = std::max(widest, free);
        }
        QVERIFY2(widest >= 10, qPrintable(QString::number(widest)));
        QCOMPARE(row.minimumSizeHint().height(), 48);
        QVERIFY(row.minimumSizeHint().width() > 340);                    // it asks for the room it needs
    }

    void aColumnHoldsItsLongestLine() {
        DataSet d = *data_;
        d.maps[0].pois.push_back({"Between Shipyard Arcade and Labs", 0, 0, {}});
        auto page = maps({1200, 800}, std::make_shared<const DataSet>(d));
        MapCard* card = page->card("E-DISTRICT");
        card->setExpanded(true);
        for (const QSize& size : kSizes) {
            page->resize(size);
            settle();
            for (PoiRow* row : card->rows()) QVERIFY2(row->width() >= row->minimumSizeHint().width(), qPrintable(QString("%1 at %2").arg(row->text()).arg(size.width())));
        }
    }

    void aMapWithoutLocationsSaysWhereToAddThem() {
        DataSet d = *data_;
        MapInfo empty = d.maps[1];
        empty.name = "EMPTY MAP";
        empty.pois.clear();
        empty.geometryPlaceholder = true;
        d.maps.push_back(empty);
        auto page = maps({1200, 800}, std::make_shared<const DataSet>(d));
        MapCard* card = page->card("EMPTY MAP");
        QCOMPARE(card->summary(), QString("0 locations, no recorded games, placeholder geometry"));
        card->setExpanded(true);
        settle();
        const QString said = labelTexts(card).join(' ');
        QVERIFY2(said.contains("This map has no locations yet.") && said.contains("maps.json"), qPrintable(said));
        QVERIFY(!said.contains("How often"));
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

    void aCardIsAGrayPanelWithRoundCorners() {
        auto page = maps();
        const MapCard* card = page->card("E-DISTRICT");
        const QImage shot = page->grab().toImage();
        const QPoint at = card->mapTo(page.get(), QPoint());
        for (const QPoint& corner : {QPoint(0, 0), QPoint(card->width() - 1, 0), QPoint(0, card->height() - 1), QPoint(card->width() - 1, card->height() - 1)})
            QCOMPARE(shot.pixelColor(at + corner), colors().background);
        QCOMPARE(shot.pixelColor(at + QPoint(card->width() / 2, 0)), colors().line);             // in the thin line all cards have
        QCOMPARE(shot.pixelColor(at + QPoint(card->width() / 2, 1)), colors().surface);
        QCOMPARE(shot.pixelColor(at + QPoint(0, card->height() / 2)), colors().line);
        QCOMPARE(shot.pixelColor(at + QPoint(1, card->height() / 2)), colors().surface);
    }

    void aCardShowsItsMap() {
        auto page = maps();
        const auto shades = [&](MapCard* card) {                         // in the middle of where the picture stands
            const QImage shot = card->header()->grab(QRect(26, 24, 40, 40)).toImage();
            QSet<QRgb> out;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) out << shot.pixel(x, y);
            return int(out.size());
        };
        for (MapCard* card : page->cards()) QVERIFY2(shades(card) > 200, qPrintable(card->mapName()));
        page->setThumbnailsShown(false);
        for (MapCard* card : page->cards()) QCOMPARE(shades(card), 1);
    }

    void theHeadLightsUpUnderTheMouseAndAnOpenCardHasALineUnderIt() {
        auto page = maps();
        MapCard* card = page->card("E-DISTRICT");
        QAbstractButton* head = card->header();
        const auto at = [&](int x, int y) { return page->grab(QRect(card->mapTo(page.get(), QPoint(x, y)), QSize(1, 1))).toImage().pixelColor(0, 0); };
        const int middle = card->width() / 2, under = head->height();
        QCOMPARE(at(middle, 8), colors().surface);
        head->setAttribute(Qt::WA_UnderMouse);
        QCOMPARE(at(middle, 8), colors().raised);
        head->setAttribute(Qt::WA_UnderMouse, false);
        card->setExpanded(true);
        settle();
        QCOMPARE(at(middle, under), colors().line);
        QCOMPARE(at(4, under), colors().surface);                        // it does not touch the card's edge
        QCOMPARE(at(middle, under + 1), colors().surface);
    }

    void headsAndLinesShowWhereTheKeyboardIs() {
        auto page = maps();
        page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(page.get()));
        MapCard* card = page->card("E-DISTRICT");
        card->setExpanded(true);
        settle();
        const auto edge = [](QWidget* w) { return w->grab().toImage().pixelColor(0, w->height() / 2); };
        for (QWidget* w : {static_cast<QWidget*>(card->header()), static_cast<QWidget*>(card->rows()[0])}) {
            QVERIFY(edge(w) != colors().text);
            int tabs = 0;
            do QTest::keyClick(page.get(), Qt::Key_Tab); while (!w->hasFocus() && ++tabs < 40);
            QVERIFY(w->hasFocus());
            QCOMPARE(edge(w), colors().text);
        }
    }

    void theCornerAtTheEndOfACardShowsWhichWayItOpens() {
        auto page = maps();
        page->setThumbnailsShown(false);
        MapCard* card = page->card("E-DISTRICT");
        QAbstractButton* header = card->header();
        const auto rowsOf = [&] {                                        // where the corner's middle and where its ends stand
            const QImage shot = page->grab().toImage();
            const QPoint at = header->mapTo(page.get(), QPoint());
            int middle = -1, ends = -1, right = 0;
            for (int x = header->width() - 1; x > header->width() - 80; x--) for (int y = 0; y < header->height(); y++) {
                const QColor c = shot.pixelColor(at + QPoint(x, y));
                if (c.lightness() < 120) continue;
                if (ends < 0) { ends = y; right = x; }
                if (x == right - 6) middle = y;
            }
            return QPoint(middle, ends);
        };
        QTest::mouseMove(page.get(), QPoint(3, 3));
        const QPoint closed = rowsOf();
        QVERIFY2(closed.x() > closed.y(), qPrintable(QString("%1, %2").arg(closed.x()).arg(closed.y())));       // points down
        card->setExpanded(true);
        settle();
        const QPoint open = rowsOf();
        QVERIFY2(open.x() < open.y(), qPrintable(QString("%1, %2").arg(open.x()).arg(open.y())));               // points up
    }

    void anOpenCardSaysWhatItsFiguresAre() {
        auto page = maps();
        MapCard* card = page->card("E-DISTRICT");
        const QString caption = "How often recorded games ended on each location:";
        QVERIFY(!labelTexts(card).contains(caption));
        card->setExpanded(true);
        settle();
        QVERIFY(labelTexts(card).contains(caption));
        QVERIFY(top(withText<QLabel>(card, caption)) < top(card->rows()[0]));
    }

    void aCardSumsUpItsMapInASentence() {
        auto page = maps({1200, 800}, withPlaceholders());
        QCOMPARE(page->card("OLYMPUS")->summary(), QString("%1 locations, %2 recorded games").arg(data_->maps[1].pois.size()).arg(GameState::numberText(int(data_->gamesFor("OLYMPUS")->games.size()))));
        QCOMPARE(page->card("NEW MAP")->summary(), QString("1 location, no recorded games"));
        QCOMPARE(shouted(page.get(), {}), QStringList());
        auto none = maps({1000, 700}, std::make_shared<const DataSet>());
        QCOMPARE(shouted(none.get(), {}), QStringList());
    }

    void nothingOnTheMapsPageIsCutOrCoveredAtAnySize() {
        auto page = maps({1200, 800}, withPlaceholders());
        for (const QSize& size : kSizes) {
            page->resize(size);
            for (bool open : {false, true}) {
                for (MapCard* card : page->cards()) card->setExpanded(open);
                settle();
                QCOMPARE(page->size(), size);
                const QString found = crowded::trouble(page.get());
                QVERIFY2(found.isEmpty(), qPrintable(QString("%1x%2, %3: %4").arg(size.width()).arg(size.height()).arg(open ? "open" : "closed").arg(found)));
            }
        }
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
        auto page = detail("E-DISTRICT", "Energy Bank", {760, 3200});    // everything on show
        settle();
        QList<QLabel*> read;
        for (const char* heading : {"COMMON ENDING ZONES", "APPEARANCE FREQUENCY", "PULL CENTER RELATION", "RING TRANSITIONS"}) {
            QLabel* label = withText<QLabel>(page.get(), heading);
            QVERIFY2(label && label->isVisible(), heading);
            if (!read.isEmpty()) QVERIFY2(top(label) > top(read.last()) || (top(label) == top(read.last()) && left(label) > left(read.last())), heading);
            read << label;
        }
        QVERIFY(top(read[0]) > top(withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)")));
        // what stands inside a section is never larger than its heading, figures and names of places aside
        for (const char* step : {"From Ring 3 to Ring 4", "From Ring 4 to the last ring"})
            QVERIFY(withText<QLabel>(page.get(), step)->font().pixelSize() < read[3]->font().pixelSize());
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
        QVERIFY(texts.contains("Where the last ring closes when Ring 2 is centered on Vibe Isle:"));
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

    void whereFewGamesEndedThePageSaysSo() {
        const QString few = "A Ring 2 hardly ever lands centered here, so these odds rest on few games.";
        auto page = detail("E-DISTRICT", "Vibe Isle");
        QVERIFY(page->preview()->results().warning.isEmpty());
        QVERIFY(!labelTexts(page.get()).contains(few));
        bool seen = false;
        for (const Poi& p : data_->maps[0].pois) {
            page->showPoi("E-DISTRICT", QString::fromStdString(p.name));
            const Results& r = page->preview()->results();
            if (!r.hasPrediction || r.warning.isEmpty()) continue;
            seen = true;
            settle();
            QVERIFY2(labelTexts(page.get()).contains(few), p.name.c_str());
        }
        QVERIFY(seen);
        page->showPoi("STORM POINT", "The Wall");
        settle();
        QVERIFY(labelTexts(page.get()).contains("No recorded game on Storm Point ended where a Ring 2 centered on The Wall can still close, so there are no odds to show."));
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
        QCOMPARE(compare->rowText(1), QString("Even split: 5.0%"));
        QCOMPARE(compare->tipText(1), QString("Even split: 5.0% of the games"));
        const QImage bars = compare->grab().toImage();                   // it is there to compare with, so it is gray
        QVERIFY(reddish(bars.pixelColor((compare->barRect(0).topLeft() + QPointF(4, compare->barRect(0).height() / 2)).toPoint())));
        const QColor even = bars.pixelColor((compare->barRect(1).topLeft() + QPointF(4, compare->barRect(1).height() / 2)).toPoint());
        QVERIFY2(even.red() > 80 && std::abs(even.red() - even.blue()) < 12, qPrintable(even.name()));
    }

    void pullCenterRelationGivesTheAverageDistance() {
        auto page = detail("E-DISTRICT", "Heights");
        const PoiCopy copy = poiCopy(*data_, 0, data_->maps[0].poiIndex("Heights"));
        const QStringList texts = labelTexts(page.get());
        QVERIFY(QRegularExpression("^[\\d,]+ m$").match(copy.pull.figure).hasMatch());
        QVERIFY(texts.contains(copy.pull.figure));
        QVERIFY(texts.contains(copy.pull.caption));
        QVERIFY(copy.pull.caption.startsWith("Average distance from the pull center"));
        for (const QString& line : copy.pull.lines) QVERIFY2(texts.contains(line), qPrintable(line));
    }

    void ringTransitionsAreTwoStepsWithPercentages() {
        auto page = detail("E-DISTRICT", "Vibe Isle");
        const PoiCopy copy = poiCopy(*data_, 0, data_->maps[0].poiIndex("Vibe Isle"));
        const QStringList texts = labelTexts(page.get());
        QVERIFY(texts.contains("From Ring 3 to Ring 4"));
        QVERIFY(texts.contains("From Ring 4 to the last ring"));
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
        QVERIFY(texts.join(' ').contains("zoneStats.json"));
        QVERIFY(texts.join(' ').contains("maps.json"));
        QVERIFY(!page->map()->isVisible());                              // there is no ring to draw
        QVERIFY(page->findChildren<Badge*>().isEmpty());
        page->showPoi("E-DISTRICT", "Energy Bank");
        QVERIFY(page->preview()->hasPlacedRings());
        page->showPoi("E-DISTRICT", "Unknown Yet");
        QVERIFY(!page->preview()->hasPlacedRings());
    }

    void aMapWithoutRecordedGamesStillHasFigures() {
        auto page = detail("NEW MAP", "First Stop", {760, 2000}, withPlaceholders());
        const QStringList texts = labelTexts(page.get());
        QVERIFY(withText<QLabel>(page.get(), "First Stop (on NEW MAP)"));
        QCOMPARE(int(texts.count("N/A (PLACEHOLDER)")), 3);              // no endings, no share and no ring paths to count from
        QVERIFY2(!texts.join(' ').contains("can still close"), "there are no games at all, whatever the place");
        QVERIFY(texts.join(' ').contains("recordedGames.json"));
        QVERIFY(texts.join(' ').contains("the pull center"));            // its distance is known all the same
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
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(int(page->findChildren<Card*>().size()), 4);            // the cards before them are gone, and not only out of sight
        QVERIFY(page->map()->isVisible());
        QVERIFY(!page->showPoi("OLYMPUS", "No Such Place"));
        QApplication::processEvents();
        QVERIFY(!page->map()->isVisible());                              // nor is there a picture of the last one
        QVERIFY(labelTexts(page.get()).contains("No Such Place is not in the data files any more. Go back to Maps for the locations that are."));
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
        QVERIFY(labelTexts(page.get()).join(' ').contains("is not in the data files"));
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
        QCOMPARE(page->size(), QSize(760, 1000));
        QVERIFY(!page->isWide());
        QVERIFY(top(withText<QLabel>(page.get(), "COMMON ENDING ZONES")) > top(withText<QLabel>(page.get(), "Energy Bank (on E-DISTRICT)")));
        QVERIFY(left(map) < 100);
    }

    void theMapGetsTheRoomThereIs() {
        auto page = detail("E-DISTRICT", "Vibe Isle", {1040, 900});
        MapRenderer* map = page->map();
        QLabel* title = withText<QLabel>(page.get(), "Vibe Isle (on E-DISTRICT)");
        QAbstractButton* back = withText<QAbstractButton>(page.get(), "BACK TO MAPS");
        const auto resized = [&](int width, int height) {
            page->resize(width, height);
            settle();
            QCOMPARE(page->size(), QSize(width, height));
        };
        const auto firstCard = [&] { return shown<Card>(page.get()).first(); };
        const auto middle = [](QWidget* w) { return top(w) + w->height() / 2; };

        settle();
        QVERIFY(page->isWide());
        QVERIFY(firstCard()->width() > map->width());                    // the figures get the larger part
        QVERIFY(std::abs(middle(title) - middle(back)) < 12);            // one line holds the button and the title

        resized(1000, 900);                                              // too narrow for both side by side
        QVERIFY(!page->isWide());
        QVERIFY(top(title) >= top(back) + back->height());
        QVERIFY2(map->width() > 480 && map->width() <= 520, qPrintable(QString::number(map->width())));
        QCOMPARE(map->width(), map->height());

        resized(1280, 480);                                              // too low for a picture worth looking at
        QVERIFY(!page->isWide());

        resized(2560, 1300);                                             // more than both need: all of it stands in the middle
        QVERIFY(page->isWide());
        const int before = left(map), after = page->width() - left(firstCard()) - firstCard()->width();
        QVERIFY2(before > 200 && std::abs(before - after) <= 20, qPrintable(QString("%1 before, %2 after").arg(before).arg(after)));

        // in a low window the picture, its legend and the line about it fill the height exactly, with or without a legend
        for (const auto& [on, where] : {std::pair(QString("E-DISTRICT"), QString("Vibe Isle")), std::pair(QString("STORM POINT"), QString("The Wall"))}) {
            page->showPoi(on, where);
            resized(1600, 640);
            QVERIFY(page->isWide());
            QLabel* about = nullptr;
            for (QLabel* l : shown<QLabel>(page.get())) if (l->text().startsWith("The white circle is Ring 2")) about = l;
            QVERIFY(about);
            const int left = page->height() - (top(about) + about->height());
            QVERIFY2(left >= 20 && left <= 30, qPrintable(QString("%1: %2 px left under the picture").arg(where).arg(left)));
        }
    }

    void theFourSectionsAreCards() {
        auto page = detail("E-DISTRICT", "Vibe Isle", {1440, 860});
        settle();
        QStringList headings;
        for (Card* card : shown<Card>(page.get())) headings << card->heading();
        QCOMPARE(headings, (QStringList{"COMMON ENDING ZONES", "APPEARANCE FREQUENCY", "PULL CENTER RELATION", "RING TRANSITIONS"}));
        const auto cards = shown<Card>(page.get());
        QCOMPARE(top(cards[1]), top(cards[2]));                          // two short ones share a row
        QVERIFY(left(cards[2]) > left(cards[1]));
        QCOMPARE(cards[1]->height(), cards[2]->height());
        QVERIFY(cards[0]->width() > cards[1]->width() * 2);
        QVERIFY(left(cards[0]) > left(page->map()) + page->map()->width());
        QCOMPARE(top(cards[0]), top(page->map()));                       // the figures start where the map does
        QCOMPARE(shouted(page.get(), {"COMMON ENDING ZONES", "APPEARANCE FREQUENCY", "PULL CENTER RELATION", "RING TRANSITIONS", "BASED ON THE", "OF CENTER", "RIGHT IN THE MIDDLE OF",
                                      "WHERE IT SHOULD END", "END HERE", "END IN HERE", QString::fromUtf8("% — ")}), QStringList());
    }

    void whatStandsUnderThePictureOnlyNamesWhatIsInIt() {
        auto page = detail("E-DISTRICT", "Vibe Isle");
        const auto legend = [&] { QLabel* l = withText<QLabel>(page.get(), "WHERE IT SHOULD END"); return l && l->isVisible(); };
        QVERIFY(labelTexts(page.get()).contains("The white circle is Ring 2, centered on Vibe Isle. The numbers mark the likeliest spots."));
        QVERIFY(legend());
        page->showPoi("STORM POINT", "The Wall");                        // no recorded game ended inside a Ring 2 centered there
        settle();
        QVERIFY(!page->preview()->results().hasPrediction);
        QVERIFY(labelTexts(page.get()).contains("The white circle is Ring 2, centered on The Wall."));
        QVERIFY(!legend());
        page->showPoi("E-DISTRICT", "Vibe Isle");
        settle();
        QVERIFY(legend());
    }

    void nothingOnTheLocationPageIsCutOrCoveredAtAnySize() {
        const auto data = withPlaceholders();
        PoiDetailPage page(data, &pictures_);
        page.map()->setAnimated(false);
        page.setMinimumSize(1, 1);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        const QList<QPair<QString, QString>> locations{{"E-DISTRICT", "Vibe Isle"}, {"OLYMPUS", "Somers University"}, {"BROKEN MOON", "Experimental Labs"},
                                                       {"STORM POINT", "The Wall"}, {"E-DISTRICT", "Unknown Yet"}, {"NEW MAP", "First Stop"},
                                                       {"OLYMPUS", "No Such Place"}};
        for (const QSize& size : kSizes) {
            page.resize(size);
            for (const auto& [map, poi] : locations) {
                page.showPoi(map, poi);
                settle();
                QCOMPARE(page.size(), size);
                const QString found = crowded::trouble(&page);
                QVERIFY2(found.isEmpty(), qPrintable(QString("%1x%2, %3: %4").arg(size.width()).arg(size.height()).arg(poi, found)));
            }
        }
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
