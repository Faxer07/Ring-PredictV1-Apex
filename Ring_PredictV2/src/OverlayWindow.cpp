#include "OverlayWindow.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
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
    QString foot;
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
      idle_(QStringLiteral("NO RING YET. READ THE MAP OFF YOUR SCREEN, OR TAP THE MAP IN RING PREDICTOR.")) {
    setAttribute(Qt::WA_ShowWithoutActivating);    // appearing never takes the keyboard from the game
    setAttribute(Qt::WA_OpaquePaintEvent);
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
    pressedOnDone_ = false;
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
    const int w = int(std::lround(64 * s)), h = int(std::lround(24 * s)), pad = int(std::lround(10 * s));
    return QRect(width() - pad - w, pad, w, h);
}

QRect OverlayWindow::cornerRect() const {
    const int side = int(std::lround(22 * scale()));
    return QRect(width() - side, height() - side, side, side);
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
        setCursor(doneRect().contains(e->pos()) ? Qt::PointingHandCursor : cornerRect().contains(e->pos()) ? Qt::SizeFDiagCursor : Qt::SizeAllCursor);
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
    v.header = adjusting ? QStringLiteral("DRAG TO MOVE. DRAG THE CORNER TO RESIZE.")
             : r.mapName.isEmpty() ? QStringLiteral("RING PREDICTOR")
             : QStringLiteral("RING %1 ON %2").arg(r.ring).arg(r.mapName);
    if (state.isExample()) v.body = idle;                          // the example ring's odds are nobody's
    else if (!r.hasPrediction || r.spots.isEmpty()) v.body = r.warning.isEmpty() ? QStringLiteral("NO ODDS FOR THIS RING.") : r.warning;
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
    v.foot = message.isEmpty() ? note : message;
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

void OverlayWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const View v = viewOf(*state_, adjusting_, idle_, message_, messageIsProblem_, note_);
    const double s = scale(), W = width(), H = height();
    p.fillRect(rect(), t.background);

    // The frame: red; dashed white while it can be dragged
    const int line = std::max(2, int(std::lround(2 * s)));
    if (adjusting_) {
        p.setPen(QPen(t.text, line, Qt::DashLine));
        p.drawRect(QRectF(line / 2.0, line / 2.0, W - line, H - line));
    } else {
        p.fillRect(QRectF(0, 0, W, line), t.accent);
        p.fillRect(QRectF(0, H - line, W, line), t.accent);
        p.fillRect(QRectF(0, 0, line, H), t.accent);
        p.fillRect(QRectF(W - line, 0, line, H), t.accent);
    }

    const double pad = 14 * s, inner = W - 2 * pad;
    const double small = std::max(10.0, 12 * s);   // small print stops shrinking where it stops being readable
    double y = 10 * s;
    const auto words = [&](const QRectF& box, const QString& text, double pixels, bool bold, const QColor& color, int flags = Qt::AlignLeft | Qt::AlignVCenter) {
        p.setFont(Theme::font(pixels, bold));
        p.setPen(color);
        const bool wraps = flags & Qt::TextWordWrap;
        p.drawText(box, flags, wraps ? text : QFontMetricsF(p.font()).elidedText(text, Qt::ElideRight, box.width()));
    };
    // A rank: a red square outline around a white number, which stays readable at any opacity
    const auto rank = [&](const QRectF& box, int number) {
        const double edge = std::max(1.5, 2 * s);
        p.setPen(QPen(t.accent, edge));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box.adjusted(edge / 2, edge / 2, -edge / 2, -edge / 2));
        words(box, QString::number(number), box.height() * .6, true, t.text, Qt::AlignCenter);
    };

    // Which ring, on which map
    const QRect done = doneRect();
    words(QRectF(pad, y, inner - (done.isValid() ? done.width() + 8 * s : 0), 20 * s), v.header, 13 * s, true, t.text);
    if (done.isValid()) {
        p.fillRect(done, t.accent);
        words(QRectF(done), QStringLiteral("DONE"), 12 * s, true, t.onAccent, Qt::AlignCenter);
    }
    y += 26 * s;

    // Two lines are kept for a message; a longer one takes the room it needs, and the lower spots make way
    const double bottom = H - 8 * s, footIndent = v.footIsProblem ? 9 * s : 0;
    double footHeight = 0;
    if (!v.foot.isEmpty()) {
        const QRectF room(0, 0, inner - footIndent, bottom - y);
        const double needs = QFontMetricsF(Theme::font(small)).boundingRect(room, Qt::AlignLeft | Qt::TextWordWrap, v.foot).height();
        footHeight = std::min(std::max(30 * s, needs), room.height());
    }
    if (v.hasSpot) {
        // The best spot: how likely, and where
        rank(QRectF(pad, y + 11 * s, 22 * s, 22 * s), 1);
        p.setFont(Theme::font(38 * s, true));
        const double figure = QFontMetricsF(p.font()).horizontalAdvance(v.percent);
        const double x = pad + 30 * s;
        words(QRectF(x, y, figure + 2, 44 * s), v.percent, 38 * s, true, t.text);
        const double beside = x + figure + 12 * s, room = W - pad - beside;
        // a long name is set smaller before it is cut short
        double name = 18 * s;
        while (name > 13 * s && QFontMetricsF(Theme::font(name, true)).horizontalAdvance(v.location) > room) name -= s;
        words(QRectF(beside, y + 3 * s, room, 22 * s), v.location, name, true, t.text);
        words(QRectF(beside, y + 25 * s, room, 16 * s), v.offset, small, false, t.textSecondary);
        y += 48 * s;
        // the same figure as a bar
        const double track = std::max(3.0, 4 * s);
        p.fillRect(QRectF(pad, y, inner, track), blend(t.textSecondary, .3, t.background));
        p.fillRect(QRectF(pad, y, inner * std::clamp(v.share, 0.0, 1.0), track), t.accent);
        y += track + 9 * s;
        // The next best
        for (int i = 0; i < v.alternatives.size(); i++) {
            if (y + 20 * s > bottom - footHeight + 1) break;
            rank(QRectF(pad, y + 1 * s, 18 * s, 18 * s), i + 2);
            const double from = pad + 26 * s, most = inner - 26 * s;
            words(QRectF(from, y, most, 20 * s), v.alternatives[i], 14 * s, false, t.text);
            // which way from the ring's middle, when there is room for all of it
            const double used = QFontMetricsF(Theme::font(14 * s)).horizontalAdvance(v.alternatives[i]) + 12 * s;
            if (QFontMetricsF(Theme::font(small)).horizontalAdvance(v.alternativeOffsets[i]) <= most - used)
                words(QRectF(from + used, y + 1 * s, most - used, 20 * s), v.alternativeOffsets[i], small, false, t.textSecondary);
            y += 22 * s;
        }
    } else {
        words(QRectF(pad, y + 2 * s, inner, std::max(0.0, bottom - footHeight - y - 2 * s)), v.body, 14 * s, false, t.text, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap);
    }

    // A message about a capture, or how sure the last reading is
    if (!v.foot.isEmpty()) {
        const QRectF box(pad, bottom - footHeight, inner, footHeight);
        if (v.footIsProblem) p.fillRect(QRectF(box.left(), box.top() + 2 * s, 3 * s, box.height() - 2 * s), t.accent);
        words(box.adjusted(footIndent, 0, 0, 0), v.foot, small, false, v.footIsProblem ? t.text : t.textSecondary, Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap);
    }

    // The corner to resize by
    if (adjusting_) {
        p.setPen(QPen(t.text, std::max(1.5, 1.5 * s)));
        for (int i = 1; i <= 3; i++) p.drawLine(QPointF(W - 4 * s - i * 5 * s, H - 5 * s), QPointF(W - 5 * s, H - 4 * s - i * 5 * s));
    }
}

} // namespace rp
