// The app's own controls. They paint themselves from the theme's colors, so one look runs through every page: gray
// cards on black, red for the main action, for what is selected and for where a ring ends, white and gray for what
// is read.
#pragma once

#include <QAbstractButton>
#include <QComboBox>
#include <QLabel>
#include <QLayout>
#include <QList>
#include <QRectF>
#include <QSlider>
#include <QWidget>

#include "GameState.h"
#include "Theme.h"

class QPainter;
class QScrollArea;
class QVBoxLayout;

namespace rp {

// A layout that stacks what it is given inside a widget, without margins
QVBoxLayout* stacked(QWidget* inside, int spacing = 0);
// An area that scrolls a page up and down and is never wider than its place
QScrollArea* scroller(QWidget* content);

// The same for a page that is one column: as wide as there is room for, up to a limit, and in the middle from there on
QScrollArea* columnScroller(QWidget* column, int widest, int above, int below);
// Makes a widget a page of one column: its title, a gray line under it, and room for what follows
QVBoxLayout* startPage(QWidget* page, const QString& title, const QString& says);

enum class Tone { Primary, Secondary };
// A line or paragraph of text at a size in pixels: sentences, and names as they are written
QLabel* makeLabel(const QString& text, double pixels, bool bold = false, Tone tone = Tone::Primary, bool wrap = false);
// The same in the narrower, heavier cut: headlines, headings, and lines in capitals
QLabel* makeHeading(const QString& text, double pixels, Tone tone = Tone::Primary, bool wrap = false);

// True when the widget has the keyboard and the keyboard is what moved it there (Tab, a shortcut), which is when
// a frame around it helps. A click does not ask for one.
bool showsKeyboardFocus(const QWidget* widget);
void forgetKeyboardFocus(QWidget* widget);             // for a click: from now on there is no frame
// What every control has: it lights up under the mouse, which shows the hand there, and Tab reaches it
void makeReachable(QWidget* control);
void paintFocusFrame(QPainter& painter, const QRectF& rect, double radius = kControlRadius);
// A panel with rounded corners. The line around it lies on whole pixels, so its straight parts are sharp.
void paintPanel(QPainter& painter, const QRectF& rect, double radius, const QColor& fill, const QColor& edge = QColor(), double line = 1);
// One line of text whose capitals stand in the middle of the rectangle's height. In a line box as tall as the font
// they would stand a little low.
void paintLine(QPainter& painter, const QRectF& rect, const QString& text, Qt::Alignment across = Qt::AlignHCenter);
// A bar that starts square and ends rounded: the round end is where its value is read
void paintBar(QPainter& painter, const QRectF& rect, const QColor& color);
// A red tile with a white number: the rank of a spot
void paintBadge(QPainter& painter, const QRectF& rect, const QString& number);
// A ring that is filled clockwise from the top as far as the share, 0 to 1, with a figure in its middle
void paintGauge(QPainter& painter, const QRectF& rect, double share, const QString& figure);
// The corner that points down on something closed and up on something open
void paintChevron(QPainter& painter, const QPointF& middle, double width, bool up, const QColor& color);
// A picture at a size on the page, with round corners. `ratio` is the screen's pixels for each of the page's.
QPixmap roundedPicture(const QImage& picture, const QSize& size, double ratio, double radius = kControlRadius);
// A color laid over another at a strength from 0 to 1
QColor blend(const QColor& top, double strength, const QColor& under);
// The part of a meter that is not filled
QColor trackColor();

// Lays widgets out like words: side by side, on to the next line when the row is full
class FlowLayout : public QLayout {
    Q_OBJECT
public:
    explicit FlowLayout(QWidget* parent = nullptr, int across = 18, int down = 8);
    ~FlowLayout() override;

    void addItem(QLayoutItem* item) override;
    int count() const override { return int(items_.size()); }
    QLayoutItem* itemAt(int index) const override { return items_.value(index); }
    QLayoutItem* takeAt(int index) override;
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return place(QRect(0, 0, width, 0), false); }
    void setGeometry(const QRect& rect) override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;

private:
    int place(const QRect& rect, bool move) const;
    QList<QLayoutItem*> items_;
    int across_, down_;
};

// Lays widgets out in columns of equal width: as many as fit at the least column width, one under the other when
// only one fits. A row is as tall as its tallest item.
class ColumnsLayout : public QLayout {
    Q_OBJECT
public:
    explicit ColumnsLayout(QWidget* parent = nullptr, int leastColumn = 280, int across = 16, int down = 8);
    ~ColumnsLayout() override;

    void setDownwards(bool on) { downwards_ = on; invalidate(); }      // fill each column before the next, like an index
    void setMostColumns(int most) { most_ = most; invalidate(); }      // 0: as many as there are items
    int columnsFor(int width) const;

    void addItem(QLayoutItem* item) override;
    int count() const override { return int(items_.size()); }
    QLayoutItem* itemAt(int index) const override { return items_.value(index); }
    QLayoutItem* takeAt(int index) override;
    Qt::Orientations expandingDirections() const override { return Qt::Horizontal; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return place(QRect(0, 0, width, 0), false); }
    void setGeometry(const QRect& rect) override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;

private:
    int place(const QRect& rect, bool move) const;
    QList<QLayoutItem*> items_;
    int least_, across_, down_, most_ = 0;
    bool downwards_ = false;
};

// Everything that can be pressed and is drawn by the app: the space bar presses it, and so does Enter, once however long
// it is held
class Pressable : public QAbstractButton {
    Q_OBJECT
public:
    explicit Pressable(const QString& text, QWidget* parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void changeEvent(QEvent*) override;
};

class Button : public Pressable {
    Q_OBJECT
public:
    enum Style {
        Filled,        // the main action: red, white letters
        Outlined,      // the action beside it: a red line around white letters
        Quiet,         // everything else that can be pressed: gray
        Choice,        // one of several, such as a map: a gray line, filled red when chosen
        Nav,           // a page's name in the navigation bar; the open page has a red mark under it
        OnMap,         // a button lying on the map
    };
    explicit Button(const QString& text, Style style = Outlined, QWidget* parent = nullptr);

    Style style() const { return style_; }
    void setCompact(bool on);          // lower, with smaller letters

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Style style_;
    bool compact_ = false;
};

// RING 2, RING 3 or RING 4: concentric circles with this ring's circle in red, and small print beside them. The
// circles get a middle once the player has put the ring on the map.
class RingCard : public Pressable {
    Q_OBJECT
public:
    explicit RingCard(int ring, QWidget* parent = nullptr);

    int ring() const { return ring_; }
    QString caption() const { return caption_; }
    void setCaption(const QString& caption);
    bool isPlaced() const { return placed_; }
    void setPlaced(bool placed);       // marks the card once the player has put this ring on the map
    QRect iconRect() const;

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void describe();
    int ring_;
    QString caption_;
    bool placed_ = false;
};

// A sentence in a red frame, with a warning sign. Hidden whenever it has nothing to say.
class WarningPanel : public QWidget {
    Q_OBJECT
public:
    explicit WarningPanel(QWidget* parent = nullptr);
    QString text() const;
    void setText(const QString& text);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QLabel* label_;
};

// A line that reports back: what was done, or, with a red line in front, what went wrong. Hidden while it has
// nothing to say. Its top margin, if it is given one, lies above the red line.
class Notice : public QWidget {
    Q_OBJECT
public:
    explicit Notice(double pixels = 15, QWidget* parent = nullptr);
    QString text() const;
    bool isProblem() const { return problem_; }
    void say(const QString& text, bool problem = false);       // nothing to say hides the line
    QLabel* label() const { return label_; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QLabel* label_;
    bool problem_ = false;
};

// What belongs together on a page: a gray panel with rounded corners, a heading if it needs one, and what is put
// inside it
class Card : public QWidget {
    Q_OBJECT
public:
    explicit Card(const QString& heading = QString(), QWidget* parent = nullptr);
    QVBoxLayout* inside() const { return inside_; }
    QString heading() const;
    void setHeading(const QString& heading);                           // none leaves no gap
    void setAsking(bool on);                                           // a red frame: this card waits for an answer

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QLabel* heading_;
    QVBoxLayout* inside_;
    bool asking_ = false;
};

// A thin line between two parts of a card or a page
class Rule : public QWidget {
    Q_OBJECT
public:
    explicit Rule(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*) override;
};

// A ring that closes with the odds: red as far around as the share, the figure in the middle
class RingGauge : public QWidget {
    Q_OBJECT
public:
    explicit RingGauge(int side, QWidget* parent = nullptr);
    void setShare(double share, const QString& figure);
    QString text() const { return figure_; }
    QRectF lineRect() const;           // the circle that runs through the middle of the ring's line
    double thickness() const;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    double share_ = 0;
    QString figure_;
};

// A hotkey and what it does
struct KeyHint {
    QString keys, does;
};
// Hotkeys drawn as keys, each with what it does: side by side, or one under the other where there is no room
class KeyHints : public QWidget {
    Q_OBJECT
public:
    explicit KeyHints(QWidget* parent = nullptr);
    void setHints(const QString& lead, const QList<KeyHint>& hints);   // the lead says when: "In a match"
    int count() const { return int(hints_.size()); }
    QRectF keyRect(int index) const;

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    struct Place { QRectF key, text; };
    QList<Place> places(int width, int* height = nullptr) const;
    QString lead_;
    QList<KeyHint> hints_;
};

// Ranked horizontal bars: a name, a bar as long as its share, the figure at its tip
class BarChart : public QWidget {
    Q_OBJECT
public:
    explicit BarChart(QWidget* parent = nullptr);
    // One row can be marked as the figure the others are compared with; it is drawn in gray
    void setBars(const QList<Bar>& bars, int comparison = -1);
    void setUnit(const QString& unit) { unit_ = unit; }                // what a row's share is a share of: "of the odds"
    QString tipText(int row) const;    // "Energy Bank: 48% of the odds"
    int rows() const { return int(bars_.size()); }
    QRectF barRect(int row) const;
    QString rowText(int row) const;    // "Energy Bank: 48%"
    int rowAt(const QPoint& point) const;

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    bool event(QEvent*) override;

private:
    struct Columns { double label = 0, track = 0; };
    Columns columns() const;
    QList<Bar> bars_;
    QString unit_ = QStringLiteral("of the odds");
    int hover_ = -1, comparison_ = -1;
};

// A few figures one under the other, each with its label over a meter filled to its share. One of them can be marked
// as the figure the others are compared with; it is drawn in gray.
class MeterList : public QWidget {
    Q_OBJECT
public:
    explicit MeterList(QWidget* parent = nullptr);
    void setMeters(const QList<Bar>& meters, int comparison = -1);
    int count() const { return int(meters_.size()); }
    QRectF trackRect(int index) const;
    QRectF fillRect(int index) const;

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    int labelHeight(int index, int width) const;
    int labelWidth(int width) const;
    double rowTop(int index, int width) const;
    QList<Bar> meters_;
    int comparison_ = -1;
};

class Badge : public QWidget {
    Q_OBJECT
public:
    explicit Badge(int number, int side, QWidget* parent = nullptr);
    void setNumber(int number);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    int number_;
};

// The boxes of the map's legend, in the two reds the map shades with
class Swatch : public QWidget {
    Q_OBJECT
public:
    enum Kind { Half, Most };          // where half of the games end; where 8 in 10 do
    explicit Swatch(Kind kind, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Kind kind_;
};

// The map's legend: WHERE IT SHOULD END, then a box and a line for each of the two reds
QWidget* makeLegend();

class CheckBox : public Pressable {
    Q_OBJECT
public:
    explicit CheckBox(const QString& text, QWidget* parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent*) override;
};

// Like the drop-down below it leaves the mouse wheel to the page: scrolling past a control must not change it
class Slider : public QSlider {
    Q_OBJECT
public:
    explicit Slider(QWidget* parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    void follow(const QPoint& point);
};

// A list to pick one from
class ComboBox : public QComboBox {
    Q_OBJECT
public:
    explicit ComboBox(QWidget* parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
};

} // namespace rp
