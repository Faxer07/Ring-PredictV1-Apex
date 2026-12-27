#include "OverlayWindow.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

#include "GameState.h"
#include "SettingsManager.h"
#include "Theme.h"
#include "Widgets.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
#endif

namespace rp {

namespace {

const double kAdjustOpacity = 0.9;                 // while it is being moved it has to be easy to see
// 100% is drawn a hair under 1. On Windows only a layered window lets clicks through to the game, and a window
// that is not fully opaque is a layered one in every Qt version and in both of the overlay's modes.
const double kSolid = 0.998;

// What the overlay says, worked out from the session
struct View {
    QString header;
    bool hasSpot = false;
    QString percent, location, offset;
    double share = 0;
    QStringList alternatives;                      // "25% — LOCATION", best first
    QStringList alternativeOffsets;                // "120 M WEST OF CENTER", one for each alternative
    QString body;                                  // in place of the odds: no ring yet, or why there are none
    QString foot;                                  // under it all: a message, or how sure the last reading is
    bool footIsProblem = false;
};

QList<QRect> screenAreas() {
    QList<QRect> out;
    if (const QScreen* primary = QGuiApplication::primaryScreen()) out << primary->availableGeometry();
    for (const QScreen* screen : QGuiApplication::screens())
        if (screen != QGuiApplication::primaryScreen()) out << screen->availableGeometry();
    return out;
}

} // namespace

OverlayWindow::OverlayWindow(GameState* state, SettingsManager* settings, QWidget* parent)
    : QWidget(parent), state_(state), settings_(settings),
      idle_(QStringLiteral("No ring yet. Read the map off your screen, or tap the map in Ring Predictor.")) {
    setAttribute(Qt::WA_ShowWithoutActivating);    // appearing never takes the keyboard from the game
    setAttribute(Qt::WA_TranslucentBackground);    // around the panel the window is clear
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setWindowTitle(QStringLiteral("Ring Predictor Overlay"));
    setAccessibleName(QStringLiteral("Ring Predictor overlay"));
    setMinimumSize(kOverlayMinimum);
    setContextMenuPolicy(Qt::NoContextMenu);
    resize(kOverlaySize);
    applyFlags();

    // the adjust mode's right-click menu
    QAction* done = new QAction(QStringLiteral("Done"), this);
    QAction* reset = new QAction(QStringLiteral("Reset Position and Size"), this);
    addAction(done);
    addAction(reset);
    connect(done, &QAction::triggered, this, [this] { setAdjusting(false); });
    connect(reset, &QAction::triggered, this, &OverlayWindow::resetPlacement);

    messageTimer_.setSingleShot(true);
    connect(&messageTimer_, &QTimer::timeout, this, [this] { message_.clear(); refresh(); });
    connect(state_, &GameState::changed, this, &OverlayWindow::refresh);
    connect(settings_, &SettingsManager::changed, this, [this] {
        if (!settings_->settings().overlayEnabled && isVisible()) setShown(false);
        applyOpacity();
    });
    applyOpacity();
    refresh();
}

QSize OverlayWindow::smallest() { return kOverlayMinimum; }

// ---- The window

// Always: no frame, on top, no taskbar button, never the active window. Outside adjust mode also transparent for
// input, which on Windows makes it a layered window with WS_EX_TRANSPARENT: clicks land on the game underneath.
void OverlayWindow::applyFlags() {
    Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint;
    if (!adjusting_) flags |= Qt::WindowTransparentForInput;
    if (flags == windowFlags()) return;
    const bool shown = isVisible();
    const QRect where = geometry();
    setWindowFlags(flags);                         // takes the window off the screen
    if (shown) {
        setGeometry(where);
        show();
    }
}

// What Qt's flags stand for on Windows, set once more by name, and the window left out of screen captures so
// that the overlay is never in the picture this app reads.
void OverlayWindow::applyNative() {
#ifdef Q_OS_WIN
    // Only Qt's "windows" platform puts a real window behind a widget; the tests run on the "offscreen" one
    if (QGuiApplication::platformName() != QLatin1String("windows")) return;
    const HWND window = reinterpret_cast<HWND>(winId());
    if (!window) return;
    LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    const LONG_PTR before = style;
    style |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    if (adjusting_) style &= ~LONG_PTR(WS_EX_TRANSPARENT);
    else if (style & WS_EX_LAYERED) style |= WS_EX_TRANSPARENT;
    if (style != before) SetWindowLongPtrW(window, GWL_EXSTYLE, style);
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    DWORD affinity = 0;                            // read back: what counts is what the system made of it
    excluded_ = canExcludeFromCapture(QOperatingSystemVersion::current()) && SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE)
             && GetWindowDisplayAffinity(window, &affinity) && affinity == WDA_EXCLUDEFROMCAPTURE;
#endif
}

bool OverlayWindow::canExcludeFromCapture(const QOperatingSystemVersion& system) {
    return system.type() == QOperatingSystemVersion::Windows && system >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 19041);
}

void OverlayWindow::applyOpacity() {
    const double chosen = std::clamp(settings_->settings().overlayOpacity, 0, 100) / 100.0;
    const double level = concealed_ ? 0.0 : adjusting_ ? std::max(kAdjustOpacity, chosen) : chosen;
    setWindowOpacity(std::min(level, kSolid));
    update();                                      // the opacity goes to the screen with the window's picture
}

// Where it was left, as far as that is still on a screen; the first time, the upper middle of the main screen
void OverlayWindow::place() {
    const QRect wanted = placed_ ? geometry() : settings_->settings().overlayGeometry;
    setGeometry(fitToScreens(wanted, screenAreas()));
    placed_ = true;
}

void OverlayWindow::setShown(bool on) {
    if (on == isVisible()) return;
    if (on) {
        place();
        show();
    } else {
        hide();
        if (adjusting_) setAdjusting(false);
    }
    emit shownChanged(on);
}

void OverlayWindow::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    applyNative();
}

void OverlayWindow::toggle() {
    if (!settings_->settings().overlayEnabled) return;
    setShown(!isVisible());
}

void OverlayWindow::reveal() {
    if (settings_->settings().overlayEnabled) setShown(true);
}

void OverlayWindow::setConcealed(bool on) {
    concealed_ = on;
    applyOpacity();
}

// ---- Adjust mode

void OverlayWindow::setAdjusting(bool on) {
    if (on && !settings_->settings().overlayEnabled) return;
    if (on == adjusting_) {
        if (on) setShown(true);
        return;
    }
    adjusting_ = on;
    drag_ = Drag::None;
    pressedOnDone_ = overDone_ = false;
    setContextMenuPolicy(on ? Qt::ActionsContextMenu : Qt::NoContextMenu);
    if (on) setCursor(Qt::SizeAllCursor); else unsetCursor();
    applyFlags();
    if (on) setShown(true);
    applyOpacity();
    refresh();
    emit adjustingChanged(on);
}

void OverlayWindow::resetPlacement() {
    const QList<QRect> screens = screenAreas();
    if (screens.isEmpty()) return;
    setGeometry(defaultOverlayRect(screens.first()));
    placed_ = true;
    settings_->setOverlayGeometry(geometry());
}

QRect OverlayWindow::doneRect() const {
    if (!adjusting_) return {};
    const double s = scale();
    const int w = int(std::lround(62 * s)), h = int(std::lround(22 * s)), pad = int(std::lround(8 * s));
    return QRect(width() - pad - w, pad, w, h);
}

QRect OverlayWindow::cornerRect() const {
    const int side = int(std::lround(22 * scale()));
    return QRect(width() - side, height() - side, side, side);
}

void OverlayWindow::setOverDone(bool on) {
    if (on == overDone_) return;
    overDone_ = on;
    update(doneRect());
}

void OverlayWindow::leaveEvent(QEvent* e) {
    setOverDone(false);
    QWidget::leaveEvent(e);
}

void OverlayWindow::mousePressEvent(QMouseEvent* e) {
    if (!adjusting_ || e->button() != Qt::LeftButton) return;
    if (doneRect().contains(e->pos())) { pressedOnDone_ = true; return; }
    drag_ = cornerRect().contains(e->pos()) ? Drag::Resize : Drag::Move;
    pressedAt_ = e->globalPosition().toPoint();
    pressedGeometry_ = geometry();
}

void OverlayWindow::mouseMoveEvent(QMouseEvent* e) {
    if (!adjusting_) return;
    if (drag_ == Drag::None) {
        setOverDone(doneRect().contains(e->pos()));
        setCursor(overDone_ ? Qt::PointingHandCursor : cornerRect().contains(e->pos()) ? Qt::SizeFDiagCursor : Qt::SizeAllCursor);
        return;
    }
    const QPoint moved = e->globalPosition().toPoint() - pressedAt_;
    if (drag_ == Drag::Move) {
        move(pressedGeometry_.topLeft() + moved);
        return;
    }
    QSize most(4 * kOverlaySize.width(), 4 * kOverlaySize.height());
    if (const QScreen* on = screen()) most = on->availableGeometry().size();
    const int w = std::clamp(pressedGeometry_.width() + moved.x(), kOverlayMinimum.width(), std::max(kOverlayMinimum.width(), most.width()));
    const int h = std::clamp(pressedGeometry_.height() + moved.y(), kOverlayMinimum.height(), std::max(kOverlayMinimum.height(), most.height()));
    resize(w, h);
}

void OverlayWindow::mouseReleaseEvent(QMouseEvent* e) {
    if (!adjusting_ || e->button() != Qt::LeftButton) return;
    if (drag_ != Drag::None) {
        drag_ = Drag::None;
        settings_->setOverlayGeometry(geometry());     // remembered from here on
        return;
    }
    const bool done = pressedOnDone_ && doneRect().contains(e->pos());
    pressedOnDone_ = false;
    if (done) setAdjusting(false);
}

// ---- What it says

void OverlayWindow::say(const QString& text, bool problem, int milliseconds) {
    message_ = text;
    messageIsProblem_ = problem;
    if (text.isEmpty()) messageTimer_.stop(); else messageTimer_.start(std::max(1, milliseconds));
    refresh();
}

void OverlayWindow::setNote(const QString& note) {
    note_ = note;
    refresh();
}

void OverlayWindow::setIdleText(const QString& text) {
    idle_ = text;
    refresh();
}

double OverlayWindow::scale() const {
    return std::clamp(std::min(double(width()) / kOverlaySize.width(), double(height()) / kOverlaySize.height()), 0.5, 4.0);
}

static View viewOf(const GameState& state, bool adjusting, const QString& idle, const QString& message, bool messageIsProblem, const QString& note) {
    View v;
    const Results& r = state.results();
    if (state.isExample() || r.mapName.isEmpty()) v.header = QStringLiteral("Ring Predictor");       // the example ring is nobody's
    else v.header = QStringLiteral("Ring %1 on %2").arg(r.ring).arg(GameState::mapInWords(r.mapName));
    if (state.isExample()) v.body = idle;
    else if (!r.hasPrediction || r.spots.isEmpty()) v.body = r.warning.isEmpty() ? QStringLiteral("No odds for this ring.") : r.warning;
    else {
        v.hasSpot = true;
        v.percent = r.spots[0].percent;
        v.location = r.spots[0].location;
        v.offset = r.spots[0].offset;
        v.share = r.spots[0].p;
        for (int i = 1; i < r.spots.size() && i < 3; i++) {
            v.alternatives << r.spots[i].line;
            v.alternativeOffsets << r.spots[i].offset;
        }
    }
    v.foot = !message.isEmpty() ? message : adjusting ? QStringLiteral("Drag to move. Drag the corner to resize.") : note;
    v.footIsProblem = !message.isEmpty() && messageIsProblem;
    return v;
}

QStringList OverlayWindow::lines() const {
    const View v = viewOf(*state_, adjusting_, idle_, message_, messageIsProblem_, note_);
    QStringList out{v.header};
    if (adjusting_) out << QStringLiteral("DONE");
    if (v.hasSpot) {
        out << v.percent << v.location << v.offset;
        for (int i = 0; i < v.alternatives.size(); i++) out << v.alternatives[i] << v.alternativeOffsets[i];
    } else out << v.body;
    if (!v.foot.isEmpty()) out << v.foot;
    return out;
}

void OverlayWindow::refresh() {
    setAccessibleDescription(lines().join(QStringLiteral(". ")));
    update();
}

namespace {
double lineOf(const QString& text, const QFont& font) { return QFontMetricsF(font).horizontalAdvance(text); }
double heightOf(const QString& text, const QFont& font, double width) {
    return QFontMetricsF(font).boundingRect(QRectF(0, 0, width, 100000), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text).height();
}
}

// All sizes are for the first size of the window and grow with it:
//
//      gauge | Ring 2 on E-District
//      with  | THE LOCATION
//      the   | 130 M NORTH OF CENTER
//      odds  | 25% — THE NEXT ONE
//            | 15% — AND THE ONE AFTER
//      a message, or how sure the last reading is
//
// The panel ends under the last of it, so that a message makes it longer and nothing that is read moves.
OverlayWindow::Scene OverlayWindow::scene() const {
    const View v = viewOf(*state_, adjusting_, idle_, message_, messageIsProblem_, note_);
    const ThemeColors& t = colors();
    const double s = scale(), W = width(), H = height();
    const double side = 16 * s, above = 12 * s, gauge = 100 * s, x = side + gauge + 16 * s, wide = W - x - 14 * s;
    const double small = std::max(11.0, 13 * s);   // small print stops shrinking where it stops being readable
    Scene out;

    // The strip takes what its text needs. Where that is more than the window has left, the block above it gets shorter.
    double block = 118 * s, strip = 0, print = small;
    const double words = W - 2 * side - (v.footIsProblem ? 11 * s : 0);
    if (!v.foot.isEmpty()) {
        const double most = H - 2 * above - 64 * s;
        const auto needs = [&] { return heightOf(v.foot, Theme::font(print), words) + 12 * s; };
        while (needs() > most && print > 9) print -= .5;
        strip = std::min(needs(), most);
    }
    block = std::min(block, H - 2 * above - strip);
    out.panel = QRectF(0, 0, W, block + 2 * above + strip);
    if (!v.foot.isEmpty()) {
        out.strip = QRectF(0, out.panel.bottom() - strip, W, strip);
        out.problem = v.footIsProblem;
    }
    const double round = std::min(gauge, block);
    out.gauge = QRectF(std::round(side + (gauge - round) / 2), std::round(above + (block - round) / 2), std::floor(round), std::floor(round));
    out.share = v.share;
    out.figure = v.percent;

    double y = above;
    const auto line = [&](const QString& text, const QFont& font, const QColor& color, double height, double from = 0, double less = 0) {
        out.texts << Text{text, QRectF(x + from, y, wide - from - less, height), font, color, false};
    };
    const QRect done = doneRect();
    line(v.header, Theme::font(small), t.textSecondary, 18 * s, 0, done.isValid() ? W - 14 * s - done.left() + 8 * s : 0);
    y += 18 * s;

    if (!v.hasSpot) {
        // no ring yet, or why there are no odds: as large as there is room for
        const QRectF room(x, y + 3 * s, wide, above + block - y - 3 * s);
        double size = 16 * s;
        while (size > 9 && heightOf(v.body, Theme::font(size), wide) > room.height()) size -= .5;
        out.texts << Text{v.body, room, Theme::font(size), t.text, true};
    } else {
        // The best spot. A long name is set smaller, and on two lines before it gets too small to be read at a glance.
        const double largest = 22 * s, least = 17 * s;
        double size = largest;
        while (size > least && lineOf(v.location, Theme::display(size)) > wide) size -= .5;
        const bool two = lineOf(v.location, Theme::display(size)) > wide;
        if (two) {
            const double height = 40 * s;
            while (size > 9 && heightOf(v.location, Theme::display(size), wide) > height) size -= .5;
            out.texts << Text{v.location, QRectF(x, y, wide, height), Theme::display(size), t.text, true};
            y += height;
        } else {
            line(v.location, Theme::display(size), t.text, 27 * s);
            y += 27 * s;
        }
        line(v.offset, Theme::font(small), t.text, 18 * s);
        y += 18 * s;

        // The next best, as far as there is room for them
        const double row = 20 * s;
        const int shown = std::min(int(v.alternatives.size()), int((above + block - y + .5) / row));
        y = above + block - shown * row - (block < 118 * s ? 0 : (v.alternatives.size() - shown) * row);
        for (int i = 0; i < shown; i++, y += row) {
            double letters = 14 * s;
            while (letters > 9 && lineOf(v.alternatives[i], Theme::display(letters)) > wide) letters -= .5;
            const QFont font = Theme::display(letters);
            line(v.alternatives[i], font, t.text, row);
            // which way from the ring's middle, when there is room for all of it
            const double used = lineOf(v.alternatives[i], font) + 12 * s;
            if (lineOf(v.alternativeOffsets[i], Theme::font(small)) <= wide - used) line(v.alternativeOffsets[i], Theme::font(small), t.textSecondary, row, used);
        }
    }

    if (!v.foot.isEmpty()) out.texts << Text{v.foot, QRectF(W - side - words, out.strip.top() + 6 * s, words, strip - 12 * s), Theme::font(print), v.footIsProblem ? t.text : t.textSecondary, true};
    return out;
}

void OverlayWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const ThemeColors& t = colors();
    const Scene scene = this->scene();
    const double s = scale(), radius = kCardRadius * s;
    const QRectF window = rect();

    // While it is moved, all the room it may take can be seen, and grabbed: Windows lets a click through where a window is clear
    if (adjusting_) {
        QColor room = t.background;
        room.setAlphaF(.6);
        paintPanel(p, window, radius, room);
    }
    paintPanel(p, scene.panel, radius, t.background);
    QPainterPath panel;
    panel.addRoundedRect(scene.panel, radius, radius);
    if (!scene.strip.isEmpty()) {
        QPainterPath strip;
        strip.addRect(scene.strip);
        p.fillPath(panel.intersected(strip), t.raised);
        if (scene.problem) paintPanel(p, QRectF(16 * s, scene.strip.top() + 8 * s, 3 * s, scene.strip.height() - 16 * s), 1.5 * s, t.accent);
    }
    paintPanel(p, scene.panel, radius, QColor(), t.outline, std::max(1.0, s));

    paintGauge(p, scene.gauge, scene.share, scene.figure);
    for (const Text& text : scene.texts) {
        p.setFont(text.font);
        p.setPen(text.color);
        if (text.wraps) p.drawText(text.box, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text.text);
        else paintLine(p, text.box, text.text, Qt::AlignLeft);
    }
    if (!adjusting_) return;

    const QRectF done = doneRect();
    paintPanel(p, done, kControlRadius * s, overDone_ ? t.accentHover : t.accentFill);
    p.setFont(Theme::font(12 * s, true));
    p.setPen(t.onAccent);
    paintLine(p, done, QStringLiteral("DONE"));

    const double line = std::max(2.0, std::round(2 * s));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(t.text, line, Qt::DashLine));
    p.drawRoundedRect(window.adjusted(line / 2, line / 2, -line / 2, -line / 2), radius, radius);
    p.setPen(QPen(t.text, std::max(1.5, 1.5 * s), Qt::SolidLine, Qt::RoundCap));      // the corner to resize by
    for (int i = 1; i <= 2; i++) p.drawLine(window.bottomRight() - QPointF(7 * s + i * 5 * s, 7 * s), window.bottomRight() - QPointF(7 * s, 7 * s + i * 5 * s));
}

} // namespace rp
