#include "CaptureCards.h"

#include <algorithm>

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include "Theme.h"

namespace rp {

namespace {

const int kPictureSide = 168;
const int kFieldLeast = 150, kFieldsMost = 460;
const QSize kOneShot(360, 203), kEachShot(240, 135);      // at most, for the only screen, and for each of several
const double kMayHideTheMap = 0.1;                         // so much of a screen behind the app's own windows

// A field with its name over it and what is known about it underneath
QWidget* field(const QString& name, ComboBox* choice, QLabel* note) {
    QWidget* out = new QWidget;
    QVBoxLayout* down = new QVBoxLayout(out);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(4);
    QLabel* label = makeLabel(name, 13, false, Tone::Secondary);
    label->setBuddy(choice);
    down->addWidget(label);
    down->addWidget(choice);
    down->addWidget(note);
    down->addStretch(1);
    return out;
}

// How much of a screen the app's own windows hid: they are cut out of its picture
double hiddenShare(const QImage& picture) {
    if (!picture.hasAlphaChannel()) return 0;
    int hidden = 0, all = 0;
    for (int y = 4; y < picture.height(); y += 8) for (int x = 4; x < picture.width(); x += 8) { all++; hidden += qAlpha(picture.pixel(x, y)) == 0; }
    return all ? double(hidden) / all : 0;
}

QHBoxLayout* sideBySide(QWidget* left, QWidget* right) {
    QHBoxLayout* across = new QHBoxLayout;
    across->setSpacing(8);
    across->addWidget(left);
    across->addWidget(right);
    across->addStretch(1);
    return across;
}

} // namespace

// ---- ConfirmCard

ConfirmCard::ConfirmCard(QWidget* parent) : Card(QString(), parent) {
    setAsking(true);
    setAccessibleName(QStringLiteral("Check what was read"));
    shot_ = new QLabel;
    shot_->setFixedSize(kPictureSide, kPictureSide);
    shot_->setAlignment(Qt::AlignCenter);
    shot_->setAccessibleName(QStringLiteral("The map as it was read, with the circles that were found"));
    map_ = new ComboBox;
    ring_ = new ComboBox;
    map_->setAccessibleName(QStringLiteral("Map"));
    ring_->setAccessibleName(QStringLiteral("Ring"));
    for (ComboBox* choice : {map_, ring_}) choice->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    mapNote_ = makeLabel(QString(), 13, false, Tone::Primary, true);
    ringNote_ = makeLabel(QString(), 13, false, Tone::Primary, true);
    confirm_ = new Button(QStringLiteral("CONFIRM"), Button::Filled);
    discard_ = new Button(QStringLiteral("DISCARD"), Button::Outlined);
    confirm_->setCompact(true);
    discard_->setCompact(true);

    QWidget* fields = new QWidget;
    fields->setMaximumWidth(kFieldsMost);
    ColumnsLayout* columns = new ColumnsLayout(fields, kFieldLeast, 16, 10);
    columns->addWidget(field(QStringLiteral("Map"), map_, mapNote_));
    columns->addWidget(field(QStringLiteral("Ring"), ring_, ringNote_));

    QVBoxLayout* right = new QVBoxLayout;
    right->setSpacing(12);
    right->addWidget(fields);
    right->addLayout(sideBySide(confirm_, discard_));
    right->addWidget(makeLabel(QStringLiteral("If the map or the ring is wrong, change it here. If the circle is off, drag it on the map."), 13, false, Tone::Secondary, true));
    right->addStretch(1);

    QHBoxLayout* across = new QHBoxLayout;
    across->setSpacing(18);
    across->addWidget(shot_, 0, Qt::AlignTop);
    across->addLayout(right, 1);
    inside()->addLayout(across);

    connect(map_, &QComboBox::activated, this, [this](int index) { emit mapChosen(index); });
    connect(ring_, &QComboBox::activated, this, [this](int index) {
        const int n = ring_->itemData(index).toInt();
        if (n) emit ringChosen(n);
    });
    connect(confirm_, &Button::clicked, this, &ConfirmCard::confirmed);
    connect(discard_, &Button::clicked, this, &ConfirmCard::discarded);
}

QString ConfirmCard::mapNote() const { return mapNote_->text(); }
QString ConfirmCard::ringNote() const { return ringNote_->text(); }
QRect ConfirmCard::pictureRect() const { return QRect(shot_->mapTo(this, QPoint()), shot_->size()); }

void ConfirmCard::setReading(const Reading& reading) {
    setHeading(reading.title);
    picture_ = reading.picture;
    if (picture_.isNull()) {
        shot_->setPixmap(QPixmap());
        shot_->setText(QStringLiteral("No picture"));
        shot_->setFont(Theme::font(13));
    } else {
        // the whole map, in the middle of its square
        const QSize size = picture_.size().scaled(shot_->size(), Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
        shot_->setPixmap(roundedPicture(picture_, size, devicePixelRatioF()));
    }
    map_->clear();
    map_->addItems(reading.maps);
    map_->setCurrentIndex(reading.map);
    ring_->clear();
    hasRing_ = reading.ring >= 2;
    if (hasRing_) {
        for (int n = 2; n <= 4; n++) ring_->addItem(QStringLiteral("RING %1").arg(n), n);
        ring_->setCurrentIndex(reading.ring - 2);
    } else {
        ring_->addItem(QStringLiteral("None"), 0);
    }
    mapNote_->setText(reading.mapNote);
    ringNote_->setText(reading.ringNote);
    setBusy(busy_);
}

void ConfirmCard::setBusy(bool busy) {
    busy_ = busy;
    map_->setEnabled(!busy);
    ring_->setEnabled(!busy && hasRing_);
    confirm_->setEnabled(!busy);
    discard_->setEnabled(!busy);
}

// ---- MissCard

MissCard::MissCard(QWidget* parent) : Card(QString(), parent) {
    setAccessibleName(QStringLiteral("What the app saw"));
    advice_ = makeLabel(QString(), 14, false, Tone::Primary, true);
    notice_ = new Notice(13);
    save_ = new Button(QStringLiteral("SAVE PICTURE"), Button::Quiet);
    close_ = new Button(QStringLiteral("CLOSE"), Button::Quiet);
    save_->setCompact(true);
    close_->setCompact(true);
    shots_ = new QWidget;
    new FlowLayout(shots_, 12, 12);

    QWidget* words = new QWidget;
    QVBoxLayout* down = new QVBoxLayout(words);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(12);
    down->addWidget(advice_);
    down->addLayout(sideBySide(save_, close_));
    down->addWidget(notice_);
    down->addStretch(1);

    QWidget* both = new QWidget;
    parts_ = new ColumnsLayout(both, kOneShot.width(), 18, 12);
    parts_->addWidget(shots_);
    parts_->addWidget(words);
    inside()->addWidget(both);

    connect(save_, &Button::clicked, this, &MissCard::saveRequested);
    connect(close_, &Button::clicked, this, &MissCard::closed);
}

QString MissCard::advice() const { return advice_->text(); }
QString MissCard::notice() const { return notice_->text(); }
void MissCard::say(const QString& text, bool problem) { notice_->say(text, problem); }

QList<QRect> MissCard::pictureRects() const {
    QList<QRect> out;
    for (const QLabel* thumb : thumbs_) out << QRect(thumb->mapTo(this, QPoint()), thumb->size());
    return out;
}

void MissCard::setPictures(const QList<QImage>& pictures, bool blank) {
    clear();
    pictures_ = pictures;
    const bool one = pictures_.size() == 1;
    parts_->setMostColumns(one ? 2 : 1);                             // one picture has the words beside it, several have them below
    for (const QImage& picture : pictures_) {
        const QSize size = picture.size().scaled(one ? kOneShot : kEachShot, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
        QLabel* thumb = new QLabel;
        thumb->setFixedSize(size);
        thumb->setPixmap(roundedPicture(picture, size, devicePixelRatioF()));
        thumb->setAccessibleName(one ? QStringLiteral("What your screen showed") : QStringLiteral("What screen %1 showed").arg(thumbs_.size() + 1));
        shots_->layout()->addWidget(thumb);
        thumbs_ << thumb;
    }
    if (blank) {
        setHeading(QStringLiteral("Your screen came out black"));
        advice_->setText(QStringLiteral("Set Display Mode to Borderless Window in the game's video settings, then press the capture hotkey again."));
    } else {
        const bool hidden = std::any_of(pictures_.begin(), pictures_.end(), [](const QImage& picture) { return hiddenShare(picture) >= kMayHideTheMap; });
        setHeading(QStringLiteral("What Ring Predictor saw"));
        advice_->setText((one ? QStringLiteral("Is your map in this picture? If not, open it in the game and press the capture hotkey while it is up. If it is, save the picture and send it with a problem report.")
                              : QStringLiteral("Is your map in one of these pictures? If not, open it in the game and press the capture hotkey while it is up. If it is, save the pictures and send them with a problem report."))
                         + (hidden ? QStringLiteral(" If Ring Predictor's own window is in front of your map, move the window away and try again.") : QString()));
    }
    save_->setText(one ? QStringLiteral("SAVE PICTURE") : QStringLiteral("SAVE PICTURES"));
}

void MissCard::clear() {
    qDeleteAll(thumbs_);
    thumbs_.clear();
    pictures_.clear();
    notice_->say(QString());
}

} // namespace rp
