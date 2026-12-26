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
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolTip>
#include <QVBoxLayout>

#include "Theme.h"

namespace rp {

namespace {

// A rectangle with a line of whole pixels around it: no blur at any size
void box(QPainter& p, const QRect& r, const QColor& fill, const QColor& edge, int width) {
    if (edge.alpha() && width > 0) {
        p.fillRect(r, edge);
        p.fillRect(r.adjusted(width, width, -width, -width), fill.alpha() == 255 ? fill : colors().background);
        if (fill.alpha() != 255 && fill.alpha()) p.fillRect(r.adjusted(width, width, -width, -width), fill);
    } else if (fill.alpha()) {
        p.fillRect(r, fill);
    }
}

int wrappedHeight(const QFont& font, const QString& text, int width) {
    if (text.isEmpty()) return 0;
    return QFontMetrics(font).boundingRect(QRect(0, 0, std::max(1, width), 100000), Qt::TextWordWrap | Qt::AlignLeft, text).height();
}

void forgetKeyboardFocus(QWidget* w) { w->window()->setAttribute(Qt::WA_KeyboardFocusChange, false); }

} // namespace

QLabel* makeLabel(const QString& text, double pixels, bool bold, Tone tone, bool wrap) {
    QLabel* label = new QLabel(text);
    label->setFont(Theme::font(pixels, bold));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(wrap);
    if (tone == Tone::Secondary) label->setProperty("tone", "secondary");
    else if (tone == Tone::OnAccent) label->setProperty("tone", "on-accent");
    return label;
}

bool showsKeyboardFocus(const QWidget* widget) { return widget->hasFocus() && widget->window()->testAttribute(Qt::WA_KeyboardFocusChange); }

void paintFocusFrame(QPainter& painter, const QRectF& rect) {
    const QRect r = rect.toAlignedRect();
    const ThemeColors& t = colors();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (int i = 0; i < 3; i++) {
        painter.setPen(i < 2 ? t.text : t.background);          // two pixels of white, then one of black inside them
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(r.adjusted(i, i, -i - 1, -i - 1));
    }
    painter.restore();
}

void paintBadge(QPainter& painter, const QRectF& rect, const QString& number) {
    const ThemeColors& t = colors();
    painter.save();
    painter.fillRect(rect, t.accent);
    painter.setFont(Theme::font(std::max(9.0, rect.height() * .62), true));
    painter.setPen(t.onAccent);
    painter.drawText(rect, Qt::AlignCenter, number);
    painter.restore();
}

QColor blend(const QColor& top, double strength, const QColor& under) {
    const double a = std::clamp(strength, 0.0, 1.0);
    return QColor::fromRgbF(float(top.redF() * a + under.redF() * (1 - a)), float(top.greenF() * a + under.greenF() * (1 - a)),
                            float(top.blueF() * a + under.blueF() * (1 - a)));
}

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

Button::Button(const QString& text, Style style, QWidget* parent) : QAbstractButton(parent), style_(style) {
    setText(text);
    setFont(Theme::font(15, true));
    setCheckable(style == Choice || style == Nav);
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    if (style == Nav || style == NavAction || style == OnMap) setCompact(true);
}

void Button::setCompact(bool on) {
    compact_ = on;
    setFont(Theme::font(on ? 14 : 15, true));
    updateGeometry();
    update();
}

QSize Button::sizeHint() const {
    const int letters = QFontMetrics(font()).horizontalAdvance(text());
    return {letters + (compact_ ? 28 : 44), compact_ ? 34 : 46};
}
QSize Button::minimumSizeHint() const { return {std::min(sizeHint().width(), style_ == Choice ? 64 : sizeHint().width()), sizeHint().height()}; }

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
    const QColor none(0, 0, 0, 0);
    QColor fill = none, edge = none, ink = t.text;
    int line = 1;
    switch (style_) {
    case Filled:
        fill = !on ? t.accentInactive : hover && !down ? t.accentHover : t.accent;
        ink = on ? t.onAccent : t.text;
        break;
    case Outlined:
        line = 2;
        edge = on ? t.accent : t.accentInactive;
        fill = down ? t.accentInactive : hover ? t.raised : t.background;
        ink = on ? t.text : t.textSecondary;
        break;
    case Choice:
        if (chosen) { fill = !on ? t.accentInactive : hover && !down ? t.accentHover : t.accent; ink = on ? t.onAccent : t.text; }
        else { edge = hover ? t.accent : t.accentInactive; fill = down ? t.accentInactive : hover ? t.raised : t.background; ink = on ? t.text : t.textSecondary; }
        break;
    case Nav:
        if (chosen || down) { fill = t.background; ink = t.text; }
        else { ink = t.onAccent; if (hover) { edge = t.onAccent; line = 2; fill = t.accent; } }
        break;
    case NavAction:
        fill = down ? t.accentInactive : hover ? t.raised : t.background;
        break;
    case OnMap:
        edge = t.accent;
        fill = down ? t.accentInactive : hover ? t.raised : t.background;
        break;
    }
    box(p, rect(), fill, edge, line);
    p.setFont(font());
    p.setPen(ink);
    const QRect letters = rect().adjusted(8, down ? 1 : 0, -8, down ? 1 : 0);
    p.drawText(letters, Qt::AlignCenter, QFontMetrics(font()).elidedText(text(), Qt::ElideRight, letters.width()));
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect());
}

// ---- RingCard

namespace {
const int kCardPad = 12, kIcon = 36, kCardGap = 8;
QFont cardTitleFont() { return Theme::font(18, true); }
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

QRect RingCard::iconRect() const { return {kCardPad, kCardPad, kIcon, kIcon}; }
int RingCard::heightForWidth(int width) const {
    const int caption = wrappedHeight(cardCaptionFont(), caption_, width - 2 * kCardPad);
    return kCardPad + kIcon + (caption ? kCardGap + caption : 0) + kCardPad;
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
    const QColor ink = chosen ? t.onAccent : t.text, quiet = chosen ? t.onAccent : t.textSecondary;
    if (chosen) p.fillRect(rect(), hover && !down ? t.accentHover : t.accent);
    else box(p, rect(), down ? t.accentInactive : hover ? t.raised : t.background, hover ? t.accent : t.accentInactive, 1);

    // four circles, one inside the other; this card's ring is the strong one
    const QRect icon = iconRect();
    const QPointF middle(icon.left() + kIcon / 2, icon.top() + kIcon / 2);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    const double radii[4] = {16.5, 12.5, 8.5, 4.5};
    for (int n = 1; n <= 4; n++) {
        p.setPen(QPen(n == ring_ ? ink : quiet, n == ring_ ? 3 : 1));
        p.drawEllipse(middle, radii[n - 1], radii[n - 1]);
    }
    p.setRenderHint(QPainter::Antialiasing, false);

    p.setFont(cardTitleFont());
    p.setPen(ink);
    p.drawText(QRect(icon.right() + 11, icon.top(), width() - icon.right() - 11 - kCardPad, kIcon), Qt::AlignVCenter | Qt::AlignLeft, text());
    if (placed_) p.fillRect(QRect(width() - kCardPad - 8, kCardPad, 8, 8), ink);                 // on the map
    if (!caption_.isEmpty()) {
        p.setFont(cardCaptionFont());
        p.setPen(quiet);
        p.drawText(QRect(kCardPad, kCardPad + kIcon + kCardGap, width() - 2 * kCardPad, height()), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, caption_);
    }
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect());
}

// ---- WarningPanel

WarningPanel::WarningPanel(QWidget* parent) : QWidget(parent), label_(makeLabel(QString(), 15, true, Tone::OnAccent, true)) {
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 12);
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
void WarningPanel::paintEvent(QPaintEvent*) { QPainter(this).fillRect(rect(), colors().accent); }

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
    QPainter(this).fillRect(QRect(inside.left(), inside.top(), 4, inside.height()), colors().accent);
}

// ---- BarChart

namespace {
const int kRow = 30, kBar = 14, kValueGap = 8;
QFont barLabelFont() { return Theme::font(13); }
QFont barValueFont() { return Theme::font(13, true); }
bool isRest(const Bar& bar) { return bar.label == QLatin1String("ELSEWHERE"); }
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
    c.label = std::ceil(std::min(label, width() * .46)) + 12;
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
QSize BarChart::minimumSizeHint() const { return {220, rows() * kRow}; }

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
        const QRectF mark = barRect(i);
        const QRect row(0, i * kRow, width(), kRow);
        if (i == hover_) p.fillRect(row, t.raised);
        p.setFont(barLabelFont());
        const bool quiet = isRest(bar) || i == comparison_;
        p.setPen(quiet ? t.textSecondary : t.text);
        p.drawText(QRectF(0, row.top(), c.label - 12, kRow), Qt::AlignVCenter | Qt::AlignLeft, QFontMetricsF(barLabelFont()).elidedText(bar.label, Qt::ElideRight, c.label - 12));
        p.fillRect(mark, i == comparison_ ? t.textSecondary : isRest(bar) ? t.accentInactive : t.accent);
        p.setFont(barValueFont());
        p.setPen(t.text);
        p.drawText(QRectF(mark.right() + kValueGap, row.top(), width() - mark.right() - kValueGap, kRow), Qt::AlignVCenter | Qt::AlignLeft, bar.percent);
    }
}

// ---- MeterRow

namespace {
const int kMeterGap = 12, kTrack = 5, kFigure = 34;
QFont meterFigureFont() { return Theme::font(kFigure, true); }
QFont meterLabelFont() { return Theme::font(13); }
}

MeterRow::MeterRow(QWidget* parent) : QWidget(parent) {
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void MeterRow::setMeters(const QList<Bar>& meters, int comparison) {
    meters_ = meters;
    comparison_ = comparison;
    QStringList said;
    for (const Bar& m : meters_) said << m.label + ": " + m.percent;
    setAccessibleName(said.join(QStringLiteral(". ")));
    updateGeometry();
    update();
}

bool MeterRow::stacked(int width) const { return width < 150 * std::max(1, count()) + kMeterGap * (count() - 1); }
int MeterRow::tileHeight(int width) const {
    if (!count()) return 0;
    if (stacked(width)) return kTrack + 10 + kFigure + 8;
    const int tile = (width - kMeterGap * (count() - 1)) / count();
    int label = 0;
    for (const Bar& m : meters_) label = std::max(label, wrappedHeight(meterLabelFont(), m.label, tile));
    return kTrack + 12 + kFigure + 8 + label + 2;
}
QRectF MeterRow::tileRect(int index, int width) const {
    const int tall = tileHeight(width);
    if (stacked(width)) return {0, double(index * (tall + kMeterGap)), double(width), double(tall)};
    const double tile = (width - kMeterGap * (count() - 1)) / double(count());
    return {std::round(index * (tile + kMeterGap)), 0, std::floor(tile), double(tall)};
}
int MeterRow::heightForWidth(int width) const {
    if (!count()) return 0;
    return stacked(width) ? count() * tileHeight(width) + (count() - 1) * kMeterGap : tileHeight(width);
}
QSize MeterRow::sizeHint() const { return {600, heightForWidth(600)}; }
QSize MeterRow::minimumSizeHint() const { return {200, heightForWidth(200)}; }

QRectF MeterRow::trackRect(int index) const {
    if (index < 0 || index >= count()) return {};
    const QRectF tile = tileRect(index, width());
    return {tile.left(), tile.top(), tile.width(), double(kTrack)};
}
QRectF MeterRow::fillRect(int index) const {
    const QRectF track = trackRect(index);
    if (track.isNull()) return {};
    return {track.left(), track.top(), track.width() * std::clamp(meters_[index].share, 0.0, 1.0), track.height()};
}

void MeterRow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool column = stacked(width());
    for (int i = 0; i < count(); i++) {
        const Bar& m = meters_[i];
        const bool quiet = i == comparison_;
        const QRectF tile = tileRect(i, width());
        p.fillRect(trackRect(i), blend(t.textSecondary, .28, t.background));
        p.fillRect(fillRect(i), quiet ? t.textSecondary : t.accent);
        p.setFont(meterFigureFont());
        p.setPen(quiet ? t.textSecondary : t.text);
        const double top = tile.top() + kTrack + (column ? 10 : 12);
        const double figure = QFontMetricsF(meterFigureFont()).horizontalAdvance(m.percent);
        p.drawText(QRectF(tile.left(), top, tile.width(), kFigure), Qt::AlignLeft | Qt::AlignVCenter, m.percent);
        p.setFont(meterLabelFont());
        p.setPen(quiet ? t.textSecondary : t.text);
        if (column) p.drawText(QRectF(tile.left() + figure + 16, top, tile.width() - figure - 16, kFigure), Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, m.label);
        else p.drawText(QRectF(tile.left(), top + kFigure + 8, tile.width(), tile.height()), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m.label);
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
    if (kind_ == Half) box(p, rect(), half, t.accentHover, 2);
    else box(p, rect(), most, blend(t.accent, .85, t.background), 1);
}

QWidget* makeLegend() {
    const auto entry = [](Swatch::Kind kind, const QString& text) {
        QWidget* w = new QWidget;
        QHBoxLayout* h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(7);
        h->addWidget(new Swatch(kind));
        h->addWidget(makeLabel(text, 13));
        return w;
    };
    QWidget* legend = new QWidget;
    FlowLayout* flow = new FlowLayout(legend, 18, 6);
    flow->addWidget(makeLabel(QStringLiteral("WHERE IT SHOULD END"), 13, true));
    flow->addWidget(entry(Swatch::Half, QStringLiteral("HALF OF GAMES END HERE")));
    flow->addWidget(entry(Swatch::Most, QStringLiteral("8 IN 10 END IN HERE")));
    return legend;
}

// ---- CheckBox

CheckBox::CheckBox(const QString& text, QWidget* parent) : QAbstractButton(parent) {
    setText(text);
    setCheckable(true);
    setFont(Theme::font(15));
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
QSize CheckBox::sizeHint() const { return {22 + 12 + QFontMetrics(font()).horizontalAdvance(text()) + 6, 34}; }
void CheckBox::mousePressEvent(QMouseEvent* e) { forgetKeyboardFocus(this); QAbstractButton::mousePressEvent(e); }
void CheckBox::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool on = isEnabled(), hover = on && underMouse();
    const QRect mark(2, (height() - 22) / 2, 22, 22);
    if (isChecked()) {
        p.fillRect(mark, !on ? t.accentInactive : hover ? t.accentHover : t.accent);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(on ? t.onAccent : t.text, 2.6, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.drawPolyline(QPolygonF({QPointF(mark.left() + 5, mark.top() + 11.5), QPointF(mark.left() + 9.5, mark.top() + 16), QPointF(mark.left() + 17, mark.top() + 6.5)}));
        p.setRenderHint(QPainter::Antialiasing, false);
    } else {
        box(p, mark, hover ? t.raised : t.background, on ? t.textSecondary : t.accentInactive, 2);
    }
    p.setFont(font());
    p.setPen(on ? t.text : t.textSecondary);
    p.drawText(QRect(mark.right() + 13, 0, width(), height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    if (showsKeyboardFocus(this)) paintFocusFrame(p, QRect(0, mark.top() - 2, width(), mark.height() + 4));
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
    p.fillRect(QRect(0, y - 1, width(), 2), on ? t.textSecondary : t.accentInactive);
    p.fillRect(QRect(0, y - 3, at + kHandle / 2, 6), on ? t.accent : t.accentInactive);
    const QRect handle(at, y - kHandle / 2, kHandle, kHandle);
    box(p, handle, on ? t.text : t.textSecondary, t.background, 1);
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect());
}

// ---- ComboBox

ComboBox::ComboBox(QWidget* parent) : QComboBox(parent) {
    setFont(Theme::font(15, true));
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
    return {widest + 14 + 34, 40};
}
QSize ComboBox::minimumSizeHint() const { return {std::min(sizeHint().width(), 120), 40}; }
void ComboBox::mousePressEvent(QMouseEvent* e) { forgetKeyboardFocus(this); QComboBox::mousePressEvent(e); }
void ComboBox::wheelEvent(QWheelEvent* e) { e->ignore(); }
void ComboBox::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool on = isEnabled(), hover = on && underMouse();
    box(p, rect(), hover ? t.raised : t.background, on ? t.accent : t.accentInactive, 1);
    p.setFont(font());
    p.setPen(on ? t.text : t.textSecondary);
    const QRect letters = rect().adjusted(14, 0, -34, 0);
    p.drawText(letters, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(font()).elidedText(currentText(), Qt::ElideRight, letters.width()));
    // a small arrow, pointing down
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF tip(width() - 19, height() / 2.0 + 4);
    QPainterPath arrow;
    arrow.moveTo(tip + QPointF(-6, -7));
    arrow.lineTo(tip + QPointF(6, -7));
    arrow.lineTo(tip);
    arrow.closeSubpath();
    p.fillPath(arrow, on ? t.accent : t.accentInactive);
    p.setRenderHint(QPainter::Antialiasing, false);
    if (showsKeyboardFocus(this)) paintFocusFrame(p, rect());
}

} // namespace rp
