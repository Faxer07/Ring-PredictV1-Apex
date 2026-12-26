// The app's own controls: what they look like in each state and what they do.
#include <QtTest>

#include <QApplication>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {

bool reddish(const QColor& c) { return c.red() > 200 && c.green() < 110 && c.blue() < 110; }
bool blackish(const QColor& c) { return c.red() < 40 && c.green() < 40 && c.blue() < 40; }
bool whitish(const QColor& c) { return c.red() > 200 && c.green() > 200 && c.blue() > 200; }

// What the widget paints, on the page's black. Shown away from the corner, where the pointer rests in a test run.
QImage painted(QWidget& w) {
    QImage flat(w.size(), QImage::Format_RGB32);
    flat.fill(colors().background);
    QPainter(&flat).drawPixmap(0, 0, w.grab());
    return flat;
}
QImage picture(QWidget& w) {
    if (w.isWindow()) w.move(400, 300);
    w.show();
    [&] { QVERIFY(QTest::qWaitForWindowExposed(w.window())); }();
    return painted(w);
}
int count(const QImage& image, bool (*is)(const QColor&)) {
    int n = 0;
    for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) n += is(image.pixelColor(x, y));
    return n;
}
int yellow(const QImage& image) {
    int n = 0;
    for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) n += Theme::isYellow(image.pixelColor(x, y));
    return n;
}

} // namespace

class TestWidgets : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { Theme::install(*qApp); }

    // ---- Buttons

    void aFilledButtonIsRedWithBlackText() {
        Button b("UPLOAD SCREENSHOT", Button::Filled);
        b.resize(b.sizeHint());
        const QImage shot = picture(b);
        QVERIFY(reddish(shot.pixelColor(4, shot.height() / 2)));
        QVERIFY(reddish(shot.pixelColor(shot.width() - 5, 4)));
        QVERIFY(count(shot, blackish) > 150);                            // the letters
        QCOMPARE(count(shot, whitish), 0);
    }

    void anOutlinedButtonIsBlackWithARedEdge() {
        Button b("TAP THE MAP", Button::Outlined);
        b.resize(b.sizeHint());
        const QImage shot = picture(b);
        QVERIFY(reddish(shot.pixelColor(0, shot.height() / 2)));
        QVERIFY(reddish(shot.pixelColor(shot.width() / 2, 0)));
        QVERIFY(blackish(shot.pixelColor(5, 5)));
        QVERIFY(count(shot, whitish) > 100);                             // white letters
    }

    void aButtonIsWideEnoughForItsText() {
        Button narrow("OK", Button::Filled), wide("UPLOAD SCREENSHOT", Button::Filled);
        const int letters = QFontMetrics(wide.font()).horizontalAdvance("UPLOAD SCREENSHOT");
        QVERIFY(wide.sizeHint().width() >= letters + 24);
        QVERIFY(narrow.sizeHint().width() < wide.sizeHint().width());
        QVERIFY(wide.sizeHint().height() >= 40);                         // a comfortable target
        QCOMPARE(wide.text(), QString("UPLOAD SCREENSHOT"));
    }

    void aSwitchedOffButtonDoesNothingAndGoesMaroon() {
        Button b("NEW GAME", Button::Filled);
        b.resize(b.sizeHint());
        b.setEnabled(false);
        QSignalSpy clicked(&b, &Button::clicked);
        const QImage shot = picture(b);
        QTest::mouseClick(&b, Qt::LeftButton);
        QCOMPARE(clicked.count(), 0);
        const QColor fill = shot.pixelColor(4, shot.height() / 2);
        QCOMPARE(fill, colors().accentInactive);
        QVERIFY(count(shot, whitish) > 60);                              // white letters on maroon: 10.9 to 1
    }

    void aChoiceButtonFillsWhenChosen() {
        Button b("OLYMPUS", Button::Choice);
        QVERIFY(b.isCheckable());
        b.resize(b.sizeHint());
        QImage shot = picture(b);
        QVERIFY(blackish(shot.pixelColor(6, shot.height() / 2)));
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().accentInactive);     // at rest: a maroon outline
        b.setChecked(true);
        shot = painted(b);
        QVERIFY(reddish(shot.pixelColor(6, shot.height() / 2)));
        QCOMPARE(count(shot, whitish), 0);
    }

    void theOpenPageInTheNavigationBarIsBlackWithWhiteText() {
        struct RedBar : QWidget {
            void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), colors().accent); }
        } bar;
        QVBoxLayout layout(&bar);
        Button* b = new Button("Maps", Button::Nav);
        layout.addWidget(b);
        QImage shot = picture(bar).copy(b->geometry());
        QVERIFY(reddish(shot.pixelColor(3, 3)));                         // the bar shows through
        QCOMPARE(count(shot, whitish), 0);                               // black letters on it
        QVERIFY(count(shot, [](const QColor& c) { return c.red() < 110 && c.green() < 40; }) > 60);
        b->setChecked(true);
        shot = painted(bar).copy(b->geometry());
        QVERIFY(blackish(shot.pixelColor(shot.width() / 2, 4)));
        QVERIFY(count(shot, whitish) > 40);
    }

    void buttonsWorkFromTheKeyboardAndShowWhereItIs() {
        QWidget window;
        QVBoxLayout layout(&window);
        Button* first = new Button("FIRST", Button::Outlined);
        Button* second = new Button("SECOND", Button::Outlined);
        layout.addWidget(first);
        layout.addWidget(second);
        window.move(400, 300);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        first->setFocus(Qt::MouseFocusReason);
        const QImage before = painted(*second);
        QVERIFY(!whitish(before.pixelColor(1, before.height() / 2)));
        QTest::keyClick(&window, Qt::Key_Tab);
        QVERIFY(second->hasFocus());
        const QImage after = painted(*second);
        QVERIFY2(whitish(after.pixelColor(1, after.height() / 2)), "a white frame where the keyboard is");
        QSignalSpy clicked(second, &Button::clicked);
        QTest::keyClick(second, Qt::Key_Space);
        QCOMPARE(clicked.count(), 1);
        QTest::keyClick(second, Qt::Key_Return);
        QCOMPARE(clicked.count(), 2);
    }

    // ---- Ring cards

    void aRingCardShowsItsRingAndFillsWhenSelected() {
        RingCard card(3);
        QCOMPARE(card.ring(), 3);
        QCOMPARE(card.text(), QString("RING 3"));
        QVERIFY(card.isCheckable());
        card.setCaption("SPOT 1 IS RIGHT 51% OF THE TIME, TO WITHIN 100 M");
        card.resize(240, card.heightForWidth(240));
        QImage shot = picture(card);
        QVERIFY(blackish(shot.pixelColor(5, shot.height() - 6)));
        QVERIFY(count(shot, whitish) > 150);
        card.setChecked(true);
        shot = painted(card);
        QVERIFY(reddish(shot.pixelColor(5, shot.height() - 6)));
        QCOMPARE(count(shot, whitish), 0);
        QVERIFY(card.accessibleName().contains("RING 3"));
    }

    void aRingCardHasConcentricCircles() {
        RingCard card(2);
        card.resize(240, card.heightForWidth(240));
        const QImage shot = picture(card);
        // walking in from the icon's left edge to its middle crosses several circle lines
        const QRect icon = card.iconRect();
        QVERIFY(icon.width() >= 28);
        int lines = 0;
        bool on = false;
        for (int x = icon.left(); x <= icon.center().x(); x++) {
            const QColor c = shot.pixelColor(x, icon.center().y());
            const bool lit = c.red() > 90 || c.green() > 90 || c.blue() > 90;
            if (lit && !on) lines++;
            on = lit;
        }
        QVERIFY2(lines >= 3, qPrintable(QString::number(lines)));
    }

    void aRingCardGrowsWithItsCaption() {
        RingCard card(2);
        card.setCaption("PLACED");
        const int low = card.heightForWidth(220);
        card.setCaption("PLACED BETWEEN SHIPYARD ARCADE AND HUMBERT LABS, NEAR THE EDGE OF THE MAP");
        QVERIFY(card.heightForWidth(220) > low);
        QCOMPARE(card.caption(), QString("PLACED BETWEEN SHIPYARD ARCADE AND HUMBERT LABS, NEAR THE EDGE OF THE MAP"));
    }

    // ---- The warning

    void theWarningPanelHidesWithoutText() {
        QWidget window;
        QVBoxLayout layout(&window);
        WarningPanel* panel = new WarningPanel;
        layout.addWidget(panel);
        window.show();
        QVERIFY(panel->isHidden());
        panel->setText("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.");
        QVERIFY(panel->isVisible());
        QCOMPARE(panel->text(), QString("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF."));
        panel->setText(QString());
        QVERIFY(panel->isHidden());
    }

    void theWarningPanelIsRedWithBlackText() {
        WarningPanel panel;
        panel.setText("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.");
        panel.resize(420, panel.heightForWidth(420));
        const QImage shot = picture(panel);
        QVERIFY(reddish(shot.pixelColor(3, 3)));
        QVERIFY(reddish(shot.pixelColor(shot.width() - 4, shot.height() - 4)));
        QVERIFY(count(shot, blackish) > 400);
        QCOMPARE(count(shot, whitish), 0);
        QVERIFY(panel.heightForWidth(260) > panel.heightForWidth(700));  // the sentence wraps
    }

    void aNoticeIsHiddenUntilItHasSomethingToSay() {
        QWidget box;
        QVBoxLayout* v = new QVBoxLayout(&box);
        Notice* notice = new Notice;
        v->addWidget(notice);
        box.resize(500, 120);
        box.move(400, 300);
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QVERIFY(!notice->isVisible());
        notice->say("Imported maps.json.");
        QVERIFY(notice->isVisible());
        QCOMPARE(notice->text(), QString("Imported maps.json."));
        QVERIFY(!notice->isProblem());
        QCOMPARE(count(painted(*notice), reddish), 0);
        notice->say("zoneStats.json: row 3 has no map.", true);
        QVERIFY(notice->isProblem());
        const QImage shot = painted(*notice);
        QVERIFY(reddish(shot.pixelColor(1, shot.height() / 2)));          // a red bar in front of a problem
        QVERIFY(count(shot, whitish) > 40);                              // and the words stay white
        notice->say(QString());
        QVERIFY(!notice->isVisible());
        QVERIFY(!notice->isProblem());
    }

    // ---- Charts

    void barsAreAsLongAsTheirShares() {
        BarChart chart;
        chart.setBars({{.48, "48%", "ENERGY BANK"}, {.24, "24%", "CITY HALL"}, {.12, "12%", "GALLERIA"}, {.16, "16%", "ELSEWHERE"}});
        chart.resize(520, chart.heightForWidth(520));
        QCOMPARE(chart.rows(), 4);
        const QRectF a = chart.barRect(0), b = chart.barRect(1), c = chart.barRect(2);
        QVERIFY(a.width() > 100);
        QVERIFY(std::abs(a.width() / b.width() - 2) < .02);
        QVERIFY(std::abs(a.width() / c.width() - 4) < .04);
        QCOMPARE(a.left(), b.left());                                    // one baseline
        QVERIFY(a.height() <= 24);
        QVERIFY(b.top() - a.bottom() >= 2);                              // a gap between marks
        const QImage shot = picture(chart);
        QVERIFY(reddish(shot.pixelColor(a.center().toPoint())));
        QVERIFY(!reddish(shot.pixelColor(QPoint(int(b.right()) + 3, int(b.center().y())))));
    }

    void aBarChartSaysWhatEachRowIs() {
        BarChart chart;
        chart.setBars({{.48, "48%", "ENERGY BANK"}, {.52, "52%", "ELSEWHERE"}});
        chart.resize(520, chart.heightForWidth(520));
        QCOMPARE(chart.rowText(0), QString("ENERGY BANK: 48%"));
        QCOMPARE(chart.rowAt(chart.barRect(1).center().toPoint()), 1);
        QCOMPARE(chart.rowAt(QPoint(5, 2000)), -1);
        QVERIFY(chart.accessibleDescription().contains("ENERGY BANK: 48%"));
        QVERIFY(chart.accessibleDescription().contains("ELSEWHERE: 52%"));
        chart.setBars({});
        QCOMPARE(chart.rows(), 0);
    }

    void aBarChartCanMarkOneRowAsTheComparison() {
        BarChart chart;
        chart.setBars({{.167, "16.7%", "ENERGY BANK"}, {.05, "5.0%", "EVEN SPLIT"}}, 1);
        chart.resize(520, chart.heightForWidth(520));
        const QImage shot = picture(chart);
        QVERIFY(reddish(shot.pixelColor(chart.barRect(0).center().toPoint())));
        const QColor other = shot.pixelColor(chart.barRect(1).center().toPoint());
        QVERIFY(!reddish(other));
        QCOMPARE(other, colors().textSecondary);                         // gray: it is there to be compared with
        chart.setUnit("OF THE GAMES");
        QCOMPARE(chart.tipText(0), QString("ENERGY BANK: 16.7% OF THE GAMES"));
    }

    // ---- Columns

    void columnsShareTheWidthEqually() {
        QWidget box;
        ColumnsLayout* layout = new ColumnsLayout(&box, 200, 12, 8);
        QList<QWidget*> items;
        for (int i = 0; i < 5; i++) { QWidget* w = new QWidget; w->setFixedHeight(40); items << w; layout->addWidget(w); }
        box.resize(640, layout->heightForWidth(640));                    // room for three columns of 200
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QCOMPARE(items[0]->width(), items[1]->width());
        QVERIFY(std::abs(items[0]->width() - (640 - 24) / 3) <= 1);
        QCOMPARE(items[0]->y(), items[1]->y());
        QCOMPARE(items[1]->y(), items[2]->y());
        QVERIFY(items[3]->y() >= items[0]->y() + 40 + 8);                // the fourth starts a second row
        QCOMPARE(items[3]->x(), items[0]->x());
        QCOMPARE(layout->heightForWidth(640), 40 + 8 + 40);
        QCOMPARE(layout->heightForWidth(300), 5 * 40 + 4 * 8);           // too narrow for two: one under the other
        QCOMPARE(layout->columnsFor(640), 3);
        QCOMPARE(layout->columnsFor(300), 1);
        QCOMPARE(layout->columnsFor(5000), 5);                           // never more columns than items
    }

    void columnsCanRunDownwardsLikeAnIndex() {
        QWidget box;
        ColumnsLayout* layout = new ColumnsLayout(&box, 200, 12, 8);
        layout->setDownwards(true);
        QList<QWidget*> items;
        for (int i = 0; i < 5; i++) { QWidget* w = new QWidget; w->setFixedHeight(40); items << w; layout->addWidget(w); }
        box.resize(424, layout->heightForWidth(424));                    // two columns: three items, then two
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QCOMPARE(items[1]->x(), items[0]->x());
        QVERIFY(items[1]->y() > items[0]->y());
        QCOMPARE(items[2]->x(), items[0]->x());
        QVERIFY(items[3]->x() > items[0]->x());
        QCOMPARE(items[3]->y(), items[0]->y());
        QCOMPARE(layout->heightForWidth(424), 3 * 40 + 2 * 8);
    }

    void columnsGrowWithWhatIsInThem() {
        QWidget box;
        ColumnsLayout* layout = new ColumnsLayout(&box, 300, 20, 16);
        QLabel* text = makeLabel("A SENTENCE LONG ENOUGH THAT IT HAS TO BE BROKEN OVER SEVERAL LINES WHEN ITS COLUMN IS NARROW.", 15, false, Tone::Primary, true);
        QWidget* block = new QWidget;
        block->setFixedHeight(30);
        layout->addWidget(text);
        layout->addWidget(block);
        const int beside = layout->heightForWidth(700), stacked = layout->heightForWidth(320);
        QVERIFY(beside >= text->heightForWidth(340));                    // a row is as tall as its tallest item
        QVERIFY(stacked > text->heightForWidth(320) + 30);
        QCOMPARE(layout->columnsFor(700), 2);
        layout->setMostColumns(1);
        QCOMPARE(layout->columnsFor(700), 1);
    }

    void metersFillToTheirShare() {
        MeterRow row;
        row.setMeters({{.60, "60%", "SPOT 1"}, {.92, "92%", "ANY OF THE THREE SPOTS"}, {.22, "22%", "JUST GUESSING THE MIDDLE OF RING 2"}}, 2);
        row.resize(660, row.heightForWidth(660));
        QCOMPARE(row.count(), 3);
        for (int i = 0; i < 3; i++) {
            const double share = i == 0 ? .60 : i == 1 ? .92 : .22;
            QVERIFY(std::abs(row.fillRect(i).width() / row.trackRect(i).width() - share) < .005);
            QCOMPARE(row.fillRect(i).left(), row.trackRect(i).left());
        }
        const QImage shot = picture(row);
        QVERIFY(reddish(shot.pixelColor(row.fillRect(0).center().toPoint())));
        // the comparison figure stands back: its meter is gray, not red
        QVERIFY(!reddish(shot.pixelColor(row.fillRect(2).center().toPoint())));
        // narrow, the three stand under one another
        QVERIFY(row.heightForWidth(300) > row.heightForWidth(660) * 1.5);
    }

    // ---- Small parts

    void aBadgeIsARedSquareWithABlackNumber() {
        Badge badge(1, 38);
        QCOMPARE(badge.size(), QSize(38, 38));
        const QImage shot = picture(badge);
        QVERIFY(reddish(shot.pixelColor(2, 2)));
        QVERIFY(reddish(shot.pixelColor(35, 35)));
        QVERIFY(count(shot, blackish) > 30);
        QCOMPARE(badge.accessibleName(), QString("Spot 1"));
    }

    void theLegendBoxesAreALighterAndADarkerRed() {
        Swatch half(Swatch::Half), most(Swatch::Most);
        const QColor a = picture(half).pixelColor(half.width() / 2, half.height() / 2);
        const QColor b = picture(most).pixelColor(most.width() / 2, most.height() / 2);
        QVERIFY(a.red() > b.red() + 50);
        QVERIFY(a.green() < 40 && a.blue() < 40 && b.green() < 40 && b.blue() < 40);
        QVERIFY(b.red() > 50);
    }

    void labelsWearTheirTone() {
        QLabel* plain = makeLabel("ENERGY BANK", 34, true);
        QLabel* small = makeLabel("60 M NORTH-WEST OF CENTER", 13, false, Tone::Secondary);
        QCOMPARE(plain->font().pixelSize(), 34);
        QVERIFY(plain->font().bold());
        QCOMPARE(small->font().pixelSize(), 13);
        const QImage a = picture(*plain), b = picture(*small);
        QVERIFY(count(a, whitish) > 200);
        QCOMPARE(count(b, whitish), 0);                                  // gray
        int gray = 0;
        for (int y = 0; y < b.height(); y++) for (int x = 0; x < b.width(); x++) { const QColor c = b.pixelColor(x, y); gray += c.red() > 140 && c.red() < 180 && c.red() == c.green(); }
        QVERIFY(gray > 40);
        delete plain;
        delete small;
    }

    void settingsControlsKeepTheirValues() {
        CheckBox box("Enable Overlay");
        QCOMPARE(box.text(), QString("Enable Overlay"));
        box.setChecked(true);
        box.resize(box.sizeHint());
        QImage shot = picture(box);
        QVERIFY2(count(shot, reddish) > 80, "a red box when ticked");
        QTest::mouseClick(&box, Qt::LeftButton, Qt::NoModifier, QPoint(8, box.height() / 2));
        QVERIFY(!box.isChecked());
        shot = painted(box);
        QVERIFY(count(shot, reddish) < 20);

        Slider slider;
        slider.setRange(0, 100);
        slider.setValue(70);
        slider.resize(300, slider.sizeHint().height());
        shot = picture(slider);
        const int y = shot.height() / 2;
        QVERIFY(reddish(shot.pixelColor(60, y)));                        // filled up to the handle
        QVERIFY(!reddish(shot.pixelColor(280, y)));
        QTest::keyClick(&slider, Qt::Key_Right);
        QCOMPARE(slider.value(), 71);
        QTest::keyClick(&slider, Qt::Key_End);
        QCOMPARE(slider.value(), 100);
    }

    void theWheelScrollsThePageAndChangesNoSetting() {
        // what the controls sit on: it counts the turns of the wheel that reach it
        class Page : public QWidget {
        public:
            int turns = 0;
        protected:
            void wheelEvent(QWheelEvent* e) override { turns++; e->accept(); }
        } page;
        QVBoxLayout column(&page);
        ComboBox box;
        box.addItems({"E-DISTRICT", "OLYMPUS", "BROKEN MOON"});
        box.setCurrentIndex(1);
        Slider slider;
        slider.setRange(0, 100);
        slider.setValue(70);
        column.addWidget(&box);
        column.addWidget(&slider);
        picture(page);
        for (QWidget* control : QList<QWidget*>{&box, &slider}) {
            const QPoint middle = control->rect().center();
            for (int turn : {-120, 120}) {
                QWheelEvent wheel(middle, control->mapToGlobal(middle), QPoint(), QPoint(0, turn), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QSpontaneKeyEvent::setSpontaneous(&wheel);   // as if from the mouse: only then does Qt pass it on to the page
                page.turns = 0;
                control->clearFocus();
                qApp->notify(control, &wheel);
                QCOMPARE(box.currentIndex(), 1);
                QCOMPARE(slider.value(), 70);
                QCOMPARE(page.turns, 1);
                QVERIFY(!control->hasFocus());
            }
        }
        // the keyboard still works on both
        QTest::keyClick(&box, Qt::Key_Down);
        QCOMPARE(box.currentIndex(), 2);
        QTest::keyClick(&slider, Qt::Key_Right);
        QCOMPARE(slider.value(), 71);
    }

    void nothingIsYellow() {
        Button filled("UPLOAD SCREENSHOT", Button::Filled), outlined("TAP THE MAP", Button::Outlined), choice("OLYMPUS", Button::Choice);
        RingCard card(2);
        card.setCaption("SPOT 1 IS RIGHT 60% OF THE TIME, TO WITHIN 150 M");
        card.resize(240, card.heightForWidth(240));
        WarningPanel panel;
        panel.setText("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.");
        BarChart chart;
        chart.setBars({{.48, "48%", "ENERGY BANK"}, {.52, "52%", "ELSEWHERE"}});
        chart.resize(520, chart.heightForWidth(520));
        MeterRow row;
        row.setMeters({{.60, "60%", "SPOT 1"}, {.92, "92%", "ANY OF THE THREE SPOTS"}, {.22, "22%", "JUST GUESSING"}}, 2);
        row.resize(660, row.heightForWidth(660));
        Badge badge(2, 26);
        Swatch half(Swatch::Half), most(Swatch::Most);
        CheckBox box("Enable Overlay");
        box.setChecked(true);
        Slider slider;
        slider.setValue(70);
        for (QWidget* w : QList<QWidget*>{&filled, &outlined, &choice, &card, &panel, &chart, &row, &badge, &half, &most, &box, &slider})
            QCOMPARE(yellow(picture(*w)), 0);
    }
};

QTEST_MAIN(TestWidgets)
#include "tst_widgets.moc"
