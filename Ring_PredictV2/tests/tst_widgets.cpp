// The app's own controls: what they look like in each state and what they do.
#include <cmath>
#include <memory>

#include <QtTest>

#include <QApplication>
#include <QFontInfo>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {

bool reddish(const QColor& c) { return c.red() > 200 && c.green() < 110 && c.blue() < 110; }
bool grayish(const QColor& c) { return c.red() == c.green() && c.green() == c.blue(); }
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

    // ---- A line of text

    void aLineOfTextStandsWhereItIsToldTo() {
        // from the first to the last bright column
        const auto drawn = [](const QString& text, Qt::Alignment across) {
            QImage flat(200, 30, QImage::Format_RGB32);
            flat.fill(Qt::black);
            QPainter p(&flat);
            p.setFont(Theme::font(15));
            p.setPen(Qt::white);
            paintLine(p, QRectF(20, 0, 160, 30), text, across);
            p.end();
            int first = -1, last = -1;
            for (int x = 0; x < flat.width(); x++) for (int y = 0; y < flat.height(); y++)
                if (flat.pixelColor(x, y).lightness() > 60) { if (first < 0) first = x; last = x; break; }
            return std::pair(first, last);
        };
        const auto left = drawn("16.7%", Qt::AlignLeft), right = drawn("16.7%", Qt::AlignRight), middle = drawn("16.7%", Qt::AlignHCenter);
        QVERIFY(left.first >= 20 && left.first <= 23);
        QVERIFY2(right.second >= 176 && right.second <= 180, qPrintable(QString::number(right.second)));
        QVERIFY(std::abs((middle.first + middle.second) / 2 - 100) <= 2);
        QCOMPARE(right.second - right.first, left.second - left.first);
        const auto cut = drawn("Between Shipyard Arcade and Humbert Labs", Qt::AlignLeft);
        QVERIFY(cut.second > 150 && cut.second <= 181);                  // too long: it ends in dots, inside its place
    }

    // ---- Buttons

    void aFilledButtonIsRedWithWhiteText() {
        Button b("UPLOAD SCREENSHOT", Button::Filled);
        b.resize(b.sizeHint());
        const QImage shot = picture(b);
        QCOMPARE(shot.pixelColor(4, shot.height() / 2), colors().accentFill);
        QCOMPARE(shot.pixelColor(shot.width() / 2, 2), colors().accentFill);
        QVERIFY(count(shot, whitish) > 150);                             // the letters
    }

    void anOutlinedButtonIsARedLineAroundWhiteText() {
        Button b("TAP THE MAP", Button::Outlined);
        b.resize(b.sizeHint());
        const QImage shot = picture(b);
        QVERIFY(reddish(shot.pixelColor(0, shot.height() / 2)));
        QVERIFY(reddish(shot.pixelColor(shot.width() / 2, 0)));
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().background);
        QVERIFY(count(shot, whitish) > 100);
    }

    // For what is not the main thing on a page: no red at all
    void aQuietButtonIsGray() {
        Button b("Import Data...", Button::Quiet);
        b.resize(b.sizeHint());
        const QImage shot = picture(b);
        QCOMPARE(shot.pixelColor(4, shot.height() / 2), colors().raised);
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().outline);
        QVERIFY(count(shot, whitish) > 60);
        QCOMPARE(count(shot, grayish), shot.width() * shot.height());
    }

    void controlsHaveRoundedCorners() {
        Button filled("UPLOAD SCREENSHOT", Button::Filled), outlined("TAP THE MAP", Button::Outlined), quiet("CLOSE", Button::Quiet), choice("OLYMPUS", Button::Choice);
        choice.setChecked(true);
        RingCard card(2);
        card.setChecked(true);
        card.resize(240, card.heightForWidth(240));
        ComboBox box;
        box.addItem("E-DISTRICT");
        for (QWidget* w : QList<QWidget*>{&filled, &outlined, &quiet, &choice, &card, &box}) {
            if (w != &card) w->resize(w->sizeHint());
            const QImage shot = picture(*w);
            for (const QPoint& corner : {QPoint(0, 0), QPoint(shot.width() - 1, 0), QPoint(0, shot.height() - 1), QPoint(shot.width() - 1, shot.height() - 1)})
                QVERIFY2(shot.pixelColor(corner).lightness() < 40, qPrintable(w->metaObject()->className() + QString(" ") + shot.pixelColor(corner).name()));
        }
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
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().background);
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().outline);            // at rest: a gray line around it
        QCOMPARE(count(shot, reddish), 0);
        b.setChecked(true);
        shot = painted(b);
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().accentFill);
        QVERIFY(count(shot, whitish) > 60);
    }

    void theOpenPageInTheNavigationBarIsWhiteOverARedMark() {
        Button b("Maps", Button::Nav);
        b.resize(b.sizeHint());
        QImage shot = picture(b);
        QCOMPARE(count(shot, whitish), 0);                               // gray letters
        QCOMPARE(count(shot, reddish), 0);
        b.setChecked(true);
        shot = painted(b);
        QVERIFY(count(shot, whitish) > 30);
        QVERIFY(reddish(shot.pixelColor(shot.width() / 2, shot.height() - 2)));       // the mark, along the bottom
        QCOMPARE(count(shot.copy(0, 0, shot.width(), shot.height() - 6), reddish), 0);
    }

    void buttonsWorkFromTheKeyboard() {
        Button b("FIRST", Button::Outlined);
        RingCard card(4);
        CheckBox box("Enable Overlay");
        for (QAbstractButton* pressed : QList<QAbstractButton*>{&b, &card, &box}) {
            QSignalSpy clicked(pressed, &QAbstractButton::clicked);
            for (int key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
                clicked.clear();
                QTest::keyClick(pressed, Qt::Key(key));
                QVERIFY2(clicked.count() == 1, pressed->metaObject()->className());
            }
            // however long Enter is held, it is one press
            clicked.clear();
            QTest::keyPress(pressed, Qt::Key_Return);
            for (int i = 0; i < 3; i++) {
                QKeyEvent again(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);
                QApplication::sendEvent(pressed, &again);
            }
            QTest::keyRelease(pressed, Qt::Key_Return);
            QVERIFY2(clicked.count() == 1, pressed->metaObject()->className());
        }
    }

    // A white frame shows where the keyboard is, to those who move with the keyboard. After a click there is none.
    void everyControlShowsWhereTheKeyboardIs() {
        ComboBox* list = new ComboBox;
        list->addItem("E-DISTRICT");
        const QList<QWidget*> controls{new Button("FIRST", Button::Outlined), new Button("Home", Button::Nav), new RingCard(3), new CheckBox("Enable Overlay"), new Slider, list};
        QWidget window;
        QVBoxLayout* down = new QVBoxLayout(&window);
        for (QWidget* w : controls) down->addWidget(w);
        Button* last = new Button("LAST", Button::Quiet);
        down->addWidget(last);
        window.move(400, 300);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        // the frame's upper edge: a row that is white nearly from one end to the other
        const auto framed = [](QWidget& w) {
            const QImage shot = painted(w);
            for (int y = 0; y < shot.height() / 2; y++) {
                int white = 0;
                for (int x = 0; x < shot.width(); x++) white += whitish(shot.pixelColor(x, y));
                if (white > shot.width() / 2) return true;
            }
            return false;
        };
        QTest::mouseClick(last, Qt::LeftButton);
        for (QWidget* w : controls) {
            const char* what = w->metaObject()->className();
            QVERIFY2(!framed(*w), what);
            QTest::keyClick(&window, Qt::Key_Tab);                       // from the last one round to the first
            QVERIFY2(w->hasFocus(), what);
            QVERIFY2(framed(*w), what);
        }
        for (QWidget* w : controls) {
            const char* what = w->metaObject()->className();
            QTest::keyClick(&window, Qt::Key_Tab);
            QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, QPoint(6, w->height() / 2));
            if (w == list) list->hidePopup();
            QTest::mouseRelease(w, Qt::LeftButton, Qt::NoModifier, QPoint(6, w->height() / 2));
            QVERIFY2(w->hasFocus(), what);
            QVERIFY2(!framed(*w), what);
        }
    }

    void whatCanBePressedLightsUpAndShowsTheHand() {
        ComboBox box;
        box.addItem("E-DISTRICT");
        Button filled("UPLOAD SCREENSHOT", Button::Filled), outlined("TAP THE MAP", Button::Outlined), quiet("CLOSE", Button::Quiet), choice("OLYMPUS", Button::Choice);
        RingCard card(2);
        CheckBox check("Enable Overlay");
        for (QWidget* w : QList<QWidget*>{&filled, &outlined, &quiet, &choice, &card, &check, &box}) {
            const char* what = w->metaObject()->className();
            w->resize(w->sizeHint());
            const QImage rest = picture(*w);
            QCOMPARE(w->cursor().shape(), Qt::PointingHandCursor);
            w->setAttribute(Qt::WA_UnderMouse);                          // what Qt notes when the pointer comes
            QVERIFY2(painted(*w) != rest, what);
            w->setAttribute(Qt::WA_UnderMouse, false);
            QVERIFY2(painted(*w) == rest, what);
            QVERIFY2(w->testAttribute(Qt::WA_Hover), what);              // so that it is painted anew when that happens
        }
        filled.setEnabled(false);                                        // nothing to press
        QCOMPARE(filled.cursor().shape(), Qt::ArrowCursor);
        filled.setEnabled(true);
        QCOMPARE(filled.cursor().shape(), Qt::PointingHandCursor);
    }

    // ---- Ring cards

    void aRingCardShowsItsRingAndFillsWhenSelected() {
        RingCard card(3);
        QCOMPARE(card.ring(), 3);
        QCOMPARE(card.text(), QString("RING 3"));
        QVERIFY(card.isCheckable());
        card.setCaption("Right 51% of the time, within 50 m");
        card.resize(240, card.heightForWidth(240));
        QImage shot = picture(card);
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().outline);
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().surface);
        QVERIFY(count(shot, whitish) > 60);
        card.setChecked(true);
        shot = painted(card);
        QCOMPARE(shot.pixelColor(6, shot.height() / 2), colors().accentFill);
        QVERIFY(count(shot, whitish) > 200);                             // everything on it is white
        QCOMPARE(card.accessibleName(), QString("RING 3. Right 51% of the time, within 50 m"));
        card.setCaption(QString());
        QCOMPARE(card.accessibleName(), QString("RING 3"));
    }

    // Walking in from the icon's left edge to its middle crosses several circle lines; this card's own is the red one
    void aRingCardHasConcentricCircles() {
        QList<int> own;
        for (int ring : {2, 3, 4}) {
            RingCard card(ring);
            card.resize(240, card.heightForWidth(240));
            const QImage shot = picture(card);
            const QRect icon = card.iconRect();
            QVERIFY(icon.width() >= 28);
            int lines = 0, red = -1;
            bool on = false;
            for (int x = icon.left(); x <= icon.center().x(); x++) {
                const QColor c = shot.pixelColor(x, icon.center().y());
                const bool lit = c.red() > 70 || c.green() > 70 || c.blue() > 70;
                if (lit && !on) lines++;
                if (reddish(c) && red < 0) red = x - icon.left();
                on = lit;
            }
            QVERIFY2(lines >= 3, qPrintable(QString::number(lines)));
            QVERIFY(red >= 0);
            own << red;
        }
        QVERIFY(own[0] < own[1] && own[1] < own[2]);                     // the later the ring, the smaller its circle
    }

    // Once the player has put a ring on the map, its middle is known
    void aPlacedRingHasItsMiddleMarked() {
        RingCard card(2);
        card.resize(240, card.heightForWidth(240));
        const QImage before = picture(card);
        card.setPlaced(true);
        QVERIFY(card.isPlaced());
        const QImage after = painted(card);
        const QPoint middle = card.iconRect().center() + QPoint(1, 1);
        QCOMPARE(before.pixelColor(middle), colors().surface);
        QVERIFY(after.pixelColor(middle) != colors().surface);
    }

    void aRingCardGrowsWithItsCaption() {
        RingCard card(2);
        card.setCaption("Placed");
        const int low = card.heightForWidth(220);
        card.setCaption("Placed between Shipyard Arcade and Humbert Labs, near the edge of the map");
        QVERIFY(card.heightForWidth(220) > low);
        QCOMPARE(card.caption(), QString("Placed between Shipyard Arcade and Humbert Labs, near the edge of the map"));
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

    void theWarningPanelIsWhiteTextInARedFrame() {
        WarningPanel panel;
        panel.setText("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.");
        panel.resize(420, panel.heightForWidth(420));
        const QImage shot = picture(panel);
        QVERIFY(reddish(shot.pixelColor(0, shot.height() / 2)));
        QVERIFY(reddish(shot.pixelColor(shot.width() / 2, shot.height() - 1)));
        const QColor ground = shot.pixelColor(shot.width() - 6, shot.height() / 2);
        QVERIFY(ground.red() > 20 && ground.green() == 0 && ground.blue() == 0);      // a dark red, not the page's black
        QVERIFY(Theme::contrast(colors().text, ground) > 7);
        QVERIFY(count(shot, whitish) > 400);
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
        QVERIFY(reddish(shot.pixelColor(1, shot.height() / 2)));          // a red line in front of a problem
        QVERIFY(count(shot, whitish) > 40);                              // and the words stay white
        notice->say(QString());
        QVERIFY(!notice->isVisible());
        QVERIFY(!notice->isProblem());
    }

    // ---- Charts

    void barsAreAsLongAsTheirShares() {
        BarChart chart;
        chart.setBars({{.48, "48%", "Energy Bank"}, {.24, "24%", "City Hall"}, {.12, "12%", "Galleria"}, {.16, "16%", "Elsewhere"}});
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
        // square where every bar starts, rounded where it ends
        QVERIFY(reddish(shot.pixelColor(a.topLeft().toPoint())));
        QVERIFY(!reddish(shot.pixelColor(a.topRight().toPoint() - QPoint(1, 0))));
        // what is left over is no location: a dim red, not the bright one
        const QColor rest = shot.pixelColor(chart.barRect(3).center().toPoint());
        QCOMPARE(rest, colors().accentInactive);
    }

    void aBarChartSaysWhatEachRowIs() {
        BarChart chart;
        chart.setBars({{.48, "48%", "Energy Bank"}, {.52, "52%", "Elsewhere"}});
        chart.resize(520, chart.heightForWidth(520));
        QCOMPARE(chart.rowText(0), QString("Energy Bank: 48%"));
        QCOMPARE(chart.rowAt(chart.barRect(1).center().toPoint()), 1);
        QCOMPARE(chart.rowAt(QPoint(5, 2000)), -1);
        QVERIFY(chart.accessibleDescription().contains("Energy Bank: 48%"));
        QVERIFY(chart.accessibleDescription().contains("Elsewhere: 52%"));
        chart.setBars({});
        QCOMPARE(chart.rows(), 0);
    }

    void aBarChartCanMarkOneRowAsTheComparison() {
        BarChart chart;
        chart.setBars({{.167, "16.7%", "Energy Bank"}, {.05, "5.0%", "Even split"}}, 1);
        chart.resize(520, chart.heightForWidth(520));
        const QImage shot = picture(chart);
        QVERIFY(reddish(shot.pixelColor(chart.barRect(0).center().toPoint())));
        const QColor other = shot.pixelColor(chart.barRect(1).center().toPoint());
        QVERIFY(!reddish(other));
        QCOMPARE(other, colors().textSecondary);                         // gray: it is there to be compared with
        chart.setUnit("of the games");
        QCOMPARE(chart.tipText(0), QString("Energy Bank: 16.7% of the games"));
    }

    // ---- Items in a row that wrap like words

    void flowingItemsWrapLikeWords() {
        QWidget box;
        FlowLayout* layout = new FlowLayout(&box, 12, 6);
        QList<QWidget*> items;
        for (int i = 0; i < 4; i++) { QWidget* w = new QWidget; w->setFixedSize(100, i == 1 ? 30 : 20); items << w; layout->addWidget(w); }
        items[2]->hide();
        QCOMPARE(layout->heightForWidth(400), 30);                       // one line, and no gap for the hidden one
        QCOMPARE(layout->sizeHint(), QSize(3 * 100 + 2 * 12, 30));
        QCOMPARE(layout->heightForWidth(230), 30 + 6 + 20);              // two and one
        QCOMPARE(layout->heightForWidth(90), 20 + 6 + 30 + 6 + 20);      // narrower than an item: one a line
        box.resize(230, layout->heightForWidth(230));
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QCOMPARE(items[0]->pos(), QPoint(0, 0));
        QCOMPARE(items[1]->pos(), QPoint(112, 0));
        QCOMPARE(items[3]->pos(), QPoint(0, 36));                        // below the taller of the two
    }

    // ---- Columns

    void aHiddenItemTakesNoColumn() {
        QWidget box;
        ColumnsLayout* layout = new ColumnsLayout(&box, 200, 12, 8);
        QList<QWidget*> items;
        for (int i = 0; i < 3; i++) { QWidget* w = new QWidget; w->setFixedHeight(40); items << w; layout->addWidget(w); }
        items[1]->hide();
        box.resize(424, 40);
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QCOMPARE(layout->columnsFor(5000), 2);
        QCOMPARE(layout->heightForWidth(424), 40);
        QCOMPARE(items[2]->pos(), QPoint(206 + 12, 0));                  // where the hidden one would have been
    }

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
        MeterList list;
        list.setMeters({{.60, "60%", "Spot 1"}, {.92, "92%", "Any of the three spots"}, {.22, "22%", "Just guessing the middle of Ring 2"}}, 2);
        list.resize(340, list.heightForWidth(340));
        QCOMPARE(list.count(), 3);
        for (int i = 0; i < 3; i++) {
            const double share = i == 0 ? .60 : i == 1 ? .92 : .22;
            QVERIFY(std::abs(list.fillRect(i).width() / list.trackRect(i).width() - share) < .005);
            QCOMPARE(list.fillRect(i).left(), list.trackRect(i).left());
            QCOMPARE(list.trackRect(i).width(), list.trackRect(0).width());           // one scale for all three
            if (i) QVERIFY(list.trackRect(i).top() > list.trackRect(i - 1).bottom() + 20);
        }
        const QImage shot = picture(list);
        QVERIFY(reddish(shot.pixelColor(list.fillRect(0).center().toPoint())));
        // the comparison figure stands back: its meter is gray, not red
        QCOMPARE(shot.pixelColor(list.fillRect(2).center().toPoint()), colors().textSecondary);
        QVERIFY(list.accessibleName().contains("Any of the three spots: 92%"));
    }

    void aLabelTooLongForItsMeterWraps() {
        MeterList list;
        const QString label = "Just guessing the middle of Ring 2, every time, on every map";
        list.setMeters({{.22, "22%", label}});
        QVERIFY(list.heightForWidth(180) > list.heightForWidth(700) + 10);
        // it has only the room beside the figure
        const int letters = QFontMetrics(Theme::font(14)).horizontalAdvance(label);
        QVERIFY(list.heightForWidth(letters + 10) > list.heightForWidth(700) + 10);
    }

    // ---- The gauge: a ring that closes with the odds

    static QPoint onTheRing(const RingGauge& gauge, double turn) {       // a point on its line, that far around from the top
        const QRectF line = gauge.lineRect();
        const double a = turn * 2 * M_PI;
        return QPointF(line.center().x() + std::sin(a) * line.width() / 2, line.center().y() - std::cos(a) * line.height() / 2).toPoint();
    }

    void theGaugeFillsClockwiseToTheShare() {
        RingGauge gauge(160);
        QCOMPARE(gauge.size(), QSize(160, 160));
        gauge.setShare(.25, "25%");
        QCOMPARE(gauge.text(), QString("25%"));
        QImage shot = picture(gauge);
        for (double turn : {.02, .10, .20}) QVERIFY2(reddish(shot.pixelColor(onTheRing(gauge, turn))), qPrintable(QString::number(turn)));
        for (double turn : {.30, .50, .75, .97}) QVERIFY2(!reddish(shot.pixelColor(onTheRing(gauge, turn))), qPrintable(QString::number(turn)));
        gauge.setShare(.75, "75%");
        shot = painted(gauge);
        for (double turn : {.02, .30, .50, .70}) QVERIFY(reddish(shot.pixelColor(onTheRing(gauge, turn))));
        for (double turn : {.80, .97}) QVERIFY(!reddish(shot.pixelColor(onTheRing(gauge, turn))));
        // what is not filled is a dim red all around, so that a small share still reads as a part of a ring
        const QColor rest = shot.pixelColor(onTheRing(gauge, .9));
        QVERIFY(rest.red() > 40 && rest.red() < 140 && rest.green() < 20 && rest.blue() < 20);
        QVERIFY(count(shot.copy(40, 40, 80, 80), whitish) > 200);        // the figure in the middle
        QVERIFY(gauge.accessibleName().contains("75%"));
    }

    void theGaugeTakesEveryShare() {
        RingGauge gauge(120);
        gauge.setShare(0, "0%");
        QImage shot = picture(gauge);
        QCOMPARE(count(shot, reddish), 0);
        gauge.setShare(1, "100%");
        shot = painted(gauge);
        for (double turn : {.01, .25, .5, .75, .99}) QVERIFY(reddish(shot.pixelColor(onTheRing(gauge, turn))));
        gauge.setShare(7, "700%");                                       // nonsense stays inside the ring
        QCOMPARE(count(painted(gauge), reddish), count(shot, reddish));
    }

    // The figure is as big as the ring allows and never touches it
    void theGaugesFigureStaysInsideTheRing() {
        for (int side : {60, 110, 160}) for (const char* text : {"8%", "43%", "100%"}) {
            RingGauge gauge(side);
            gauge.setShare(0, text);
            const QImage shot = picture(gauge);
            const double inner = gauge.lineRect().width() / 2 - gauge.thickness() / 2;
            const QPointF middle = gauge.lineRect().center();
            int bright = 0;
            for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
                if (!whitish(shot.pixelColor(x, y))) continue;
                bright++;
                QVERIFY2(std::hypot(x + .5 - middle.x(), y + .5 - middle.y()) < inner - 1, qPrintable(QString("%1 at %2").arg(text).arg(side)));
            }
            QVERIFY(bright > 20);
        }
    }

    // ---- Cards

    void aCardIsALighterPanelWithItsHeading() {
        Card card("ODDS BY LOCATION");
        QCOMPARE(card.heading(), QString("ODDS BY LOCATION"));
        card.inside()->addWidget(makeLabel("Energy Bank", 15));
        card.resize(300, card.sizeHint().height());
        const QImage shot = picture(card);
        QCOMPARE(shot.pixelColor(0, shot.height() / 2), colors().line);
        QCOMPARE(shot.pixelColor(5, shot.height() / 2), colors().surface);
        QVERIFY(shot.pixelColor(0, 0).lightness() < 20);                 // rounded
        const QList<QLabel*> labels = card.findChildren<QLabel*>();
        QCOMPARE(labels.size(), 2);
        QVERIFY(labels[0]->y() < labels[1]->y());
        QVERIFY(labels[0]->x() >= 12);
        card.setHeading("HOW OFTEN IT'S RIGHT");
        QCOMPARE(labels[0]->text(), QString("HOW OFTEN IT'S RIGHT"));
        // a card that waits for an answer stands out
        card.setAsking(true);
        QVERIFY(reddish(painted(card).pixelColor(0, shot.height() / 2)));
    }

    void aCardWithoutAHeadingLeavesNoGapForIt() {
        Card plain, headed("DATA");
        plain.inside()->addWidget(makeLabel("Energy Bank", 15));
        headed.inside()->addWidget(makeLabel("Energy Bank", 15));
        QVERIFY(plain.sizeHint().height() + 15 < headed.sizeHint().height());
    }

    // What lies in a card shows the card's gray behind it, not a black box of its own
    void whatIsInACardLetsItShowThrough() {
        Card card;
        QWidget* block = new QWidget;
        QVBoxLayout* v = new QVBoxLayout(block);
        v->addWidget(makeLabel("Energy Bank", 15));
        v->addWidget(new QWidget);
        card.inside()->addWidget(block);
        card.resize(300, 120);
        const QImage shot = picture(card);
        QCOMPARE(shot.pixelColor(card.width() / 2, card.height() - 30), colors().surface);
        QCOMPARE(shot.pixelColor(block->mapTo(&card, QPoint(2, 2))), colors().surface);
    }

    // ---- The hotkeys, as keys

    void keyHintsShowEachKeyAndWhatItDoes() {
        KeyHints hints;
        hints.setHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
        QCOMPARE(hints.accessibleName(), QString("In a match: ALT+Z: Read the map off your screen. ALT+Y: Show or hide the overlay."));
        QCOMPARE(hints.count(), 2);
        hints.resize(700, hints.heightForWidth(700));
        const QImage shot = picture(hints);
        const QRectF a = hints.keyRect(0), b = hints.keyRect(1);
        QCOMPARE(a.top(), b.top());                                      // room for both on one line
        QVERIFY(b.left() > a.right() + 40);
        for (const QRectF& key : {a, b}) {
            QCOMPARE(shot.pixelColor(QPointF(key.left(), key.center().y()).toPoint()), colors().outline);
            QCOMPARE(shot.pixelColor(QPointF(key.left() + 3, key.center().y()).toPoint()), colors().raised);
        }
        QVERIFY(hints.heightForWidth(260) > hints.heightForWidth(700));  // one under the other
        hints.setHints(QString(), {});
        QCOMPARE(hints.count(), 0);
        QCOMPARE(hints.heightForWidth(700), 0);
    }

    // ---- Small parts

    void aBadgeIsARedTileWithAWhiteNumber() {
        Badge badge(1, 38);
        QCOMPARE(badge.size(), QSize(38, 38));
        const QImage shot = picture(badge);
        QCOMPARE(shot.pixelColor(3, 19), colors().accentFill);
        QCOMPARE(shot.pixelColor(34, 19), colors().accentFill);
        QVERIFY(shot.pixelColor(0, 0).lightness() < 40);                 // rounded
        QVERIFY(count(shot, whitish) > 25);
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
        std::unique_ptr<QLabel> plain(makeHeading("ENERGY BANK", 34)), small(makeLabel("60 m north-west of center", 13, false, Tone::Secondary));
        QCOMPARE(plain->font().pixelSize(), 34);
        QCOMPARE(QFontInfo(plain->font()).family(), QString("Barlow Semi Condensed"));
        QCOMPARE(small->font().pixelSize(), 13);
        QCOMPARE(QFontInfo(small->font()).family(), QString("Barlow"));
        const QImage a = picture(*plain), b = picture(*small);
        QVERIFY(count(a, whitish) > 200);
        QCOMPARE(count(b, whitish), 0);                                  // gray
        int gray = 0;
        for (int y = 0; y < b.height(); y++) for (int x = 0; x < b.width(); x++) { const QColor c = b.pixelColor(x, y); gray += c.red() > 130 && c.red() < 180 && c.red() == c.green(); }
        QVERIFY2(gray > 40, qPrintable(QString::number(gray)));
    }

    void settingsControlsKeepTheirValues() {
        CheckBox box("Enable Overlay");
        QCOMPARE(box.text(), QString("Enable Overlay"));
        box.setChecked(true);
        box.resize(box.sizeHint());
        QImage shot = picture(box);
        QVERIFY2(count(shot, reddish) > 80, "a red box when ticked");
        QVERIFY2(reddish(shot.pixelColor(0, shot.height() / 2)), "it starts at the edge, in line with what stands above and below it");
        QCOMPARE(box.font(), Theme::font(16));                           // the size of the other settings' names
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

    void theSliderGoesWhereItIsClickedAndDragged() {
        Slider slider;
        slider.setRange(0, 100);
        slider.setValue(70);
        slider.resize(318, slider.sizeHint().height());                  // the handle's middle runs from 9 to 309
        picture(slider);
        const int y = slider.height() / 2;
        QTest::mousePress(&slider, Qt::LeftButton, Qt::NoModifier, QPoint(159, y));
        QCOMPARE(slider.value(), 50);
        QTest::mouseMove(&slider, QPoint(69, y));
        QCOMPARE(slider.value(), 20);
        QTest::mouseMove(&slider, QPoint(900, y));                       // past its end
        QCOMPARE(slider.value(), 100);
        QTest::mouseRelease(&slider, Qt::LeftButton, Qt::NoModifier, QPoint(9, y));
        QTest::mouseMove(&slider, QPoint(69, y));                        // let go: it stays
        QCOMPARE(slider.value(), 100);
        QTest::mouseClick(&slider, Qt::RightButton, Qt::NoModifier, QPoint(159, y));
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
        Button filled("UPLOAD SCREENSHOT", Button::Filled), outlined("TAP THE MAP", Button::Outlined), quiet("CLOSE", Button::Quiet), choice("OLYMPUS", Button::Choice);
        RingCard card(2);
        card.setCaption("Right 60% of the time, within 150 m");
        card.resize(240, card.heightForWidth(240));
        WarningPanel panel;
        panel.setText("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.");
        BarChart chart;
        chart.setBars({{.48, "48%", "Energy Bank"}, {.52, "52%", "Elsewhere"}});
        chart.resize(520, chart.heightForWidth(520));
        MeterList list;
        list.setMeters({{.60, "60%", "Spot 1"}, {.92, "92%", "Any of the three spots"}, {.22, "22%", "Just guessing"}}, 2);
        list.resize(340, list.heightForWidth(340));
        RingGauge gauge(148);
        gauge.setShare(.43, "43%");
        KeyHints hints;
        hints.setHints("In a match", {{"ALT+Z", "Read the map off your screen"}});
        hints.resize(500, hints.heightForWidth(500));
        Badge badge(2, 26);
        Swatch half(Swatch::Half), most(Swatch::Most);
        CheckBox box("Enable Overlay");
        box.setChecked(true);
        Slider slider;
        slider.setValue(70);
        for (QWidget* w : QList<QWidget*>{&filled, &outlined, &quiet, &choice, &card, &panel, &chart, &list, &gauge, &hints, &badge, &half, &most, &box, &slider})
            QCOMPARE(yellow(picture(*w)), 0);
    }
};

QTEST_MAIN(TestWidgets)
#include "tst_widgets.moc"
