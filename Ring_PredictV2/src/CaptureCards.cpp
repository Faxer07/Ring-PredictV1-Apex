#include "CaptureCards.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kPictureSide = 168;
const int kShotWidth = 280, kShotHeight = 158;      // at most, for each screen

} // namespace

// ---- ConfirmCard

ConfirmCard::ConfirmCard(QWidget* parent) : QWidget(parent) {
    setAccessibleName(QStringLiteral("Check what was read"));
    title_ = makeLabel(QString(), 15, true);
    shot_ = new QLabel;
    shot_->setFixedSize(kPictureSide, kPictureSide);
    shot_->setAlignment(Qt::AlignCenter);
    shot_->setAccessibleName(QStringLiteral("The map as it was read, with the circles that were found"));
    map_ = new ComboBox;
    ring_ = new ComboBox;
    map_->setAccessibleName(QStringLiteral("Map"));
    ring_->setAccessibleName(QStringLiteral("Ring"));
    mapNote_ = makeLabel(QString(), 13, false, Tone::Primary, true);
    ringNote_ = makeLabel(QString(), 13, false, Tone::Primary, true);
    confirm_ = new Button(QStringLiteral("CONFIRM"), Button::Filled);
    discard_ = new Button(QStringLiteral("DISCARD"), Button::Outlined);
    confirm_->setCompact(true);
    discard_->setCompact(true);

    QGridLayout* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    QLabel* mapLabel = makeLabel(QStringLiteral("MAP"), 13, false, Tone::Secondary);
    QLabel* ringLabel = makeLabel(QStringLiteral("RING"), 13, false, Tone::Secondary);
    mapLabel->setBuddy(map_);
    ringLabel->setBuddy(ring_);
    grid->addWidget(mapLabel, 0, 0);
    grid->addWidget(map_, 0, 1);
    grid->addWidget(mapNote_, 0, 2);
    grid->addWidget(ringLabel, 1, 0);
    grid->addWidget(ring_, 1, 1);
    grid->addWidget(ringNote_, 1, 2);
    grid->setColumnStretch(2, 1);

    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->setSpacing(12);
    buttons->addWidget(confirm_);
    buttons->addWidget(discard_);
    buttons->addStretch(1);

    QVBoxLayout* right = new QVBoxLayout;
    right->setSpacing(10);
    right->addWidget(title_);
    right->addLayout(grid);
    right->addLayout(buttons);
    right->addWidget(makeLabel(QStringLiteral("IF THE MAP OR THE RING IS WRONG, CHANGE IT HERE. IF THE CIRCLE IS OFF, DRAG IT ON THE MAP."), 13, false, Tone::Secondary, true));
    right->addStretch(1);

    QHBoxLayout* across = new QHBoxLayout(this);
    across->setContentsMargins(16, 16, 16, 16);
    across->setSpacing(16);
    across->addWidget(shot_, 0, Qt::AlignTop);
    across->addLayout(right, 1);

    connect(map_, &QComboBox::activated, this, [this](int index) { emit mapChosen(index); });
    connect(ring_, &QComboBox::activated, this, [this](int index) {
        const int n = ring_->itemData(index).toInt();
        if (n) emit ringChosen(n);
    });
    connect(confirm_, &Button::clicked, this, &ConfirmCard::confirmed);
    connect(discard_, &Button::clicked, this, &ConfirmCard::discarded);
}

QString ConfirmCard::title() const { return title_->text(); }
QString ConfirmCard::mapNote() const { return mapNote_->text(); }
QString ConfirmCard::ringNote() const { return ringNote_->text(); }
QRect ConfirmCard::pictureRect() const { return QRect(shot_->mapTo(this, QPoint()), shot_->size()); }

void ConfirmCard::setReading(const Reading& reading) {
    title_->setText(reading.title);
    picture_ = reading.picture;
    if (picture_.isNull()) {
        shot_->setPixmap(QPixmap());
        shot_->setText(QStringLiteral("NO PICTURE"));
        shot_->setFont(Theme::font(12));
    } else {
        const double ratio = devicePixelRatioF();
        QPixmap small = QPixmap::fromImage(picture_.scaled(QSize(kPictureSide, kPictureSide) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        small.setDevicePixelRatio(ratio);
        shot_->setPixmap(small);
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
        ring_->addItem(QStringLiteral("NONE"), 0);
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

void ConfirmCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), colors().background);
    p.setPen(QPen(colors().accent, 1));
    p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
    p.fillRect(pictureRect(), blend(colors().textSecondary, .12, colors().background));
}

// ---- MissCard

MissCard::MissCard(QWidget* parent) : QWidget(parent) {
    setAccessibleName(QStringLiteral("What the app saw"));
    title_ = makeLabel(QString(), 15, true, Tone::Primary, true);
    advice_ = makeLabel(QString(), 13, false, Tone::Primary, true);
    notice_ = new Notice(13);
    save_ = new Button(QStringLiteral("SAVE PICTURE"), Button::Outlined);
    close_ = new Button(QStringLiteral("CLOSE"), Button::Outlined);
    save_->setCompact(true);
    close_->setCompact(true);
    shots_ = new QWidget;
    new FlowLayout(shots_, 12, 12);

    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->setSpacing(12);
    buttons->addWidget(save_);
    buttons->addWidget(close_);
    buttons->addStretch(1);

    QVBoxLayout* down = new QVBoxLayout(this);
    down->setContentsMargins(16, 16, 16, 16);
    down->setSpacing(12);
    down->addWidget(title_);
    down->addWidget(shots_);
    down->addWidget(advice_);
    down->addLayout(buttons);
    down->addWidget(notice_);

    connect(save_, &Button::clicked, this, &MissCard::saveRequested);
    connect(close_, &Button::clicked, this, &MissCard::closed);
}

QString MissCard::title() const { return title_->text(); }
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
    for (const QImage& picture : pictures_) {
        const QSize size = picture.size().scaled(QSize(kShotWidth, kShotHeight), Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
        const double ratio = devicePixelRatioF();
        QPixmap small = QPixmap::fromImage(picture.convertToFormat(QImage::Format_ARGB32_Premultiplied).scaled(size * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        small.setDevicePixelRatio(ratio);
        QLabel* thumb = new QLabel;
        thumb->setFixedSize(size);
        thumb->setPixmap(small);
        thumb->setAccessibleName(pictures_.size() == 1 ? QStringLiteral("What your screen showed") : QStringLiteral("What screen %1 showed").arg(thumbs_.size() + 1));
        shots_->layout()->addWidget(thumb);
        thumbs_ << thumb;
    }
    const bool one = pictures_.size() == 1;
    if (blank) {
        title_->setText(QStringLiteral("YOUR SCREEN CAME OUT BLACK"));
        advice_->setText(QStringLiteral("Set Display Mode to Borderless Window in the game's video settings, then press the capture hotkey again."));
    } else {
        title_->setText(QStringLiteral("WHAT RING PREDICTOR SAW"));
        advice_->setText((one ? QStringLiteral("Is your map in this picture? If not, open it in the game and press the capture hotkey while it is up. If it is, save the picture and send it with a problem report.")
                              : QStringLiteral("Is your map in one of these pictures? If not, open it in the game and press the capture hotkey while it is up. If it is, save the pictures and send them with a problem report.")));
    }
    save_->setText(one ? QStringLiteral("SAVE PICTURE") : QStringLiteral("SAVE PICTURES"));
}

void MissCard::clear() {
    qDeleteAll(thumbs_);
    thumbs_.clear();
    pictures_.clear();
    notice_->say(QString());
}

void MissCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), colors().background);
    p.setPen(QPen(colors().accentInactive, 1));
    p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
}

} // namespace rp
