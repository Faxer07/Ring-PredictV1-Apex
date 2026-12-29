// Which parts of this app's windows are on the screen right now. A screen capture cuts them out, so that the
// map in the app's own window is never read as the game's. What another program's window covers is left alone:
// there the capture shows that program, which is the game whenever the game is in front.
#pragma once

#include <QList>
#include <QRect>

class QWidget;

namespace rp {

// `own` without everything in `above`
QList<QRect> uncovered(const QRect& own, const QList<QRect>& above);

// Rectangles measured in screen pixels, as the system reports them, turned into the units this app's windows are
// placed in. `pixels` and `units` are one and the same window measured both ways.
QList<QRect> toDesktopUnits(const QList<QRect>& parts, const QRect& pixels, const QRect& units);

// The parts of a top-level window that no other program's window is in front of, in the units of
// QWidget::frameGeometry(). Nothing for a window that is hidden or minimized. On Windows the order of the windows
// is asked from the system; elsewhere it cannot be, and the whole window is given.
QList<QRect> visibleParts(const QWidget* window);

// Whether some of a top-level window can be seen in this place on the desktop. The active window is in front; for any
// other the order of the windows decides. Where that cannot be asked, this app's windows count as seen while it is the
// active program.
bool canBeSeenIn(const QRect& place, const QWidget* window);

} // namespace rp
