// The overlay: a small window that stays on top of the game and says where the ring is likely to close.
//
// It is a layered, click-through window: every click and key goes through it to the game, it is never the active
// window, and it has no button on the taskbar. Only in its adjust mode does it take the mouse, so that it can be
// dragged and resized; it still never takes the keyboard. It draws on top of the screen and nothing more: the game
// is not read, hooked or written to.
#pragma once

#include <QColor>
#include <QFont>
#include <QList>
#include <QRectF>
#include <QStringList>
#include <QTimer>
#include <QWidget>

namespace rp {

class GameState;
class SettingsManager;

class OverlayWindow : public QWidget {
    Q_OBJECT
public:
    OverlayWindow(GameState* state, SettingsManager* settings, QWidget* parent = nullptr);

    // The overlay hotkey: shows it, or hides it. Does nothing while the overlay is switched off in Settings.
    void toggle();
    // Shows it if it is hidden, so the answer to a capture can be read. Not while it is switched off.
    void reveal();
    // Off the screen while it would be in the way of the app's own window, and back afterwards unless it was hidden
    // meanwhile. While it is being moved it stays. When to make way is up to MakeWay.
    void setMakingWay(bool on);

    // Adjust mode: the overlay takes the mouse, shows a dashed frame and a DONE button, and can be dragged
    // by its body and resized by its bottom-right corner. Where it ends up is remembered.
    bool isAdjusting() const { return adjusting_; }
    void setAdjusting(bool on);
    void resetPlacement();             // back to where it first appeared, at its first size

    // A line that shows for a while (a capture's progress or its failure), in front of the note
    void say(const QString& text, bool problem = false, int milliseconds = 6000);
    // The same for what it says about itself at launch, on top of the app's own page: solid as long as that is there,
    // or until another opacity is chosen, which is then the one to be seen
    void introduce(const QString& text, int milliseconds);
    // A line that stays until it is replaced or cleared, such as how sure the last reading is
    void setNote(const QString& note);
    QString note() const { return note_; }
    // What to say while no ring has been placed
    void setIdleText(const QString& text);

    // For the moment the screen is looked at: fully transparent, so that it is not in the picture. Nothing else keeps
    // it out of one: like any window it is in screenshots, recordings and streams of the whole screen.
    void setConcealed(bool on);

    QStringList lines() const;         // everything it says, top to bottom

    // What it shows at its present size, laid out
    struct Text {
        QString text;
        QRectF box;                    // too narrow for the text: the end is cut and marked "..."
        QFont font;
        QColor color;
        bool wraps = false;            // into as many lines as it needs, from the top of the box; else one line, in the middle of its height
    };
    struct Scene {
        QRectF panel;                  // as tall as what it says; the rest of the window is clear
        QRectF gauge;
        double share = 0;              // how much of the gauge is filled
        QString figure;                // the number in it
        QRectF strip;                  // the panel's lower end, when there is a message or a note
        bool problem = false;          // the strip says that something went wrong
        QList<Text> texts;
    };
    Scene scene() const;
    double scale() const;              // 1 at the first size; the text grows and shrinks with the window
    QRect doneRect() const;            // the DONE button; not valid outside adjust mode
    static QSize smallest();

signals:
    void shownChanged(bool shown);
    void adjustingChanged(bool on);

protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    void applyFlags();
    void applyNative();
    void applyOpacity();
    void place();
    void refresh();
    void setShown(bool on);
    void follow();
    void setOverDone(bool on);
    QRect cornerRect() const;

    GameState* state_;
    SettingsManager* settings_;
    bool wanted_ = false;              // it was shown and not hidden since; it may be off the screen to make way
    bool makingWay_ = false, adjusting_ = false, concealed_ = false, placed_ = false;
    QString note_, message_, idle_;
    bool messageIsProblem_ = false, introducing_ = false;
    QTimer messageTimer_;

    enum class Drag { None, Move, Resize } drag_ = Drag::None;
    bool pressedOnDone_ = false, overDone_ = false;        // the DONE button: pressed, and under the mouse
    QPoint pressedAt_;                 // on the screen
    QRect pressedGeometry_;
};

} // namespace rp
