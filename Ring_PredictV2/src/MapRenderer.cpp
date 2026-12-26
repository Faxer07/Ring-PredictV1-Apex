#include "MapRenderer.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QWheelEvent>

#include "MapPictures.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const double kSlim = .82;              // map lettering, as a share of its normal width
const int kGlideMs = 380;
const int kTapPause = 450;             // a second tap sooner than this is the same tap (a double click)
const int kKeyRun = 900;               // arrow keys closer together than this are one step for Undo

// Width of the close view, in radii of the ring it shows
double zoomWidth(int ring) { return ring <= 2 ? 2.26 : ring == 3 ? 2.7 : 3.0; }
// Meters per arrow key
double nudgeStep(int ring) { return ring <= 2 ? 10 : ring == 3 ? 5 : 2; }

QColor shade(QColor color, double alpha) { color.setAlphaF(float(alpha)); return color; }
// A pen as the canvas has it: flat ends, round corners, dashes given in pixels
QPen line(const QColor& color, double width, std::initializer_list<double> dashes = {}) {
    QPen pen(color, width, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin);
    if (dashes.size()) {
        QList<qreal> pattern;
        for (double d : dashes) pattern << d / width;
        pen.setDashPattern(pattern);
    }
    return pen;
}

using Shape = std::vector<QPointF>;
double areaOf(const Shape& pts) {
    double s = 0;
    for (size_t i = 0; i < pts.size(); i++) { const QPointF& p = pts[i]; const QPointF& q = pts[(i + 1) % pts.size()]; s += (p.x() * q.y() - q.x() * p.y()) / 2; }
    return s;
}
QPointF middleOf(const Shape& pts) {
    double x = 0, y = 0;
    const double s = 6 * areaOf(pts);
    for (size_t i = 0; i < pts.size(); i++) {
        const QPointF& p = pts[i]; const QPointF& q = pts[(i + 1) % pts.size()];
        const double t = p.x() * q.y() - q.x() * p.y();
        x += (p.x() + q.x()) * t; y += (p.y() + q.y()) * t;
    }
    return s != 0 ? QPointF(x / s, y / s) : pts.front();
}
bool holds(const Shape& pts, double x, double y) {
    bool hit = false;
    for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        const double a = pts[i].x(), b = pts[i].y(), p = pts[j].x(), q = pts[j].y();
        if ((b > y) != (q > y) && x < (p - a) * (y - b) / (q - b) + a) hit = !hit;
    }
    return hit;
}
// The part of a location that is inside the panel, or nothing if only a sliver is
Shape visiblePart(Shape pts, double w, double h, bool zoomed) {
    const struct { int axis; double limit, sign; } edges[4] = {{0, 8, 1}, {0, w - 8, -1}, {1, 8, 1}, {1, h - 8, -1}};
    for (const auto& e : edges) {
        Shape out;
        for (size_t i = 0; i < pts.size(); i++) {
            const QPointF p = pts[i], q = pts[(i + 1) % pts.size()];
            const double a = ((e.axis ? p.y() : p.x()) - e.limit) * e.sign, b = ((e.axis ? q.y() : q.x()) - e.limit) * e.sign;
            if (a >= 0) out.push_back(p);
            if (a * b < 0) out.push_back(p + (q - p) * (a / (a - b)));
        }
        pts = std::move(out);
        if (pts.size() < 3) return {};
    }
    return std::abs(areaOf(pts)) < (zoomed ? 1800 : 300) ? Shape{} : pts;
}

// The outline of the cells at or above a level, rounded off: each corner becomes a curve between the middles of its sides
QPainterPath smooth(const std::vector<std::vector<Point>>& loops) {
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const std::vector<Point>& loop : loops) {
        const size_t n = loop.size();
        if (n < 3) continue;
        const auto mid = [&](size_t i) { const Point& p = loop[i % n]; const Point& q = loop[(i + 1) % n]; return QPointF((p.x + q.x) / 2, (p.y + q.y) / 2); };
        path.moveTo(mid(0));
        for (size_t i = 1; i <= n; i++) path.quadTo(QPointF(loop[i % n].x, loop[i % n].y), mid(i));
        path.closeSubpath();
    }
    return path;
}

} // namespace

MapRenderer::MapRenderer(GameState* state, MapPictures* pictures, QWidget* parent) : QWidget(parent), state_(state), pictures_(pictures) {
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setInteractive(true);

    glide_.setDuration(kGlideMs);
    glide_.setStartValue(0.0);
    glide_.setEndValue(1.0);
    glide_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&glide_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        const double e = value.toDouble(), ratio = to_.span / from_.span, span = from_.span * std::pow(ratio, e);
        // the middle moves in step with the width, so the ring being zoomed on never swings out of the panel
        const double part = std::abs(ratio - 1) < .02 ? e : (from_.span - span) / (from_.span - to_.span);
        view_ = e >= 1 ? to_ : View{from_.x + (to_.x - from_.x) * part, from_.y + (to_.y - from_.y) * part, span};
        update();
    });
    pulse_.setDuration(700);
    pulse_.setStartValue(1.0);
    pulse_.setEndValue(0.0);
    pulse_.setEasingCurve(QEasingCurve::InQuad);
    connect(&pulse_, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(&pulse_, &QVariantAnimation::finished, this, [this] { update(); });
    dragTimer_.setSingleShot(true);
    connect(&dragTimer_, &QTimer::timeout, this, &MapRenderer::applyDrag);
    connect(state_, &GameState::changed, this, &MapRenderer::onStateChanged);

    shownMap_ = QStringLiteral("\n");                  // no map has this name, so the first look is at the whole map
    onStateChanged();
}

// ---- Views

MapRenderer::View MapRenderer::home() const {
    const MapInfo* m = state_->map();
    if (!m) return {};
    const std::optional<GameState::Ring> p = near_ ? state_->adjustable() : state_->parent();
    if (p) return {p->x, p->y, std::max(1.0, m->ringRadii[size_t(p->n) - 1] * zoomWidth(p->n))};
    return {m->viewCenter.x, m->viewCenter.y, std::max(1.0, m->viewSpan)};
}

void MapRenderer::glideTo(const View& to) {
    const bool running = glide_.state() == QAbstractAnimation::Running;
    if (running && to == to_) return;                  // already on its way there
    if (!running && to == view_) return;
    const bool still = !animated_ || !isVisible() || style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this) == 0;
    glide_.stop();
    if (still) { view_ = to; update(); return; }
    from_ = view_;
    to_ = to;
    glide_.start();
}

QPointF MapRenderer::toWidget(double x, double y) const {
    const double k = side() / view_.span;
    return {(x - view_.x) * k + width() / 2.0, (y - view_.y) * k + height() / 2.0};
}
Point MapRenderer::toMap(const QPointF& p) const {
    const double k = side() / view_.span;
    return {view_.x + (p.x() - width() / 2.0) / k, view_.y + (p.y() - height() / 2.0) / k};
}

bool MapRenderer::canZoom() const { return state_->map() && state_->adjustable().has_value(); }

void MapRenderer::setZoomedIn(bool on) {
    on = on && canZoom();
    if (on != near_) {
        near_ = on;
        glideTo(home());
        pointer();
        update();
    }
    if (announced_ != near_) { announced_ = near_; emit zoomChanged(near_); }
}

int MapRenderer::scaleUnit(double span) { return span > 1500 ? 250 : span > 500 ? 100 : span > 250 ? 50 : 25; }
QString MapRenderer::scaleLabel() const { return state_->map() ? QStringLiteral("%1 M").arg(scaleUnit(view_.span)) : QString(); }

QStringList MapRenderer::splitName(const QString& name) {
    const QStringList words = name.split(' ', Qt::SkipEmptyParts);
    if (name.size() < 11 || words.size() < 2) return {name};
    qsizetype best = 1, gap = 99;
    for (qsizetype i = 1; i < words.size(); i++) {
        const qsizetype d = std::abs(words.mid(0, i).join(' ').size() - words.mid(i).join(' ').size());
        if (d < gap) { gap = d; best = i; }
    }
    return {words.mid(0, best).join(' '), words.mid(best).join(' ')};
}

// A red frame that fades: "this is where to tap"
void MapRenderer::pulse() {
    if (!animated_ || !isVisible() || style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this) == 0) return;
    pulse_.stop();
    pulse_.start();
}

void MapRenderer::setPicturesShown(bool on) { picturesShown_ = on; update(); }
void MapRenderer::setCoveredAreas(const QList<QRectF>& areas) { covered_ = areas; update(); }

// ---- Following the session

void MapRenderer::onStateChanged() {
    const QString name = state_->mapName();
    const bool other = name != shownMap_;
    shownMap_ = name;
    if (other) { near_ = false; nudged_.reset(); }
    // back to the example ring (a new game, or the last ring undone): there is no ring of yours left to be close to
    const bool example = state_->isExample();
    if (example && !wasExample_) near_ = false;
    wasExample_ = example;
    near_ = near_ && canZoom();

    const Prediction& odds = state_->prediction();
    most_ = odds.hasOdds() ? smooth(PredictionEngine::contour(odds, odds.level80)) : QPainterPath();
    half_ = odds.hasOdds() ? smooth(PredictionEngine::contour(odds, odds.level50)) : QPainterPath();

    if (other || (grab_.active && grab_.moved)) { glide_.stop(); view_ = home(); }     // under a drag the view keeps up at once
    else glideTo(home());
    if (announced_ != near_) { announced_ = near_; emit zoomChanged(near_); }
    describe();
    pointer();
    update();
}

void MapRenderer::describe() {
    const MapInfo* m = state_->map();
    if (!m) { setAccessibleName(QStringLiteral("Map: none")); return; }
    const GameState::Ring f = state_->focus();
    const QString where = QString::fromStdString(placeName(*m, f.x, f.y));
    setAccessibleName(QStringLiteral("%1 map. %2 %3.").arg(state_->mapName(), f.example ? QStringLiteral("Example ring") : QStringLiteral("Ring %1").arg(f.n),
        where.startsWith("Beside ") || where.startsWith("Between ") ? where.left(1).toLower() + where.mid(1) : "at " + where));
}

void MapRenderer::setInteractive(bool on) {
    interactive_ = on;
    setFocusPolicy(on ? Qt::StrongFocus : Qt::NoFocus);
    setAttribute(Qt::WA_TransparentForMouseEvents, !on);
    setAccessibleDescription(on ? QStringLiteral("Click the map to place the ring. With the keyboard, arrow keys move the ring, further with Shift. "
                                                 "Enter zooms in and out, or puts a ring that is not on the map yet in the middle of it. Control+Z takes a step back.")
                                : QStringLiteral("A picture of where the last ring is likely to close."));
    if (!on) unsetCursor();
}

void MapRenderer::pointer() {
    if (!interactive_) { unsetCursor(); return; }
    setCursor(grab_.active && grab_.moved && grab_.drags ? Qt::ClosedHandCursor : near_ ? Qt::OpenHandCursor : Qt::CrossCursor);
}

// ---- Placing and moving rings

void MapRenderer::mousePressEvent(QMouseEvent* e) {
    const MapInfo* m = state_->map();
    if (e->button() != Qt::LeftButton || !m || !interactive_) { QWidget::mousePressEvent(e); return; }
    glide_.stop();                                     // a press cuts a running zoom short, so show where it ends
    view_ = home();
    update();
    const std::optional<GameState::Ring> here = state_->adjustable();
    const Point p = toMap(e->position());
    const bool onRing = here && std::hypot(p.x - here->x, p.y - here->y) < m->ringRadii[size_t(here->n) - 1];
    grab_ = Grab{true, here && (near_ || onRing), false, e->position(), e->position(), here ? Point{here->x, here->y} : Point{}, here ? here->n : state_->stage()};
    e->accept();
}

void MapRenderer::mouseMoveEvent(QMouseEvent* e) {
    if (!grab_.active) return;
    const QPointF d = e->position() - grab_.press;
    if (!grab_.moved) {
        if (std::hypot(d.x(), d.y()) < 8) return;      // still a tap
        grab_.moved = true;
        if (grab_.drags) state_->beginDrag();
        pointer();
    }
    if (!grab_.drags) return;
    grab_.last = e->position();
    // the odds are worked out again for every position, so keep to one position per frame
    if (!sinceDrag_.isValid() || sinceDrag_.elapsed() >= 12) applyDrag();
    else { dragWaiting_ = true; if (!dragTimer_.isActive()) dragTimer_.start(12); }
}

void MapRenderer::applyDrag() {
    dragWaiting_ = false;
    dragTimer_.stop();
    if (!grab_.active || !grab_.drags || !grab_.moved) return;
    sinceDrag_.restart();
    // zoomed in, the ring stays put and the map slides under it, so the ring moves the other way on the map
    const double per = view_.span / side() * (near_ ? -1 : 1);
    const QPointF d = grab_.last - grab_.press;
    state_->dragRing(grab_.ring, grab_.from.x + d.x() * per, grab_.from.y + d.y() * per);
}

void MapRenderer::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || !grab_.active) { QWidget::mouseReleaseEvent(e); return; }
    if (dragWaiting_) applyDrag();
    const Grab g = grab_;
    grab_.active = false;
    pointer();
    if (g.moved || !state_->map()) return;
    if (sinceTap_.isValid() && sinceTap_.elapsed() < kTapPause) return;
    sinceTap_.restart();
    const Point p = toMap(e->position());
    near_ = true;                                      // a placed ring is shown close up, ready to be adjusted
    state_->placeRing(state_->stage(), p.x, p.y);
}

void MapRenderer::keyPressEvent(QKeyEvent* e) {
    const MapInfo* m = state_->map();
    if (!m || !interactive_) { QWidget::keyPressEvent(e); return; }
    const int stage = state_->stage();
    const std::optional<GameState::Ring> here = state_->adjustable();
    const int dx = e->key() == Qt::Key_Left ? -1 : e->key() == Qt::Key_Right ? 1 : 0, dy = e->key() == Qt::Key_Up ? -1 : e->key() == Qt::Key_Down ? 1 : 0;
    if ((dx || dy) && here) {
        const bool run = sinceKey_.isValid() && sinceKey_.elapsed() <= kKeyRun && nudged_ && nudged_->n == here->n && nudged_->x == here->x && nudged_->y == here->y;
        if (!run) state_->beginDrag();
        sinceKey_.restart();
        const double by = nudgeStep(here->n) * (e->modifiers().testFlag(Qt::ShiftModifier) ? 5 : 1);
        state_->dragRing(here->n, here->x + dx * by, here->y + dy * by);
        nudged_ = state_->adjustable();
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space) {
        if (e->isAutoRepeat()) return;
        if (here) toggleZoom();
        else {                                         // no ring yet: start it in the middle of what is on show
            const View v = home();
            near_ = true;
            state_->placeRing(stage, v.x, v.y);
        }
        return;
    }
    if (e->matches(QKeySequence::Undo)) { state_->undo(); return; }
    QWidget::keyPressEvent(e);
}

void MapRenderer::wheelEvent(QWheelEvent* e) {
    const int turn = e->angleDelta().y();
    if (!interactive_ || !wheelZooms_ || !turn || !canZoom() || (turn > 0) == near_) { e->ignore(); return; }
    setZoomedIn(turn > 0);
    e->accept();
}

void MapRenderer::focusInEvent(QFocusEvent* e) { QWidget::focusInEvent(e); update(); }
void MapRenderer::focusOutEvent(QFocusEvent* e) { QWidget::focusOutEvent(e); update(); }

// ---- Drawing

const QPainterPath& MapRenderer::lettering(const QString& text, int pixels, bool bold) {
    const QString key = QString::number(pixels) + (bold ? 'b' : 'r') + text;
    auto it = letters_.find(key);
    if (it == letters_.end()) {
        if (letters_.size() > 3000) letters_.clear();
        QPainterPath path;
        path.addText(0, 0, Theme::font(pixels, bold), text);
        it = letters_.insert(key, path);
    }
    return *it;
}

void MapRenderer::paintEvent(QPaintEvent*) {
    QPainter c(this);
    const ThemeColors& t = colors();
    const MapInfo* m = state_->map();
    if (!m) { c.fillRect(rect(), t.background); return; }
    c.setRenderHint(QPainter::Antialiasing);
    c.setRenderHint(QPainter::SmoothPixmapTransform);

    const QColor ink = t.background, own = t.text, hot = t.accent;       // white: the rings you place. Red: where it ends
    const double w = width(), h = height(), css = side(), k = css / view_.span;
    const auto X = [&](double x) { return (x - view_.x) * k + w / 2; };
    const auto Y = [&](double y) { return (y - view_.y) * k + h / 2; };
    const GameState::Ring f = state_->focus();
    const Prediction& res = state_->prediction();
    const StageTuning& S = stageTuning(f.n);
    const double rx = X(f.x), ry = Y(f.y), rr = m->ringRadii[size_t(f.n) - 1] * k;
    const auto circle = [&](double x, double y, double r, const QPen& pen) { c.setBrush(Qt::NoBrush); c.setPen(pen); c.drawEllipse(QPointF(x, y), r, r); };
    const auto advance = [&](const QString& s, int px, bool bold) { return QFontMetricsF(Theme::font(px, bold)).horizontalAdvance(s); };
    // lettering with a dark edge, set a little narrow so more place names fit; (x, y) is the baseline's middle or left end
    const auto type = [&](const QString& s, double x, double y, const QColor& color, double edge, int px, bool bold, bool centered) {
        const QPainterPath& glyphs = lettering(s, px, bold);
        c.save();
        c.translate(x, y);
        c.scale(kSlim, 1);
        if (centered) c.translate(-advance(s, px, bold) / 2, 0);
        if (edge > 0) c.strokePath(glyphs, QPen(shade(ink, .88), edge, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        c.fillPath(glyphs, color);
        c.restore();
    };

    // the map picture, or its locations as flat shapes when there is none
    QColor sea(QString::fromStdString(m->background));
    c.fillRect(rect(), sea.isValid() ? sea : QColor(0x14, 0x14, 0x14));
    const QList<QImage>* art = picturesShown_ ? &pictures_->art(*m) : nullptr;
    if (art && !art->isEmpty() && m->sizeMeters > 0) {
        // the smallest copy that still has a pixel for every pixel of the screen
        const double across = m->sizeMeters * k * devicePixelRatioF();
        qsizetype level = 0;
        while (level + 1 < art->size() && art->at(level + 1).width() >= across) level++;
        const QImage& picture = art->at(level);
        const Point a = toMap(QPointF(0, 0)), b = toMap(QPointF(w, h));
        const double x0 = std::max(0.0, a.x), y0 = std::max(0.0, a.y), x1 = std::min(m->sizeMeters, b.x), y1 = std::min(m->sizeMeters, b.y);
        if (x1 > x0 && y1 > y0) {
            const double px = picture.width() / m->sizeMeters, py = picture.height() / m->sizeMeters;
            c.drawImage(QRectF(X(x0), Y(y0), (x1 - x0) * k, (y1 - y0) * k), picture, QRectF(x0 * px, y0 * py, (x1 - x0) * px, (y1 - y0) * py));
        }
    } else {
        c.setPen(QPen(shade(own, .28), 1));
        c.setBrush(shade(own, .08));
        for (const Poi& z : m->pois) {
            if (z.outline.size() < 3) continue;
            QPolygonF shape;
            for (const Point& p : z.outline) shape << QPointF(X(p.x), Y(p.y));
            c.drawPolygon(shape);
        }
    }

    // the odds, kept to where the ring can still close
    if (res.hasOdds() && !(most_.isEmpty() && half_.isEmpty())) {
        c.save();
        QPainterPath reach;
        const double r = (res.limit + S.tap * .8) * k;
        reach.addEllipse(QPointF(rx, ry), r, r);
        c.setClipPath(reach);
        QTransform meters;
        meters.translate(X(0), Y(0));
        meters.scale(k, k);
        const QPainterPath most = meters.map(most_), half = meters.map(half_);
        c.fillPath(most, shade(hot, kMostShade));
        c.fillPath(half, shade(hot, kHalfShade));
        c.strokePath(most, QPen(shade(hot, .85), 1));
        c.strokePath(half, QPen(t.accentHover, 1.6));
        c.restore();
    }

    // everything outside the ring steps back
    QPainterPath outside;
    outside.addRect(QRectF(rect()));
    outside.addEllipse(QPointF(rx, ry), rr, rr);
    c.fillPath(outside, shade(ink, .32));

    // your other rings, thin; a ring still to come is dashed
    for (int n = 2; n <= 4; n++) {
        const std::optional<Point> p = state_->ring(n);
        if (!p || n == f.n) continue;
        const double r = m->ringRadii[size_t(n) - 1] * k;
        if (n > f.n) { circle(X(p->x), Y(p->y), r, line(shade(ink, .6), 3.5, {6, 5})); circle(X(p->x), Y(p->y), r, line(shade(own, .75), 1.5, {6, 5})); }
        else { circle(X(p->x), Y(p->y), r, line(shade(ink, .6), 3.5)); circle(X(p->x), Y(p->y), r, line(shade(own, .75), 1.5)); }
    }
    // the ring the odds come from; the example ring is dashed
    circle(rx, ry, rr, line(ink, 6.5));
    circle(rx, ry, rr, f.example ? line(own, 3, {10, 7}) : line(own, 3));

    std::vector<QRectF> taken(covered_.begin(), covered_.end());
    const auto isFree = [&](const QRectF& b) {
        if (!(b.left() > 3 && b.top() > 3 && b.right() < w - 3 && b.bottom() < h - 3)) return false;
        return std::none_of(taken.begin(), taken.end(), [&](const QRectF& q) { return b.left() < q.right() && b.right() > q.left() && b.top() < q.bottom() && b.bottom() > q.top(); });
    };
    const auto cross = [&](double x, double y, double s, double width, const QColor& color) {
        c.setPen(line(color, width));
        c.drawLine(QPointF(x - s, y), QPointF(x + s, y));
        c.drawLine(QPointF(x, y - s), QPointF(x, y + s));
    };
    // the pull center, with a dotted line to the ring
    const double px0 = X(m->pullCenter.x), py0 = Y(m->pullCenter.y), gone = std::hypot(rx - px0, ry - py0);
    const bool seen = px0 > 0 && px0 < w && py0 > 0 && py0 < h;
    if (seen && gone > 24) {
        const double a = (rx - px0) / gone, b = (ry - py0) / gone;
        c.setPen(line(shade(own, .69), 2, {1, 6}));
        c.drawLine(QPointF(px0 + a * 13, py0 + b * 13), QPointF(rx - a * 9, ry - b * 9));
    }
    if (seen) { cross(px0, py0, 9, 6, ink); cross(px0, py0, 9, 2.2, own); taken.push_back(QRectF(px0 - 13, py0 - 13, 26, 26)); }
    // the middle of the ring
    c.setPen(line(ink, 2));
    c.setBrush(own);
    c.drawRect(QRectF(rx - 4, ry - 4, 8, 8));
    taken.push_back(QRectF(rx - 7, ry - 7, 14, 14));

    // the three spots: a dashed circle each, and a numbered badge
    const double big = css > 520 ? 1.2 : 1;
    const bool zoomed = view_.span < m->ringRadii[size_t(f.n) - 1] * 4;
    c.save();
    QPainterPath within;
    within.addEllipse(QPointF(rx, ry), rr, rr);
    c.setClipPath(within);
    for (const Spot& s : res.spots) { circle(X(s.x), Y(s.y), S.spot * k, line(shade(ink, .56), 3.4, {5, 4})); circle(X(s.x), Y(s.y), S.spot * k, line(hot, 1.5, {5, 4})); }
    c.restore();
    for (int i = int(res.spots.size()) - 1; i >= 0; i--) {
        const Spot& s = res.spots[size_t(i)];
        const double x = X(s.x), y = Y(s.y), r = (i ? 9 : 12) * big * (zoomed ? 1.15 : 1), low = zoomed ? 26 * big : 0;
        if (zoomed) {                                  // close up there is room for the figure too
            const bool above = std::hypot(x - rx, y + (r + 12 * big) - ry) < (i ? 24 : 30) * big;
            type(GameState::percentText(s.p), x, above ? y - (r + 6) : y + (r + (i ? 18 : 23) * big), own, 5, int(std::lround((i ? 18 : 25) * big)), true, true);
        }
        c.setPen(line(ink, 2));
        c.setBrush(hot);
        c.drawRect(QRectF(x - r, y - r, 2 * r, 2 * r));
        const QString number = QString::number(i + 1);
        const int px = int(std::lround(r * 1.55));
        c.save();
        c.translate(x - advance(number, px, true) / 2, y + r * .52);
        c.fillPath(lettering(number, px, true), t.onAccent);
        c.restore();
        taken.push_back(QRectF(x - r - 5, y - r - 3 - low, 2 * r + 10, 2 * r + 6 + 2 * low));
    }

    // the scale, inside the corner bracket
    const int unit = scaleUnit(view_.span);
    const QString scale = QStringLiteral("%1 M").arg(unit);
    const double len = unit * k, wide = len + 26 + advance(scale, 13, false) * kSlim;
    taken.push_back(QRectF(0, 0, wide + 24, 48));
    c.fillRect(QRectF(18, 18, wide, 24), shade(ink, .75));
    c.setPen(line(hot, 1.5));
    c.setBrush(Qt::NoBrush);
    c.drawPolyline(QPolygonF({QPointF(26, 26), QPointF(26, 32), QPointF(26 + len, 32), QPointF(26 + len, 26)}));
    type(scale, 33 + len, 34.5, own, 0, 13, false, false);

    // names, biggest locations first, wherever one fits
    const double size = (zoomed ? 14 : 12) * (css > 520 ? 1.12 : 1);
    const int namePx = int(std::lround(size));
    const QColor away = own.darker(118);               // names outside the ring are a shade quieter
    const auto fits = [&](const QStringList& lines, const QPointF& at, bool overLine = false) {
        double widest = 0;
        for (const QString& s : lines) widest = std::max(widest, advance(s, namePx, true) * kSlim);
        const double tall = lines.size() * size;
        const QRectF b(at.x() - widest / 2 - 2, at.y() - tall / 2 - 1, widest + 4, tall + 2);
        const double nearest = std::hypot(std::max({b.left() - rx, 0.0, rx - b.right()}), std::max({b.top() - ry, 0.0, ry - b.bottom()}));
        const double farthest = std::hypot(std::max(rx - b.left(), b.right() - rx), std::max(ry - b.top(), b.bottom() - ry));
        if (!isFree(b) || (!overLine && nearest < rr + 5 && farthest > rr - 5)) return false;    // taken, or on the ring's line
        for (qsizetype i = 0; i < lines.size(); i++) type(lines[i], at.x(), at.y() - tall / 2 + size * (i + .8), nearest > rr ? away : own, 3.5, namePx, true, true);
        taken.push_back(b.adjusted(-size * .6, 0, size * .6, 0));        // names side by side must not read as one
        return true;
    };
    if (seen) for (double off : {23.0, -23.0, 34.0}) if (fits({QStringLiteral("PULL CENTER")}, QPointF(px0, py0 + off))) break;

    std::vector<const Poi*> order;
    for (const Poi& z : m->pois) if (!z.isPlaceholder()) order.push_back(&z);
    std::stable_sort(order.begin(), order.end(), [](const Poi* a, const Poi* b) { return a->area() > b->area(); });
    struct Name { QStringList lines; QPointF at; Shape ground; };
    std::vector<Name> names;
    for (const Poi* z : order) {
        Name n{splitName(QString::fromStdString(z->name).toUpper()), QPointF(X(z->x), Y(z->y)), {}};
        if (z->outline.size() >= 3) for (const Point& p : z->outline) n.ground.push_back(QPointF(X(p.x), Y(p.y)));
        else for (int i = 0; i < 16; i++) n.ground.push_back(n.at + QLineF::fromPolar(kBareRadius * k, i * 22.5).p2());
        n.ground = visiblePart(std::move(n.ground), w, h, zoomed);
        if (n.ground.empty()) continue;
        if (!holds(n.ground, n.at.x(), n.at.y())) n.at = middleOf(n.ground);
        names.push_back(std::move(n));
    }
    // at the location's own point, or else at the nearest free place inside it, or up to so many pixels beside it
    const double gap = zoomed ? 14 : 8;
    const auto write = [&](const Name& n, bool overLine, double beside) {
        if (fits(n.lines, n.at, overLine)) return true;
        double left = 1e9, top = 1e9, right = -1e9, bottom = -1e9;
        for (const QPointF& p : n.ground) { left = std::min(left, p.x()); right = std::max(right, p.x()); top = std::min(top, p.y()); bottom = std::max(bottom, p.y()); }
        std::vector<QPointF> places;
        for (double q = top - beside + gap; q < bottom + beside; q += gap) for (double p = left - beside + gap; p < right + beside; p += gap) if (beside > 0 || holds(n.ground, p, q)) places.push_back(QPointF(p, q));
        std::sort(places.begin(), places.end(), [&](const QPointF& p, const QPointF& q) { return std::hypot(p.x() - n.at.x(), p.y() - n.at.y()) < std::hypot(q.x() - n.at.x(), q.y() - n.at.y()); });
        return std::any_of(places.begin(), places.end(), [&](const QPointF& place) { return fits(n.lines, place, overLine); });
    };
    const auto writeAll = [&](bool overLine, double beside) { std::erase_if(names, [&](const Name& n) { return write(n, overLine, beside); }); };
    writeAll(false, 0);
    // the whole map names every location: those still without a place may cross the ring's line, or stand beside their location
    if (!zoomed) { writeAll(true, 0); writeAll(true, 40); }

    // corner brackets
    c.setPen(line(hot, 1.5));
    c.setBrush(Qt::NoBrush);
    const double corners[4][4] = {{10, 10, 1, 1}, {w - 10, 10, -1, 1}, {10, h - 10, 1, -1}, {w - 10, h - 10, -1, -1}};
    for (const auto& q : corners) c.drawPolyline(QPolygonF({QPointF(q[0] + 24 * q[2], q[1]), QPointF(q[0], q[1]), QPointF(q[0], q[1] + 24 * q[3])}));

    if (pulse_.state() == QAbstractAnimation::Running) {
        const double strength = pulse_.currentValue().toDouble();
        c.setRenderHint(QPainter::Antialiasing, false);
        c.setPen(QPen(shade(hot, strength), 4));
        c.drawRect(rect().adjusted(2, 2, -3, -3));
    }
    // the keyboard is here
    if (showsKeyboardFocus(this)) paintFocusFrame(c, rect());
}

} // namespace rp
