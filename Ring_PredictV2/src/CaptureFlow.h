// From "read the map" to rings on the page: the capture hotkey, an uploaded file or a pasted picture goes to the
// screenshot manager; what comes back is filled in (map, ring, how sure the reading is) and waits on a card for the
// user to confirm, correct or discard. The odds show at once, on the page and on the overlay, so the answer can
// be read in the game; DISCARD puts everything back the way it was.
#pragma once

#include <functional>

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>

#include "GameState.h"
#include "ScreenshotManager.h"

namespace rp {

class ConfirmCard;
class HomePage;
class MissCard;
class OverlayWindow;

// "Match 86% (high)": how well the picture agrees with the map, and what to make of that
QString matchText(double strength);
QString confidenceWord(Confidence confidence);                 // high, medium, low

class CaptureFlow : public QObject {
    Q_OBJECT
public:
    // `overlay` may be null
    CaptureFlow(GameState* state, ScreenshotManager* shots, HomePage* home, OverlayWindow* overlay, QObject* parent = nullptr);
    ~CaptureFlow() override;

    void captureScreen();                                        // the capture hotkey. Ignored while one is running.
    void readFile(const QString& path);                          // UPLOAD, or a file dropped on the window
    void readImage(const QImage& image, const QString& name);    // a picture pasted or dropped

    bool isPending() const { return pending_; }                  // a reading waits for CONFIRM or DISCARD
    bool isWaiting() const { return waiting_; }                  // the overlay is stepping out of the picture
    bool isBusy() const;                                         // from the request until the answer is in
    ConfirmCard* card() const;
    MissCard* missCard() const;                                  // what the app saw, after a capture without a map
    // Lets go of a reading that waits, keeping what it filled in. For when the data files change under it.
    void dismiss();

    // How long the overlay is given to leave the screen before the first look
    int settleMilliseconds = 80;
    // SAVE PICTURE: where to. Opens a file dialog unless replaced; an empty answer means nowhere.
    std::function<QString(const QString& suggested)> chooseSaveFile;

signals:
    void busyChanged(bool busy);
    void answered(bool found);                                   // a picture was read: with a map in it, or without

private:
    void grab();
    void bringOverlayBack();
    void refreshBusy();
    void followTheMap();
    void finished(const ScreenRead& read);
    void apply();
    void showCard();
    void drop();
    void closeMiss();
    void saveMiss();
    void chooseMap(int mapIndex);
    void chooseRing(int ring);
    int newestRing() const;
    QString mapName(int index) const;
    QList<QRect> ownWindows() const;

    GameState* state_;
    ScreenshotManager* shots_;
    HomePage* home_;
    OverlayWindow* overlay_;
    QPointer<ConfirmCard> card_;
    QPointer<MissCard> miss_;
    bool pending_ = false, waiting_ = false, busy_ = false;
    bool aside_ = false;               // the overlay has stepped out of the picture and is not back yet
    bool applying_ = false;            // the flow itself is changing the session
    int wanted_ = -1;                  // the map the user named last, while the picture is read again
    GameState::Snapshot before_;       // the session before the reading, for DISCARD
    ScreenRead read_;
    int shift_ = 0;                    // added to every ring number, after the user corrected the ring
};

} // namespace rp
