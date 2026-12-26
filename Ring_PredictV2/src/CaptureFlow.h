// From "read the map" to rings on the page: the capture hotkey, an uploaded file or a pasted picture goes to the
// screenshot manager; what comes back is filled in (map, ring, how sure the reading is) and waits on a card for the
// user to confirm, correct or discard. The odds show at once, on the page and on the overlay, so the answer can
// be read in the game; DISCARD puts everything back the way it was.
#pragma once

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include "GameState.h"
#include "ScreenshotManager.h"

class QLabel;

namespace rp {

class Button;
class ComboBox;
class HomePage;
class OverlayWindow;

// "MATCH 86% (HIGH)": how well the picture agrees with the map, and what to make of that
QString matchText(double strength);
QString confidenceWord(Confidence confidence);                 // HIGH, MEDIUM, LOW

// The card that asks whether a picture was read correctly
class ConfirmCard : public QWidget {
    Q_OBJECT
public:
    struct Reading {
        QString title;                 // "READ OFF YOUR SCREEN"
        QImage picture;                // the map cut out of the picture, with the circles that were found
        QStringList maps;
        int map = -1;
        int ring = 0;                  // the newest ring, 2 to 4; 0 when there is none to use
        QString mapNote, ringNote;     // how sure the reading is
    };
    explicit ConfirmCard(QWidget* parent = nullptr);

    void setReading(const Reading& reading);
    void setBusy(bool busy);           // while the picture is read again nothing can be chosen

    QString title() const;
    QString mapNote() const;
    QString ringNote() const;
    QImage picture() const { return picture_; }
    QRect pictureRect() const;
    ComboBox* mapChoice() const { return map_; }
    ComboBox* ringChoice() const { return ring_; }
    Button* confirmButton() const { return confirm_; }
    Button* discardButton() const { return discard_; }

signals:
    void mapChosen(int mapIndex);
    void ringChosen(int ring);
    void confirmed();
    void discarded();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QLabel *title_, *shot_, *mapNote_, *ringNote_;
    ComboBox *map_, *ring_;
    Button *confirm_, *discard_;
    QImage picture_;
    bool busy_ = false, hasRing_ = false;
};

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
    ConfirmCard* card() const { return card_; }
    // Lets go of a reading that waits, keeping what it filled in. For when the data files change under it.
    void dismiss();

    // How long an overlay that would be in the picture is given to leave the screen
    int settleMilliseconds = 80;

signals:
    void busyChanged(bool busy);
    void answered(bool found);                                   // a picture was read: with a map in it, or without

private:
    void grab();
    void refreshBusy();
    void followTheMap();
    void finished(const ScreenRead& read);
    void apply();
    void showCard();
    void drop();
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
    bool pending_ = false, waiting_ = false, busy_ = false;
    bool applying_ = false;            // the flow itself is changing the session
    int wanted_ = -1;                  // the map the user named last, while the picture is read again
    GameState::Snapshot before_;       // the session before the reading, for DISCARD
    ScreenRead read_;
    int shift_ = 0;                    // added to every ring number, after the user corrected the ring
};

} // namespace rp
