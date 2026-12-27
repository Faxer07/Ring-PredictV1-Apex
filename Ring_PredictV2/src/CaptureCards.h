// The two cards a reading can put on the Home page: one asks whether a picture was read correctly, the other shows
// what the app saw when there was no map in it.
#pragma once

#include <QImage>
#include <QList>
#include <QRect>
#include <QStringList>
#include <QWidget>

class QLabel;

namespace rp {

class Button;
class ComboBox;
class Notice;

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

// After a capture without a map: what the screens showed, so that the user can tell a map that was not up yet from
// a screen that could not be captured. The pictures live in the card and go with it.
class MissCard : public QWidget {
    Q_OBJECT
public:
    explicit MissCard(QWidget* parent = nullptr);

    void setPictures(const QList<QImage>& pictures, bool blank);     // blank: they came out in one single color
    void clear();
    void say(const QString& text, bool problem = false);             // what became of SAVE PICTURE

    QList<QImage> pictures() const { return pictures_; }
    QList<QRect> pictureRects() const;
    QString title() const;
    QString advice() const;
    QString notice() const;
    Button* saveButton() const { return save_; }
    Button* closeButton() const { return close_; }

signals:
    void saveRequested();
    void closed();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QLabel *title_, *advice_;
    QWidget* shots_;                   // the pictures, small, side by side
    Notice* notice_;
    Button *save_, *close_;
    QList<QImage> pictures_;
    QList<QLabel*> thumbs_;
};

} // namespace rp
