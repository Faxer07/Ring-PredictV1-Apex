#include "Widgets.h"

#include <algorithm>
#include <climits>
#include <cmath>

#include <QAbstractItemView>
#include <QAccessible>
#include <QFontMetricsF>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolTip>
#include <QVBoxLayout>

#include "Theme.h"

namespace rp {

namespace {

int wrappedHeight(const QFont& font, const QString& text, int width) {
    if (text.isEmpty()) return 0;
    return QFontMetrics(font).boundingRect(QRect(0, 0, std::max(1, width), 100000), Qt::TextWordWrap | Qt::AlignLeft, text).height();
}

void forgetKeyboardFocus(QWidget* w) { w->window()->setAttribute(Qt::WA_KeyboardFocusChange, false); }

QLabel* labelIn(const QFont& font, const QString& text, Tone tone, bool wrap) {
    QLabel* label = new QLabel(text);
    label->setFont(font);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(wrap);
    if (tone == Tone::Secondary) label->setProperty("tone", "secondary");
    return label;
}

} // namespace

QVBoxLayout* stacked(QWidget* inside, int spacing) {
    QVBoxLayout* down = new QVBoxLayout(inside);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(spacing);
    return down;
}

QScrollArea* scroller(QWidget* content) {
    QScrollArea* area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy(Qt::NoFocus);
    area->setWidget(content);
    return area;
}

QScrollArea* columnScroller(QWidget* column, int widest, int above, int below) {
    QWidget* holder = new QWidget;
    QHBoxLayout* across = new QHBoxLayout(holder);
    across->setContentsMargins(24, above, 24, below);
    column->setMaximumWidth(widest);
    across->addStretch();                                            // these two only get what the column cannot take
    across->addWidget(column, 1);
    across->addStretch();
    return scroller(holder);
}

QVBoxLayout* startPage(QWidget* page, const QString& title, const QString& says) {
    QWidget* column = new QWidget;
    QVBoxLayout* down = stacked(column);
    down->addWidget(makeHeading(title, 34));
    down->addSpacing(2);
    down->addWidget(makeLabel(says, 16, false, Tone::Secondary, true));
    down->addSpacing(20);
    stacked(page)->addWidget(columnScroller(column, 1400, 24, 32));
    return down;
}

QLabel* makeLabel(const QString& text, double pixels, bool bold, Tone tone, bool wrap) { return labelIn(Theme::font(pixels, bold), text, tone, wrap); }
QLabel* makeHeading(const QString& text, double pixels, Tone tone, bool wrap) { return labelIn(Theme::display(pixels), text, tone, wrap); }

bool showsKeyboardFocus(const QWidget* widget) { return widget->hasFocus() && widget->window()->testAttribute(Qt::WA_KeyboardFocusChange); }

// ---- Painting

void paintPanel(QPainter& painter, const QRectF& rect, double radius, const QColor& fill, const QColor& edge, double line) {
    const bool lined = edge.isValid() && edge.alpha() && line > 0;
    const double in = lined ? line / 2 : 0;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(lined ? QPen(edge, line) : QPen(Qt::NoPen));
    painter.setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
    painter.drawRoundedRect(rect.adjusted(in, in, -in, -in), radius - in, radius - in);
    painter.restore();
}

void paintFocusFrame(QPainter& painter, const QRectF& rect, double radius) {
    paintPanel(painter, rect.adjusted(2, 2, -2, -2), radius - 2, QColor(), colors().background);      // black inside the white, for a frame on white or red
    paintPanel(painter, rect, radius, QColor(), colors().text, 2);
}

void paintLine(QPainter& painter, const QRectF& rect, const QString& text, Qt::Alignment across) {
    const QFontMetricsF metrics(painter.font());
    const QString shown = metrics.elidedText(text, Qt::ElideRight, rect.width() + 1);
    const double wide = metrics.horizontalAdvance(shown);
    const double x = across & Qt::AlignLeft ? rect.left() : across & Qt::AlignRight ? rect.right() - wide : rect.center().x() - wide / 2;
    painter.drawText(QPointF(std::round(x), std::round(rect.center().y() + metrics.capHeight() / 2)), shown);
}

void paintBar(QPainter& painter, const QRectF& r, const QColor& color) {
    const double turn = std::min({4.0, r.height() / 2, r.width()});
    QPainterPath shape(r.topLeft());
    shape.lineTo(r.right() - turn, r.top());
    shape.arcTo(r.right() - 2 * turn, r.top(), 2 * turn, 2 * turn, 90, -90);
    shape.lineTo(r.right(), r.bottom() - turn);
    shape.arcTo(r.right() - 2 * turn, r.bottom() - 2 * turn, 2 * turn, 2 * turn, 0, -90);
    shape.lineTo(r.bottomLeft());
    shape.closeSubpath();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillPath(shape, color);
    painter.restore();
}

void paintBadge(QPainter& painter, const QRectF& rect, const QString& number) {
    const ThemeColors& t = colors();
    paintPanel(painter, rect, std::clamp(rect.height() * .2, 3.0, kControlRadius), t.accentFill);
    painter.save();
    painter.setFont(Theme::display(std::max(9.0, rect.height() * .66)));
    painter.setPen(t.onAccent);
    paintLine(painter, rect, number);
    painter.restore();
}

namespace {
double gaugeLine(double side) { return std::max(4.0, std::round(side * .075)); }
QRectF gaugeCircle(const QRectF& rect) {
    const double side = std::min(rect.width(), rect.height()), in = gaugeLine(side) / 2;
    return QRectF(rect.center().x() - side / 2, rect.center().y() - side / 2, side, side).adjusted(in, in, -in, -in);
}
}

void paintGauge(QPainter& painter, const QRectF& rect, double share, const QString& figure) {
    const ThemeColors& t = colors();
    const QRectF circle = gaugeCircle(rect);
    const double side = std::min(rect.width(), rect.height()), line = gaugeLine(side), radius = circle.width() / 2, turn = std::clamp(share, 0.0, 1.0) * 360;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(trackColor(), line));
    painter.drawEllipse(circle);
    painter.setPen(QPen(t.accent, line, Qt::SolidLine, Qt::FlatCap));
    const double tip = qRadiansToDegrees(line / 2 / radius);                 // how far around the round end reaches
    if (turn >= 360) {
        painter.drawEllipse(circle);
    } else if (turn > 2 * tip) {
        // like a bar: square where it starts, round where its value is read, and the round end reaches no further
        painter.drawArc(circle, 90 * 16, -qRound((turn - tip) * 16));
        const double at = qDegreesToRadians(turn - tip);
        painter.setPen(Qt::NoPen);
        painter.setBrush(t.accent);
        painter.drawEllipse(circle.center() + QPointF(std::sin(at), -std::cos(at)) * radius, line / 2, line / 2);
    } else if (turn > 0) {
        painter.drawArc(circle, 90 * 16, -std::max(1, qRound(turn * 16)));
    }
    if (!figure.isEmpty()) {
        // as big as fits into the ring with some air, and never so big that a short figure shouts
        const QRectF letters = QFontMetricsF(Theme::display(100)).tightBoundingRect(figure);
        const double room = radius - line / 2 - side * .05;
        painter.setFont(Theme::display(std::floor(std::min(side * .36, 100 * room / std::hypot(letters.width() / 2, letters.height() / 2)))));
        painter.setPen(t.text);
        paintLine(painter, circle, figure);
    }
    painter.restore();
}

void paintChevron(QPainter& painter, const QPointF& middle, double width, bool up, const QColor& color) {
    const double rise = up ? -width / 4 : width / 4;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(QPolygonF({middle + QPointF(-width / 2, -rise), middle + QPointF(0, rise), middle + QPointF(width / 2, -rise)}));
    painter.restore();
}

QPixmap roundedPicture(const QImage& picture, const QSize& size, double ratio, double radius) {
    QPixmap out(size * ratio);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(picture.convertToFormat(QImage::Format_ARGB32_Premultiplied).scaled(out.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    p.drawRoundedRect(QRectF(QPointF(), QSizeF(out.size())), radius * ratio, radius * ratio);
    p.end();
    out.setDevicePixelRatio(ratio);
    return out;
}

QColor blend(const QColor& top, double strength, const QColor& under) {
    const double a = std::clamp(strength, 0.0, 1.0);
    return QColor::fromRgbF(float(top.redF() * a + under.redF() * (1 - a)), float(top.greenF() * a + under.greenF() * (1 - a)),
                            float(top.blueF() * a + under.blueF() * (1 - a)));
}
QColor trackColor() { return blend(colors().accentInactive, .6, colors().background); }

// ---- FlowLayout

FlowLayout::FlowLayout(QWidget* parent, int across, int down) : QLayout(parent), across_(across), down_(down) { setContentsMargins(0, 0, 0, 0); }
FlowLayout::~FlowLayout() { while (QLayoutItem* item = takeAt(0)) delete item; }
void FlowLayout::addItem(QLayoutItem* item) { items_.append(item); }
QLayoutItem* FlowLayout::takeAt(int index) { return index >= 0 && index < items_.size() ? items_.takeAt(index) : nullptr; }
void FlowLayout::setGeometry(const QRect& rect) { QLayout::setGeometry(rect); place(rect, true); }
QSize FlowLayout::sizeHint() const {
    int wide = 0, tall = 0;
    for (const QLayoutItem* item : items_) {
        if (item->isEmpty()) continue;
        wide += item->sizeHint().width() + (wide ? across_ : 0);
        tall = std::max(tall, item->sizeHint().height());
    }
    const QMargins m = contentsMargins();
    return {wide + m.left() + m.right(), tall + m.top() + m.bottom()};
}
QSize FlowLayout::minimumSize() const {
    QSize size;
    for (const QLayoutItem* item : items_) if (!item->isEmpty()) size = size.expandedTo(item->minimumSize());
    const QMargins m = contentsMargins();
    return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}
int FlowLayout::place(const QRect& rect, bool move) const {
    const QMargins m = contentsMargins();
    const QRect inside = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    int x = inside.left(), y = inside.top(), row = 0;
    for (QLayoutItem* item : items_) {
        if (item->isEmpty()) continue;
        const QSize size = item->sizeHint().boundedTo(QSize(std::max(1, inside.width()), QWIDGETSIZE_MAX));
        if (x > inside.left() && x + size.width() > inside.right() + 1) { x = inside.left(); y += row + down_; row = 0; }
        if (move) item->setGeometry(QRect(QPoint(x, y), size));
        x += size.width() + across_;
        row = std::max(row, size.height());
    }
    return y + row - rect.top() + m.bottom();
}

// ---- ColumnsLayout

ColumnsLayout::ColumnsLayout(QWidget* parent, int leastColumn, int across, int down) : QLayout(parent), least_(leastColumn), across_(across), down_(down) {
    setContentsMargins(0, 0, 0, 0);
}
ColumnsLayout::~ColumnsLayout() { while (QLayoutItem* item = takeAt(0)) delete item; }
void ColumnsLayout::addItem(QLayoutItem* item) { items_.append(item); }
QLayoutItem* ColumnsLayout::takeAt(int index) { return index >= 0 && index < items_.size() ? items_.takeAt(index) : nullptr; }
void ColumnsLayout::setGeometry(const QRect& rect) { QLayout::setGeometry(rect); place(rect, true); }
int ColumnsLayout::columnsFor(int width) const {
    int shown = 0;
    for (const QLayoutItem* item : items_) shown += !item->isEmpty();
    const QMargins m = contentsMargins();
    const int fit = (width - m.left() - m.right() + across_) / std::max(1, least_ + across_);
    return std::max(1, std::min({fit, std::max(1, shown), most_ > 0 ? most_ : INT_MAX}));
}
QSize ColumnsLayout::sizeHint() const {
    const QMargins m = contentsMargins();
    const int width = least_ + m.left() + m.right();
    return {width, heightForWidth(width)};
}
QSize ColumnsLayout::minimumSize() const {
    int wide = 0, tall = 0;
    for (const QLayoutItem* item : items_) {
        if (item->isEmpty()) continue;
        wide = std::max(wide, item->minimumSize().width());
        tall = std::max(tall, item->minimumSize().height());
    }
    const QMargins m = contentsMargins();
    return {wide + m.left() + m.right(), tall + m.top() + m.bottom()};
}
int ColumnsLayout::place(const QRect& rect, bool move) const {
    const QMargins m = contentsMargins();
    const QRect inside = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    QList<QLayoutItem*> shown;
    for (QLayoutItem* item : items_) if (!item->isEmpty()) shown << item;
    if (shown.isEmpty()) return m.top() + m.bottom();
    const int columns = columnsFor(rect.width());
    const int rows = (int(shown.size()) + columns - 1) / columns;
    const int width = std::max(1, (inside.width() - (columns - 1) * across_) / columns);
    const auto cell = [&](int index) { return downwards_ ? QPoint(index / rows, index % rows) : QPoint(index % columns, index / columns); };
    QList<int> tall(rows, 0);
    for (int i = 0; i < shown.size(); i++) {
        const QLayoutItem* item = shown[i];
        const int h = item->hasHeightForWidth() ? item->heightForWidth(width) : item->sizeHint().height();
        tall[cell(i).y()] = std::max(tall[cell(i).y()], std::max(h, item->minimumSize().height()));
    }
    QList<int> top(rows, inside.top());
    for (int r = 1; r < rows; r++) top[r] = top[r - 1] + tall[r - 1] + down_;
    if (move) {
        for (int i = 0; i < shown.size(); i++) {
            const QPoint at = cell(i);
            QLayoutItem* item = shown[i];
            const int h = item->hasHeightForWidth() ? item->heightForWidth(width) : item->sizeHint().height();
            // an item that cannot stretch keeps its own height at the top of its row
            const bool stretches = item->expandingDirections() & Qt::Vertical;
            item->setGeometry(QRect(inside.left() + at.x() * (width + across_), top[at.y()], width, stretches ? tall[at.y()] : std::min(tall[at.y()], std::max(h, item->minimumSize().height()))));
        }
    }
    return top[rows - 1] + tall[rows - 1] - rect.top() + m.bottom();
}

// ---- Button

namespace {
const int kAroundText = 8;                                           // the least between a button's text and its edge
}

Button::Button(const QString& text, Style style, QWidget* parent) : QAbstractButton(parent), style_(style) {
    setText(text);
    setCheckable(style == Choice || style == Nav);
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    setCompact(style == Nav || style == OnMap);
}

void Button::setCompact(bool on) {
    compact_ = on;
    setFont(Theme::display(on ? 15 : 17));
    updateGeometry();
    update();
}

QSize Button::sizeHint() const {
    const int letters = QFontMetrics(font()).horizontalAdvance(text());
    if (style_ == Nav) return {letters + 28, 56};                    // as tall as the bar, so that its mark lies on the bar's edge
    return {letters + (compact_ ? 28 : 44), compact_ ? 34 : 44};
}
// The least that shows all of the text. Choices stand side by side and may come closer to their edges than the others.
QSize Button::minimumSizeHint() const { return {style_ == Choice ? QFontMetrics(font()).horizontalAdvance(text()) + 2 * kAroundText : sizeHint().width(), sizeHint().height()}; }

void Button::keyPressEvent(QKeyEvent* e) {
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !e->isAutoRepeat()) { click(); return; }
    QAbstractButton::keyPressEvent(e);
}
void Button::mousePressEvent(QMouseEvent* e) { forgetKeyboardFocus(this); QAbstractButton::mousePressEvent(e); }
void Button::changeEvent(QEvent* e) {
    if (e->type() == QEvent::EnabledChange) setCursor(isEnabled() ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QAbstractButton::changeEvent(e);
}

void Button::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool on = isEnabled(), hover = on && underMouse(), down = on && isDown(), chosen = isChecked();
    QColor fill, edge, ink = on ? t.text : t.textSecondary;          // a color that is not set is not painted
    switch (style_) {
    case Choice:
        if (!chosen) {
            fill = down ? t.raisedHover : hover ? t.raised : QColor();
            edge = on ? t.outline : t.line;
            break;
        }
        [[fallthrough]];
    case Filled:
        fill = !on ? t.accentInactive : hover || down ? t.accentHover : t.accentFill;
        ink = t.onAccent;
        break;
    case Outlined:
        fill = down ? t.raisedHover : hover ? t.raised : QColor();
        edge = on ? t.accent : t.accentInactive;
        break;
    case Quiet:
    case OnMap:
        fill = down || hover ? t.raisedHover : t.raised;
        edge = on ? t.outline : t.line;
        break;
    case Nav:
        ink = chosen || hover || down ? t.text : t.textSecondary;
        break;
    }
    if (fill.isValid() || edge.isValid()) paintPanel(p, rect(), kControlRadius, fill, edge);
    p.setFont(font());
    p.setPen(ink);
    paintLine(p, QRectF(rect()).adjusted(kAroundText, 0, -kAroundText, 0), text());
    if (style_ == Nav && chosen) p.fillRect(QRectF(14, height() - 3, width() - 28, 3), t.accent);
    if (showsKeyboardFocus(this)) paintFocusFrame(p, style_ == Nav ? QRectF(rect()).adjusted(0, 9, 0, -9) : QRectF(rect()));
}

// ---- RingCard

namespace {
const int kCardPad = 13, kCardPadDown = 10, kIcon = 36, kIconGap = 12, kTitle = 21, kTitleGap = 2;
QFont cardTitleFont() { return Theme::display(19); }
QFont cardCaptionFont() { return Theme::font(13); }
}

RingCard::RingCard(int ring, QWidget* parent) : QAbstractButton(parent), ring_(ring) {
    setText(QStringLiteral("RING %1").arg(ring));
    setCheckable(true);
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    connect(this, &QAbstractButton::toggled, this, [this] { describe(); });
    describe();
}

void RingCard::setCaption(const QString& caption) {
    if (caption == caption_) return;
    caption_ = caption;
    describe();
    updateGeometry();
    update();
}
void RingCard::setPlaced(bool placed) {
    if (placed == placed_) return;
    placed_ = placed;
    update();
}
void RingCard::describe() {
    setAccessibleName(caption_.isEmpty() ? text() : text() + ". " + caption_);
    setAccessibleDescription(isChecked() ? QStringLiteral("Selected") : QString());
}

QRect RingCard::iconRect() const { return {kCardPad, (height() - kIcon) / 2, kIcon, kIcon}; }
int RingCard::heightForWidth(int width) const {
    const int caption = wrappedHeight(cardCaptionFont(), caption_, width - 2 * kCardPad - kIcon - kIconGap);
    return kCardPadDown + std::max(kIcon, kTitle + (caption ? kTitleGap + caption : 0)) + kCardPadDown;
}
QSize RingCard::sizeHint() const { return {220, heightForWidth(220)}; }
QSize RingCard::minimumSizeHint() const { return {150, heightForWidth(150)}; }

void RingCard::keyPressEvent(QKeyEvent* e) {
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !e->isAutoRepeat()) { click(); return; }
    QAbstractButton::keyPressEvent(e);
}
void RingCard::mousePressEvent(QMouseEvent* e) { forgetKeyboardFocus(this); QAbstractButton::mousePressEvent(e); }

void RingCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool chosen = isChecked(), hover = underMouse(), down = isDown();
    const QColor ink = chosen ? t.onAccent : t.text;
    const QColor fill = chosen ? (hover || down ? t.accentHover : t.accentFill) : down ? t.raisedHover : hover ? t.raised : t.surface;
    paintPanel(p, rect(), kCardRadius, fill, chosen ? QColor() : t.outline);

    // four circles, one inside the other; this card's ring is the strong one
    const QRect icon = iconRect();
    const QPointF middle(icon.left() + kIcon / 2, icon.top() + kIcon / 2);
    const QColor own = chosen ? t.onAccent : t.accent, others = chosen ? blend(t.onAccent, .6, fill) : t.outline;
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    const double radii[4] = {16.5, 12.5, 8.5, 4.5};
    for (int n = 1; n <= 4; n++) {
        if (n == ring_) continue;
        p.setPen(QPen(others, 1));
        p.drawEllipse(middle, radii[n - 1], radii[n - 1]);
    }
    p.setPen(QPen(own, 3));
    p.drawEllipse(middle, radii[ring_ - 1], radii[ring_ - 1]);
    if (placed_) {                                                    // its middle is known: it is on the map
        p.setPen(Qt::NoPen);
        p.setBrush(own);
        p.drawEllipse(middle, 2, 2);
    }

    const double left = icon.right() + 1 + kIconGap, wide = width() - left - kCardPad;
    const int caption = wrappedHeight(cardCaptionFont(), caption_, int(wide));
    const double top = (height() - kTitle - (caption ? kTitleGap + caption : 0)) / 2.0;
    p.setFont(cardTitleFont());
    p.setPen(ink);
    paintLine(p, QRectF(left, top, wide, kTitle), text(), Qt::AlignLeft);
    if (caption) {
        p.setFont(cardCaptionFont());
        p.setPen(chosen ? t.onAccent : t.textSecondary);
        p.drawText(QRectF(left, std::round(top + kTitle + kTitleGap), int(wide), caption + 2), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, caption_);
    }
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect(), kCardRadius);
}

// ---- WarningPanel

WarningPanel::WarningPanel(QWidget* parent) : QWidget(parent), label_(makeHeading(QString(), 15, Tone::Primary, true)) {
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(50, 12, 16, 12);
    layout->addWidget(label_);
    setAccessibleName(QStringLiteral("Warning"));
    hide();
}
QString WarningPanel::text() const { return label_->text(); }
void WarningPanel::setText(const QString& text) {
    const bool differs = text != label_->text();
    label_->setText(text);
    setAccessibleDescription(text);
    setVisible(!text.isEmpty());
    if (differs && !text.isEmpty()) {
        QAccessibleEvent alert(this, QAccessible::Alert);
        QAccessible::updateAccessibility(&alert);
    }
}
void WarningPanel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    paintPanel(p, rect(), kCardRadius, blend(t.accent, .16, t.background), t.accent);
    // the sign: a triangle with an exclamation mark
    const QPointF middle(29, height() / 2.0);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(t.accent, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(t.accent);
    p.drawPolygon(QPolygonF({middle + QPointF(0, -9), middle + QPointF(10, 8), middle + QPointF(-10, 8)}));
    p.setPen(QPen(t.onAccent, 2.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(middle + QPointF(0, -3.4), middle + QPointF(0, 1.6));
    p.drawPoint(middle + QPointF(0, 5.6));
}

// ---- Notice

Notice::Notice(double pixels, QWidget* parent) : QWidget(parent), label_(makeLabel(QString(), pixels, false, Tone::Primary, true)) {
    QHBoxLayout* across = new QHBoxLayout(this);
    across->setContentsMargins(0, 0, 0, 0);
    across->addWidget(label_);
    label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hide();
}
QString Notice::text() const { return label_->text(); }
void Notice::say(const QString& text, bool problem) {
    const bool fresh = text != label_->text();
    problem_ = problem && !text.isEmpty();
    label_->setText(text);
    label_->setContentsMargins(problem_ ? 14 : 0, 0, 0, 0);
    setVisible(!text.isEmpty());
    update();
    if (fresh && !text.isEmpty()) {
        QAccessibleEvent said(label_, QAccessible::Alert);
        QAccessible::updateAccessibility(&said);
    }
}
void Notice::paintEvent(QPaintEvent*) {
    if (!problem_) return;
    const QRect inside = contentsRect();
    QPainter p(this);
    paintPanel(p, QRectF(inside.left(), inside.top(), 3, inside.height()), 1.5, colors().accent);
}

// ---- Card

Card::Card(const QString& heading, QWidget* parent) : QWidget(parent), heading_(makeHeading(QString(), 16, Tone::Primary, true)), inside_(new QVBoxLayout) {
    QVBoxLayout* down = new QVBoxLayout(this);
    down->setContentsMargins(18, 16, 18, 18);
    down->setSpacing(0);
    heading_->setContentsMargins(0, 0, 0, 12);
    down->addWidget(heading_);
    down->addLayout(inside_);
    inside_->setSpacing(10);
    setHeading(heading);
}
QString Card::heading() const { return heading_->text(); }
void Card::setHeading(const QString& heading) {
    heading_->setText(heading);
    heading_->setVisible(!heading.isEmpty());
}
void Card::setAsking(bool on) {
    asking_ = on;
    update();
}
void Card::paintEvent(QPaintEvent*) {
    QPainter p(this);
    paintPanel(p, rect(), kCardRadius, colors().surface, asking_ ? colors().accent : colors().line);
}

Rule::Rule(QWidget* parent) : QWidget(parent) { setFixedHeight(1); }
void Rule::paintEvent(QPaintEvent*) { QPainter(this).fillRect(rect(), colors().line); }

// ---- RingGauge

RingGauge::RingGauge(int side, QWidget* parent) : QWidget(parent) { setFixedSize(side, side); }
void RingGauge::setShare(double share, const QString& figure) {
    if (share == share_ && figure == figure_) return;
    share_ = share;
    figure_ = figure;
    setAccessibleName(figure);
    update();
}
QRectF RingGauge::lineRect() const { return gaugeCircle(rect()); }
double RingGauge::thickness() const { return gaugeLine(width()); }
void RingGauge::paintEvent(QPaintEvent*) {
    QPainter p(this);
    paintGauge(p, rect(), share_, figure_);
}

// ---- KeyHints

namespace {
const int kKeyRow = 24, kKeyRowGap = 4;
QFont keyFont() { return Theme::display(13); }
QFont keyTextFont() { return Theme::font(14); }
}

KeyHints::KeyHints(QWidget* parent) : QWidget(parent) {
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void KeyHints::setHints(const QString& lead, const QList<KeyHint>& hints) {
    lead_ = lead;
    hints_ = hints;
    QString said;
    for (const KeyHint& hint : hints_) said += (said.isEmpty() ? QString() : QStringLiteral(" ")) + hint.keys + ": " + hint.does + ".";
    setAccessibleName(lead_.isEmpty() || said.isEmpty() ? said : lead_ + ": " + said);
    updateGeometry();
    update();
}

QList<KeyHints::Place> KeyHints::places(int width, int* height) const {
    const QFontMetricsF keys(keyFont()), words(keyTextFont());
    QList<Place> out;
    double x = hints_.isEmpty() || lead_.isEmpty() ? 0 : std::ceil(words.horizontalAdvance(lead_)) + 14, y = 0;
    for (const KeyHint& hint : hints_) {
        const double key = std::ceil(keys.horizontalAdvance(hint.keys)) + 14, text = std::ceil(words.horizontalAdvance(hint.does)) + 1;
        if (x > 0 && x + key + 8 + text > width) { x = 0; y += kKeyRow + kKeyRowGap; }
        const QRectF cap(x, y + 1, key, kKeyRow - 2);
        out << Place{cap, QRectF(cap.right() + 8, y, std::min(text, std::max(1.0, width - cap.right() - 8)), kKeyRow)};
        x = cap.right() + 8 + text + 22;
    }
    if (height) *height = hints_.isEmpty() ? 0 : int(y) + kKeyRow;
    return out;
}
QRectF KeyHints::keyRect(int index) const { return index < 0 || index >= count() ? QRectF() : places(width())[index].key; }
int KeyHints::heightForWidth(int width) const {
    int height = 0;
    places(width, &height);
    return height;
}
QSize KeyHints::sizeHint() const {
    const QList<Place> all = places(100000);
    return all.isEmpty() ? QSize(0, 0) : QSize(int(std::ceil(all.last().text.right())), kKeyRow);
}
QSize KeyHints::minimumSizeHint() const { return {std::min(sizeHint().width(), 220), count() ? kKeyRow : 0}; }

void KeyHints::paintEvent(QPaintEvent*) {
    if (hints_.isEmpty()) return;
    QPainter p(this);
    const ThemeColors& t = colors();
    p.setFont(keyTextFont());
    p.setPen(t.textSecondary);
    paintLine(p, QRectF(0, 0, width(), kKeyRow), lead_, Qt::AlignLeft);
    const QList<Place> all = places(width());
    for (int i = 0; i < all.size(); i++) {
        paintPanel(p, all[i].key, kBadgeRadius, t.raised, t.outline);
        p.setFont(keyFont());
        p.setPen(t.text);
        paintLine(p, all[i].key, hints_[i].keys);
        p.setFont(keyTextFont());
        p.setPen(t.textSecondary);
        paintLine(p, all[i].text, hints_[i].does, Qt::AlignLeft);
    }
}

// ---- BarChart

namespace {
const int kRow = 28, kBar = 10, kValueGap = 8;
QFont barLabelFont() { return Theme::font(14); }
QFont barValueFont() { return Theme::font(14, true); }
bool isRest(const Bar& bar) { return !bar.label.compare(QLatin1String("elsewhere"), Qt::CaseInsensitive); }
}

BarChart::BarChart(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setSizePolicy(policy);
    setAccessibleName(QStringLiteral("Odds by location"));
}

void BarChart::setBars(const QList<Bar>& bars, int comparison) {
    bars_ = bars;
    comparison_ = comparison;
    hover_ = -1;
    QStringList said;
    for (int i = 0; i < rows(); i++) said << rowText(i);
    setAccessibleDescription(said.join(QStringLiteral(". ")));
    updateGeometry();
    update();
}

BarChart::Columns BarChart::columns() const {
    double label = 0, value = 0;
    const QFontMetricsF names(barLabelFont()), figures(barValueFont());
    for (const Bar& b : bars_) { label = std::max(label, names.horizontalAdvance(b.label)); value = std::max(value, figures.horizontalAdvance(b.percent)); }
    Columns c;
    c.label = std::ceil(std::min(label, width() * .46)) + 14;
    c.track = std::max(10.0, width() - c.label - value - kValueGap - 2);
    return c;
}

QRectF BarChart::barRect(int row) const {
    if (row < 0 || row >= rows()) return {};
    double most = 0;
    for (const Bar& b : bars_) most = std::max(most, b.share);
    const Columns c = columns();
    const double length = most > 0 ? std::max(2.0, std::round(c.track * bars_[row].share / most)) : 2;
    return {c.label, row * kRow + (kRow - kBar) / 2.0, length, double(kBar)};
}
QString BarChart::rowText(int row) const { return row < 0 || row >= rows() ? QString() : bars_[row].label + ": " + bars_[row].percent; }
QString BarChart::tipText(int row) const { return row < 0 || row >= rows() ? QString() : unit_.isEmpty() ? rowText(row) : rowText(row) + QLatin1Char(' ') + unit_; }
int BarChart::rowAt(const QPoint& point) const {
    const int row = point.y() / kRow;
    return point.y() >= 0 && row < rows() && point.x() >= 0 && point.x() < width() ? row : -1;
}
int BarChart::heightForWidth(int) const { return rows() * kRow; }
QSize BarChart::sizeHint() const { return {420, rows() * kRow}; }
QSize BarChart::minimumSizeHint() const { return {200, rows() * kRow}; }

void BarChart::mouseMoveEvent(QMouseEvent* e) {
    const int row = rowAt(e->position().toPoint());
    if (row != hover_) { hover_ = row; update(); }
}
void BarChart::leaveEvent(QEvent*) { if (hover_ != -1) { hover_ = -1; update(); } }
bool BarChart::event(QEvent* e) {
    if (e->type() == QEvent::ToolTip) {
        const QHelpEvent* help = static_cast<QHelpEvent*>(e);
        const int row = rowAt(help->pos());
        if (row < 0) { QToolTip::hideText(); e->ignore(); return true; }
        QToolTip::showText(help->globalPos(), tipText(row), this, QRect(0, row * kRow, width(), kRow));
        return true;
    }
    return QWidget::event(e);
}

void BarChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const Columns c = columns();
    for (int i = 0; i < rows(); i++) {
        const Bar& bar = bars_[i];
        const QRectF mark = barRect(i), row(0, i * kRow, width(), kRow);
        if (i == hover_) paintPanel(p, row, kBadgeRadius, t.raised);
        const bool quiet = isRest(bar) || i == comparison_;
        p.setFont(barLabelFont());
        p.setPen(quiet ? t.textSecondary : t.text);
        paintLine(p, QRectF(0, row.top(), c.label - 14, kRow), bar.label, Qt::AlignLeft);
        paintBar(p, mark, i == comparison_ ? t.textSecondary : isRest(bar) ? t.accentInactive : t.accent);
        p.setFont(barValueFont());
        paintLine(p, QRectF(mark.right() + kValueGap, row.top(), width() - mark.right() - kValueGap, kRow), bar.percent, Qt::AlignLeft);
    }
}

// ---- MeterList

namespace {
const int kFigureLine = 24, kFigureBase = 19, kMeterTrack = 6, kMeterAir = 7, kMeterRowGap = 16, kFigureGap = 18;
QFont listFigureFont() { return Theme::display(22); }
QFont listLabelFont() { return Theme::font(14); }
}

MeterList::MeterList(QWidget* parent) : QWidget(parent) {
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}
void MeterList::setMeters(const QList<Bar>& meters, int comparison) {
    meters_ = meters;
    comparison_ = comparison;
    QStringList said;
    for (const Bar& m : meters_) said << m.label + ": " + m.percent;
    setAccessibleName(said.join(QStringLiteral(". ")));
    updateGeometry();
    update();
}
int MeterList::labelWidth(int width) const {
    double figure = 0;
    for (const Bar& m : meters_) figure = std::max(figure, QFontMetricsF(listFigureFont()).horizontalAdvance(m.percent));
    return std::max(40, width - int(std::ceil(figure)) - kFigureGap);
}
// The label starts on the figure's line and may run on below it
int MeterList::labelHeight(int index, int width) const {
    const int label = wrappedHeight(listLabelFont(), meters_[index].label, labelWidth(width));
    return std::max(kFigureLine, kFigureBase - QFontMetrics(listLabelFont()).ascent() + label);
}
double MeterList::rowTop(int index, int width) const {
    double top = 0;
    for (int i = 0; i < index; i++) top += labelHeight(i, width) + kMeterAir + kMeterTrack + kMeterRowGap;
    return top;
}
int MeterList::heightForWidth(int width) const { return count() ? int(rowTop(count(), width)) - kMeterRowGap : 0; }
QSize MeterList::sizeHint() const { return {340, heightForWidth(340)}; }
QSize MeterList::minimumSizeHint() const { return {180, heightForWidth(180)}; }
QRectF MeterList::trackRect(int index) const {
    if (index < 0 || index >= count()) return {};
    return {0, rowTop(index, width()) + labelHeight(index, width()) + kMeterAir, double(width()), double(kMeterTrack)};
}
QRectF MeterList::fillRect(int index) const {
    const QRectF track = trackRect(index);
    return track.isNull() ? track : QRectF(track.left(), track.top(), track.width() * std::clamp(meters_[index].share, 0.0, 1.0), track.height());
}
void MeterList::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    for (int i = 0; i < count(); i++) {
        const Bar& m = meters_[i];
        const bool quiet = i == comparison_;
        const double top = rowTop(i, width());
        const int label = labelWidth(width());
        p.setPen(quiet ? t.textSecondary : t.text);
        p.setFont(listLabelFont());
        p.drawText(QRectF(0, top + kFigureBase - QFontMetrics(listLabelFont()).ascent(), label, labelHeight(i, width()) + 2), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, m.label);
        p.setFont(listFigureFont());
        const QFontMetricsF figures(listFigureFont());
        p.drawText(QPointF(std::round(width() - figures.horizontalAdvance(m.percent)), top + kFigureBase), m.percent);
        paintBar(p, trackRect(i), quiet ? t.raisedHover : trackColor());
        paintBar(p, fillRect(i), quiet ? t.textSecondary : t.accent);
    }
}

// ---- Badge, Swatch

Badge::Badge(int number, int side, QWidget* parent) : QWidget(parent), number_(number) {
    setFixedSize(side, side);
    setAccessibleName(QStringLiteral("Spot %1").arg(number));
}
void Badge::setNumber(int number) { number_ = number; setAccessibleName(QStringLiteral("Spot %1").arg(number)); update(); }
void Badge::paintEvent(QPaintEvent*) {
    QPainter p(this);
    paintBadge(p, rect(), QString::number(number_));
}

Swatch::Swatch(Kind kind, QWidget* parent) : QWidget(parent), kind_(kind) { setFixedSize(18, 18); }
void Swatch::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    // the same two layers the map lays over its picture: 8 in 10, and on top of that, half
    const QColor most = blend(t.accent, kMostShade, t.background), half = blend(t.accent, kHalfShade, most);
    if (kind_ == Half) paintPanel(p, rect(), kBadgeRadius, half, t.accent, 2);
    else paintPanel(p, rect(), kBadgeRadius, most, blend(t.accent, .85, t.background));
}

QWidget* makeLegend() {
    const auto entry = [](Swatch::Kind kind, const QString& text) {
        QWidget* w = new QWidget;
        QHBoxLayout* h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(8);
        h->addWidget(new Swatch(kind));
        h->addWidget(makeHeading(text, 14, Tone::Secondary));
        return w;
    };
    QWidget* legend = new QWidget;
    FlowLayout* flow = new FlowLayout(legend, 18, 6);
    flow->addWidget(makeHeading(QStringLiteral("WHERE IT SHOULD END"), 14));
    flow->addWidget(entry(Swatch::Half, QStringLiteral("HALF OF GAMES END HERE")));
    flow->addWidget(entry(Swatch::Most, QStringLiteral("8 IN 10 END IN HERE")));
    return legend;
}

// ---- CheckBox

namespace { const int kCheck = 20; }

CheckBox::CheckBox(const QString& text, QWidget* parent) : QAbstractButton(parent) {
    setText(text);
    setCheckable(true);
    setFont(Theme::font(16));
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
QSize CheckBox::sizeHint() const { return {kCheck + 12 + QFontMetrics(font()).horizontalAdvance(text()) + 8, 28}; }
void CheckBox::mousePressEvent(QMouseEvent* e) { forgetKeyboardFocus(this); QAbstractButton::mousePressEvent(e); }
void CheckBox::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool on = isEnabled(), hover = on && underMouse();
    const QRectF mark(0, (height() - kCheck) / 2, kCheck, kCheck), words(mark.right() + 4, 0, width() - mark.right() - 4, height());
    if (isChecked()) {
        paintPanel(p, mark, kBadgeRadius, !on ? t.accentInactive : hover ? t.accentHover : t.accentFill);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.onAccent, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({mark.topLeft() + QPointF(5, 10.5), mark.topLeft() + QPointF(8.6, 14), mark.topLeft() + QPointF(15, 6.4)}));
    } else {
        paintPanel(p, mark, kBadgeRadius, hover ? t.raisedHover : t.raised, on ? t.textSecondary : t.outline);
    }
    p.setFont(font());
    p.setPen(on ? t.text : t.textSecondary);
    paintLine(p, words.adjusted(8, 0, 0, 0), text(), Qt::AlignLeft);
    if (showsKeyboardFocus(this)) paintFocusFrame(p, words);
}

// ---- Slider

namespace { const int kHandle = 18; }

Slider::Slider(QWidget* parent) : QSlider(Qt::Horizontal, parent) {
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setPageStep(10);
}
QSize Slider::sizeHint() const { return {260, 34}; }
QSize Slider::minimumSizeHint() const { return {120, 34}; }

void Slider::follow(const QPoint& point) {
    const int span = std::max(1, width() - kHandle);
    setValue(QStyle::sliderValueFromPosition(minimum(), maximum(), std::clamp(point.x() - kHandle / 2, 0, span), span));
}
void Slider::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) { QSlider::mousePressEvent(e); return; }
    forgetKeyboardFocus(this);
    setFocus(Qt::MouseFocusReason);
    setSliderDown(true);
    follow(e->position().toPoint());
    e->accept();
}
void Slider::mouseMoveEvent(QMouseEvent* e) {
    if (e->buttons().testFlag(Qt::LeftButton) && isSliderDown()) { follow(e->position().toPoint()); e->accept(); return; }
    QSlider::mouseMoveEvent(e);
}
void Slider::wheelEvent(QWheelEvent* e) { e->ignore(); }

void Slider::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool on = isEnabled();
    const int span = std::max(1, width() - kHandle), at = QStyle::sliderPositionFromValue(minimum(), maximum(), value(), span), y = height() / 2;
    paintPanel(p, QRectF(0, y - 2, width(), 4), 2, on ? t.outline : t.line);
    paintPanel(p, QRectF(0, y - 2, at + kHandle / 2, 4), 2, on ? t.accent : t.accentInactive);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(on ? t.text : t.textSecondary);
    p.drawEllipse(QRectF(at, y - kHandle / 2, kHandle, kHandle));
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect());
}

// ---- ComboBox

ComboBox::ComboBox(QWidget* parent) : QComboBox(parent) {
    setFont(Theme::font(15));
    view()->setFont(Theme::font(15));
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);                                 // by default the wheel would give it the keyboard
    setCursor(Qt::PointingHandCursor);
    setSizeAdjustPolicy(QComboBox::AdjustToContents);
}
QSize ComboBox::sizeHint() const {
    int widest = 0;
    const QFontMetrics metrics(font());
    for (int i = 0; i < count(); i++) widest = std::max(widest, metrics.horizontalAdvance(itemText(i)));
    return {widest + 14 + 38, 38};
}
QSize ComboBox::minimumSizeHint() const { return {std::min(sizeHint().width(), 120), 38}; }
void ComboBox::mousePressEvent(QMouseEvent* e) { forgetKeyboardFocus(this); QComboBox::mousePressEvent(e); }
void ComboBox::wheelEvent(QWheelEvent* e) { e->ignore(); }
void ComboBox::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool on = isEnabled(), hover = on && underMouse();
    paintPanel(p, rect(), kControlRadius, hover ? t.raisedHover : t.raised, on ? t.outline : t.line);
    p.setFont(font());
    p.setPen(on ? t.text : t.textSecondary);
    paintLine(p, QRectF(rect()).adjusted(14, 0, -36, 0), currentText(), Qt::AlignLeft);
    paintChevron(p, QPointF(width() - 19.5, height() / 2.0), 10, false, on ? t.text : t.textSecondary);
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect());
}

} // namespace rp
