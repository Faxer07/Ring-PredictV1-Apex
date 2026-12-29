#include "OwnWindows.h"

#include <cmath>

#include <QGuiApplication>
#include <QRegion>
#include <QWidget>

#ifdef Q_OS_WIN
#include <qt_windows.h>   // windows.h without its min and max macros
#include <dwmapi.h>
#endif

namespace rp {

QList<QRect> uncovered(const QRect& own, const QList<QRect>& above) {
    QRegion left(own);
    for (const QRect& other : above) left -= other;
    QList<QRect> out;
    for (const QRect& part : left) out << part;
    return out;
}

QList<QRect> toDesktopUnits(const QList<QRect>& parts, const QRect& pixels, const QRect& units) {
    QList<QRect> out;
    if (pixels.width() <= 0 || pixels.height() <= 0) return out;
    const double kx = double(units.width()) / pixels.width(), ky = double(units.height()) / pixels.height();
    for (const QRect& part : parts) {
        // outwards to whole units, so that no edge of the window is left showing
        const int left = int(std::floor(units.x() + (part.x() - pixels.x()) * kx));
        const int top = int(std::floor(units.y() + (part.y() - pixels.y()) * ky));
        const int right = int(std::ceil(units.x() + (part.x() + part.width() - pixels.x()) * kx));
        const int bottom = int(std::ceil(units.y() + (part.y() + part.height() - pixels.y()) * ky));
        if (right > left && bottom > top) out << QRect(left, top, right - left, bottom - top);
    }
    return out;
}

#ifdef Q_OS_WIN
namespace {

QRect toQRect(const RECT& r) { return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top); }

struct Above {
    HWND own = nullptr;
    DWORD process = 0;
    bool reached = false;
    QList<QRect> windows;
};

// Called for the top-level windows from the front one backwards
BOOL CALLBACK collect(HWND other, LPARAM parameter) {
    Above* above = reinterpret_cast<Above*>(parameter);
    if (other == above->own) {
        above->reached = true;
        return FALSE;                              // everything from here on is behind it
    }
    if (!IsWindowVisible(other) || IsIconic(other)) return TRUE;
    DWORD owner = 0;
    GetWindowThreadProcessId(other, &owner);
    if (owner == above->process) return TRUE;      // this app's windows are cut out in their own right
    const LONG_PTR style = GetWindowLongPtrW(other, GWL_EXSTYLE);
    if ((style & WS_EX_LAYERED) && (style & WS_EX_TRANSPARENT)) return TRUE;   // a click-through overlay: what is under it shows
    BOOL cloaked = FALSE;                          // on another virtual desktop, or an app that is put to sleep
    if (SUCCEEDED(DwmGetWindowAttribute(other, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return TRUE;
    RECT outline;                                  // as it is drawn: without the unseen border kept for resizing
    if (SUCCEEDED(DwmGetWindowAttribute(other, DWMWA_EXTENDED_FRAME_BOUNDS, &outline, sizeof(outline))) || GetWindowRect(other, &outline))
        above->windows << toQRect(outline);
    return TRUE;
}

} // namespace
#endif

QList<QRect> visibleParts(const QWidget* window) {
    if (!window || !window->isVisible() || window->isMinimized()) return {};
    const QRect frame = window->frameGeometry();
#ifdef Q_OS_WIN
    // Only Qt's "windows" platform puts a real window behind a widget; the tests run on the "offscreen" one
    if (QGuiApplication::platformName() != QLatin1String("windows")) return {frame};
    Above above;
    above.own = reinterpret_cast<HWND>(window->internalWinId());
    above.process = GetCurrentProcessId();
    RECT mine;
    if (!above.own || !GetWindowRect(above.own, &mine)) return {frame};
    EnumWindows(collect, reinterpret_cast<LPARAM>(&above));
    if (!above.reached) return {frame};            // not among the windows asked about: take all of it
    return toDesktopUnits(uncovered(toQRect(mine), above.windows), toQRect(mine), frame);
#else
    return {frame};
#endif
}

bool canBeSeenIn(const QRect& place, const QWidget* window) {
    if (!window || !window->isVisible() || window->isMinimized() || !window->frameGeometry().intersects(place)) return false;
    if (window->isActiveWindow()) return true;
    if (QGuiApplication::platformName() != QLatin1String("windows")) return QGuiApplication::applicationState() == Qt::ApplicationActive;
    for (const QRect& part : visibleParts(window)) if (part.intersects(place)) return true;
    return false;
}

} // namespace rp
