// The app's own controls. They paint themselves from the theme's eight colors, so one look runs through every
// page: squares for controls, red for what can be pressed or is selected, white and gray for what is read.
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

class QPainter;

namespace rp {

enum class Tone { Primary, Secondary, OnAccent };
// A line or paragraph of text in Cousine at a size in pixels
QLabel* makeLabel(const QString& text, double pixels, bool bold = false, Tone tone = Tone::Primary, bool wrap = false);

// True when the widget has the keyboard and the keyboard is what moved it there (Tab, a shortcut), which is when
// a frame around it helps. A click does not ask for one.
bool showsKeyboardFocus(const QWidget* widget);
void paintFocusFrame(QPainter& painter, const QRectF& rect);
// A red square with a black number: the rank of a spot
void paintBadge(QPainter& painter, const QRectF& rect, const QString& number);
// A color laid over another at a strength from 0 to 1
QColor blend(const QColor& top, double strength, const QColor& under);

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

class Button : public QAbstractButton {
    Q_OBJECT
public:
    enum Style {
        Filled,        // the main action: red, black letters
        Outlined,      // an action beside it: a red line around white letters
        Choice,        // one of several, such as a map: filled when chosen
        Nav,           // a page's name in the red navigation bar; the open page is black
        NavAction,     // a button in the red navigation bar
        OnMap,         // a button lying on the map
    };
    explicit Button(const QString& text, Style style = Outlined, QWidget* parent = nullptr);

    Style style() const { return style_; }
    void setCompact(bool on);          // lower, with smaller letters

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void changeEvent(QEvent*) override;

private:
    Style style_;
    bool compact_ = false;
};

// RING 2, RING 3 or RING 4: concentric circles with this ring's circle drawn strong, and a line of small print
class RingCard : public QAbstractButton {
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
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;

private:
    void describe();
    int ring_;
    QString caption_;
    bool placed_ = false;
};

// A sentence on red. Hidden whenever it has nothing to say.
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

// A line that reports back: what was done, or, with a red bar in front, what went wrong. Hidden while it has
// nothing to say. Its top margin, if it is given one, lies above the bar.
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

// Ranked horizontal bars: a name, a bar as long as its share, the figure at its tip
class BarChart : public QWidget {
    Q_OBJECT
public:
    explicit BarChart(QWidget* parent = nullptr);
    // One row can be marked as the figure the others are compared with; it is drawn in gray
    void setBars(const QList<Bar>& bars, int comparison = -1);
    void setUnit(const QString& unit) { unit_ = unit; }                // what a row's share is a share of: "OF THE ODDS"
    QString tipText(int row) const;    // "ENERGY BANK: 48% OF THE ODDS"
    int rows() const { return int(bars_.size()); }
    QRectF barRect(int row) const;
    QString rowText(int row) const;    // "ENERGY BANK: 48%"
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
    QString unit_ = QStringLiteral("OF THE ODDS");
    int hover_ = -1, comparison_ = -1;
};

// A few figures side by side, each under a meter filled to its share. One of them can be marked as the figure
// the others are compared with; it is drawn in gray.
class MeterRow : public QWidget {
    Q_OBJECT
public:
    explicit MeterRow(QWidget* parent = nullptr);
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
    bool stacked(int width) const;
    QRectF tileRect(int index, int width) const;
    int tileHeight(int width) const;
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

class CheckBox : public QAbstractButton {
    Q_OBJECT
public:
    explicit CheckBox(const QString& text, QWidget* parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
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
