// Keeps the overlay off the app's own window. The overlay is made for the game: where it would lie on a part of the main
// window that can be seen, it makes way, and it is back as soon as something else, such as the game, is in front there.
//
// It stays all the same for a moment at launch and after a change to its settings, and when a hotkey asks for it.
#pragma once

#include <functional>

#include <QObject>
#include <QRect>
#include <QTimer>

class QWidget;

namespace rp {

class OverlayWindow;

class MakeWay : public QObject {
    Q_OBJECT
public:
    static constexpr int kAtLaunch = 6000, kAfterAChange = 4000;     // how long it stays then, in milliseconds

    MakeWay(QWidget* window, OverlayWindow* overlay, QObject* parent = nullptr);

    // Whether some of the window can be seen in this place on the desktop. The tests put an answer of their own here.
    std::function<bool(const QRect& place)> windowShowsIn;

    // The overlay hotkey asked for it. It stays until the window there is covered, or until the user comes back to the app.
    void askedFor();
    // The capture hotkey did, for the answer. The same, unless the user is in the app: there the answer is on the page.
    void askedForAnAnswer();
    // It stays for this long, whatever it covers. 0 ends such a stay.
    void stayFor(int milliseconds);
    // Looks now. By itself it looks when the app becomes the active program or stops being it, and four times a second
    // while it is or while the overlay makes way. During a match nothing is looked at.
    void look();
    // For good: the program is closing
    void stop();

private:
    OverlayWindow* overlay_;
    QTimer looking_, staying_;
    bool active_, asked_ = false, stopped_ = false;                  // active_: the app is the active program
};

} // namespace rp
