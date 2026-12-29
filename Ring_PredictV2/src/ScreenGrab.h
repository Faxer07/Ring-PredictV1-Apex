// Takes a picture of every screen as it looks at this moment. The picture on the screen is all that is ever looked
// at: nothing is read from another program, and nothing is sent to one.
//
// On Windows there are two ways to do that, and each covers for the other:
//   - Desktop Duplication hands over the frame the graphics card has just shown. That holds for a game that fills the
//     screen as well, whose frames can go to the monitor without passing the desktop.
//   - Qt's grabWindow() copies the desktop. It works on every PC, but behind such a game the copy can be old, and then
//     it shows the match from before the map was opened.
// On other systems only the copy is there.
#pragma once

#include <memory>

#include <QImage>
#include <QList>
#include <QRect>
#include <QSize>
#include <qfloat16.h>

namespace rp {

class DesktopDuplication;

struct ScreenGrab {
    QList<QImage> pictures;            // one for each screen; a null picture for a screen that could not be captured
    QList<QImage> others;              // the same screens the other way, null where that shows nothing new. May be empty.

    ScreenGrab() = default;
    ScreenGrab(QList<QImage> best, QList<QImage> rest = {}) : pictures(std::move(best)), others(std::move(rest)) {}
};

// Keeps the way to the graphics card open between two pictures. That costs the game a little, so it is let go of once
// no more pictures are wanted.
class ScreenGrabber {
public:
    ScreenGrabber();
    ~ScreenGrabber();
    // `covered`: this app's own windows, as rectangles on the desktop. They are cut out of the pictures.
    ScreenGrab grab(const QList<QRect>& covered);

private:
    std::unique_ptr<DesktopDuplication> duplication_;
};

// One screen, pictured both ways. Either picture may be missing.
struct ScreenShots {
    QRect place;                       // where the screen lies on the desktop, in the units windows are placed in
    QImage shown;                      // the frame the graphics card has just shown
    QImage copied;                     // the desktop, copied
};
// The frame from the graphics card where it is one, with the copy as the other picture if that shows something else
ScreenGrab chooseFrom(const QList<ScreenShots>& screens, const QList<QRect>& covered);

// A screen's picture with rectangles of the desktop cut out: they are transparent, and the reader takes them for
// places nothing is known of. `screen` is where the screen lies on the desktop and `ratio` how many pixels of the
// picture make one unit of it.
QImage blankOut(const QImage& picture, const QRect& screen, double ratio, const QList<QRect>& covered);

// Whether a picture shows one single color, as a capture that did not work does: black, as a rule. What was cut out
// does not count.
bool isOneColor(const QImage& picture);
// Whether two pictures of a screen show the same thing
bool looksTheSame(const QImage& a, const QImage& b);

// The picture of a monitor that stands on its side, turned the way it is looked at. `quarters`: turns to the right.
QImage turned(const QImage& picture, int quarters);
// A frame of an HDR screen as an ordinary picture. A pixel is four numbers for red, green, blue and alpha, each an
// amount of light. `white`: how much light the white of ordinary programs is on that screen; 0 when that is not known,
// and then it is taken from the picture.
QImage fromLight(const qfloat16* pixels, QSize size, qsizetype bytesPerLine, double white = 0);

} // namespace rp
