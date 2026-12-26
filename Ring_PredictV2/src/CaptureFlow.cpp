#include "CaptureFlow.h"

#include <cmath>

#include <QApplication>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScopedValueRollback>
#include <QTimer>
#include <QVBoxLayout>

#include "HomePage.h"
#include "OverlayWindow.h"
#include "OwnWindows.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kPictureSide = 168;
const double kPartHidden = 0.1;            // the app's own window hid this much of the map: worth a word
const QString kNoMapDetected = QString::fromUtf8("No map detected — open the map and try again.");

// The cut-out map with the circles that were found: the newest in red, the others white
QImage sketch(const QImage& panel, const std::vector<ScreenRead::Circle>& circles) {
    if (panel.isNull()) return {};
    QImage out = panel.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const double line = std::max(2.0, out.width() / 110.0);
    for (size_t i = 0; i < circles.size(); i++) {
        const QPointF middle(circles[i].x, circles[i].y);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 180), line * 2));
        p.drawEllipse(middle, circles[i].r, circles[i].r);
        p.setPen(QPen(i + 1 == circles.size() ? colors().accent : colors().text, line));
        p.drawEllipse(middle, circles[i].r, circles[i].r);
    }
    return out;
}

// "RING 2", "RINGS 2 AND 3", "RINGS 2, 3 AND 4"
QString ringsText(const QList<int>& numbers) {
    if (numbers.size() == 1) return QStringLiteral("RING %1").arg(numbers[0]);
    QStringList parts;
    for (int n : numbers) parts << QString::number(n);
    return QStringLiteral("RINGS %1 AND %2").arg(parts.mid(0, parts.size() - 1).join(QStringLiteral(", ")), parts.last());
}

} // namespace

QString confidenceWord(Confidence confidence) {
    return confidence == Confidence::High ? QStringLiteral("HIGH") : confidence == Confidence::Medium ? QStringLiteral("MEDIUM") : QStringLiteral("LOW");
}

QString matchText(double strength) {
    return QStringLiteral("MATCH %1% (%2)").arg(int(std::lround(std::clamp(strength, 0.0, 1.0) * 100))).arg(confidenceWord(mapConfidence(strength)));
}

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

// ---- CaptureFlow

CaptureFlow::CaptureFlow(GameState* state, ScreenshotManager* shots, HomePage* home, OverlayWindow* overlay, QObject* parent)
    : QObject(parent), state_(state), shots_(shots), home_(home), overlay_(overlay), card_(new ConfirmCard) {
    card_->hide();
    connect(shots_, &ScreenshotManager::finished, this, &CaptureFlow::finished);
    connect(shots_, &ScreenshotManager::busyChanged, this, &CaptureFlow::refreshBusy);
    // While a reading waits, the map chosen on the page says which map the picture shows
    connect(state_, &GameState::changed, this, &CaptureFlow::followTheMap);
    connect(card_, &ConfirmCard::mapChosen, this, &CaptureFlow::chooseMap);
    connect(card_, &ConfirmCard::ringChosen, this, &CaptureFlow::chooseRing);
    connect(card_, &ConfirmCard::confirmed, this, [this] {
        if (!pending_) return;
        const int n = newestRing();
        const QString map = mapName(read_.found() ? read_.mapIndex : read_.askedMap);
        drop();
        home_->setStatus(n ? QStringLiteral("CONFIRMED: RING %1 ON %2.").arg(n).arg(map) : QStringLiteral("CONFIRMED: %1.").arg(map));
    });
    connect(card_, &ConfirmCard::discarded, this, [this] {
        if (!pending_) return;
        drop();
        state_->restore(before_);
        home_->setStatus(QStringLiteral("DISCARDED. YOUR RINGS ARE AS THEY WERE."));
    });
    // NEW GAME while a reading waits: the reading belongs to the game that is over
    connect(state_, &GameState::cleared, this, [this] {
        if (!pending_) return;
        drop();
        home_->setStatus(QString());
    });
}

CaptureFlow::~CaptureFlow() {
    if (card_) delete card_.data();
}

QString CaptureFlow::mapName(int index) const {
    const auto data = state_->data();
    return data && index >= 0 && index < int(data->maps.size()) ? QString::fromStdString(data->maps[size_t(index)].name) : QString();
}

int CaptureFlow::newestRing() const {
    int newest = 0;
    for (const DetectedRing& ring : read_.rings) {
        const int n = ring.n + shift_;
        if (n >= 2 && n <= 4) newest = std::max(newest, n);
    }
    return newest;
}

// What can be seen of this app's windows, the overlay aside: it steps out of the picture by itself
QList<QRect> CaptureFlow::ownWindows() const {
    QList<QRect> out;
    for (const QWidget* window : QApplication::topLevelWidgets())
        if (window != overlay_) out << visibleParts(window);
    return out;
}

bool CaptureFlow::isBusy() const { return waiting_ || shots_->isBusy(); }

void CaptureFlow::refreshBusy() {
    const bool busy = isBusy();
    if (busy == busy_) return;
    busy_ = busy;
    emit busyChanged(busy);
}

void CaptureFlow::dismiss() {
    if (!pending_) return;
    drop();
    home_->setStatus(QString());
}

// ---- Asking for a reading

void CaptureFlow::captureScreen() {
    if (waiting_ || shots_->isBusy()) return;                       // one at a time
    const bool inThePicture = overlay_ && overlay_->isVisible() && !overlay_->isExcludedFromCapture();
    if (!inThePicture) { grab(); return; }
    waiting_ = true;
    refreshBusy();
    overlay_->setConcealed(true);
    QTimer::singleShot(std::max(0, settleMilliseconds), this, [this] {
        waiting_ = false;
        grab();
    });
}

void CaptureFlow::grab() {
    const bool started = shots_->captureScreens(ownWindows());      // the screens are grabbed before this returns
    if (overlay_) overlay_->setConcealed(false);
    refreshBusy();
    if (!started) return;
    home_->setStatus(QStringLiteral("READING THE MAP OFF YOUR SCREEN..."));
    if (overlay_) {
        overlay_->reveal();                                         // the answer is wanted in the game
        overlay_->say(QStringLiteral("READING THE MAP..."), false, 60000);
    }
}

void CaptureFlow::readFile(const QString& path) {
    if (waiting_ || !shots_->readFile(path)) return;
    home_->setStatus(QStringLiteral("READING %1...").arg(QFileInfo(path).fileName()));
}

void CaptureFlow::readImage(const QImage& image, const QString& name) {
    if (waiting_ || !shots_->readImage(image, name)) return;
    home_->setStatus(QStringLiteral("READING %1...").arg(name.isEmpty() ? QStringLiteral("THE PICTURE") : name));
}

// ---- What came back

void CaptureFlow::finished(const ScreenRead& read) {
    const bool screen = read.source == ScreenRead::Source::Screen;

    if (read.again) {                                               // the same picture, read again as the map the user named
        if (!pending_) return;
        if (wanted_ >= 0 && wanted_ != read.askedMap && shots_->rereadAs(wanted_)) {
            home_->setStatus(QStringLiteral("READING IT AGAIN AS %1...").arg(mapName(wanted_)));   // the user has picked another since
            return;
        }
        wanted_ = -1;
        card_->setBusy(false);
        if (read.askedMap < 0) { showCard(); return; }              // the map left the data meanwhile: the reading stands
        read_ = read;
        shift_ = 0;
        {
            const QScopedValueRollback<bool> mine(applying_, true);
            state_->restore(before_);
        }
        apply();
        if (read.found()) home_->setStatus(QStringLiteral("READ AGAIN AS %1. CHECK IT, THEN CONFIRM.").arg(mapName(read.mapIndex)));
        else home_->setStatus(QStringLiteral("THE PICTURE DOES NOT MATCH %1. PICK ANOTHER MAP, OR TAP THE MAP TO PLACE YOUR RING.").arg(mapName(read.askedMap)), true);
        return;
    }
    wanted_ = -1;
    card_->setBusy(false);

    if (screen && overlay_) overlay_->say(QString());               // "READING THE MAP..." has had its time
    if (!read.opened) {
        const QString text = screen ? QStringLiteral("THE SCREEN COULD NOT BE CAPTURED. TRY AGAIN.")
                                    : QStringLiteral("%1 DID NOT OPEN AS A PICTURE. TRY A PNG OR JPG SCREENSHOT.").arg(read.name);
        home_->setStatus(text, true);
        if (screen && overlay_) overlay_->say(text, true);
        emit answered(false);
        return;
    }
    if (!read.found()) {
        const QString text = screen ? kNoMapDetected
                                    : QString::fromUtf8("No map detected in %1 — use a screenshot of the in-game map and try again.").arg(read.name);
        home_->setStatus(text, true);
        if (screen && overlay_) overlay_->say(text, true);
        emit answered(false);
        return;
    }

    // A map. A reading that was still waiting stands as it is; this one can be discarded back to it.
    before_ = state_->snapshot();
    pending_ = true;
    read_ = read;
    shift_ = 0;
    apply();

    const QString map = mapName(read.mapIndex);
    const QString from = screen ? QStringLiteral("OFF YOUR SCREEN") : QStringLiteral("FROM %1").arg(read.name.isEmpty() ? QStringLiteral("THE PICTURE") : read.name);
    QList<int> usable;
    bool ring1 = false;
    for (const DetectedRing& ring : read.rings) { if (ring.n >= 2 && ring.n <= 4) usable << ring.n; else if (ring.n == 1) ring1 = true; }
    const bool partHidden = read.hidden >= kPartHidden;
    if (!usable.isEmpty()) {
        home_->setStatus((partHidden ? QStringLiteral("%1, %2 READ %3. RING PREDICTOR'S WINDOW HID PART OF THE MAP: CHECK THE RING, THEN CONFIRM.")
                                     : QStringLiteral("%1, %2 READ %3. CHECK IT, THEN CONFIRM.")).arg(map, ringsText(usable), from));
        if (overlay_) overlay_->setNote(matchText(read.strength) + (partHidden ? QStringLiteral(". PART OF THE MAP WAS HIDDEN. NOT CONFIRMED YET.") : QStringLiteral(". NOT CONFIRMED YET.")));
        emit answered(true);
        return;
    }
    // Ring 1 by itself is only ever read when all of it shows, and Ring 2 would lie inside it: nothing is in the way then
    const QString text = (ring1        ? QStringLiteral("%1, RING 1 ONLY. THE ODDS START AT RING 2: READ THE MAP AGAIN ONCE RING 2 SHOWS.")
                          : partHidden ? QStringLiteral("%1, BUT NO RING FOUND. MOVE RING PREDICTOR'S WINDOW OFF THE MAP AND READ IT AGAIN.")
                                       : QStringLiteral("%1, BUT NO RING FOUND. TAP THE MAP TO PLACE YOUR NEWEST RING.")).arg(map);
    home_->setStatus(text);
    if (overlay_) {
        overlay_->setNote(QString());
        if (screen) overlay_->say(text, true);
    }
    emit answered(true);
}

// Puts the reading into the session: the map, and every ring from Ring 2 on, numbered as the user corrected them
void CaptureFlow::apply() {
    const QScopedValueRollback<bool> mine(applying_, true);
    const auto data = state_->data();
    if (read_.found() && data && read_.mapIndex < int(data->maps.size())) {
        const double size = data->maps[size_t(read_.mapIndex)].sizeMeters;
        std::vector<GameState::Ring> rings;
        for (const DetectedRing& ring : read_.rings) {
            const int n = ring.n + shift_;
            if (n >= 2 && n <= 4) rings.push_back({n, ring.u * size, ring.v * size, false});
        }
        state_->applyDetectedRings(read_.mapIndex, rings);
    } else if (read_.askedMap >= 0) {
        state_->setMap(read_.askedMap);                             // the user said which map it is
    }
    showCard();
}

void CaptureFlow::showCard() {
    ConfirmCard::Reading shown;
    const bool screen = read_.source == ScreenRead::Source::Screen;
    shown.title = screen ? QStringLiteral("READ OFF YOUR SCREEN") : QStringLiteral("READ FROM %1").arg(read_.name.isEmpty() ? QStringLiteral("THE PICTURE") : read_.name);
    shown.picture = sketch(read_.panel, read_.circles);
    if (const auto data = state_->data()) for (const MapInfo& map : data->maps) shown.maps << QString::fromStdString(map.name);
    shown.map = read_.found() ? read_.mapIndex : read_.askedMap;
    shown.ring = newestRing();
    shown.mapNote = read_.found() ? matchText(read_.strength) : QStringLiteral("NO MATCH WITH %1").arg(mapName(read_.askedMap));
    if (shown.ring) {
        double score = 0;
        for (const DetectedRing& ring : read_.rings) if (ring.n + shift_ == shown.ring) score = ring.score;
        Confidence sure = ringConfidence(score);
        if (read_.hidden >= kPartHidden && sure == Confidence::High) sure = Confidence::Medium;      // a part of a circle fits more than one ring
        shown.ringNote = QStringLiteral("CONFIDENCE: %1").arg(confidenceWord(sure));
    } else {
        bool ring1 = false;
        for (const DetectedRing& ring : read_.rings) ring1 = ring1 || ring.n + shift_ == 1;
        shown.ringNote = ring1 ? QStringLiteral("RING 1 ONLY") : QStringLiteral("NO RING FOUND");
    }
    card_->setReading(shown);
    home_->setConfirmCard(card_);
}

void CaptureFlow::drop() {
    pending_ = false;
    wanted_ = -1;
    card_->setBusy(false);
    home_->setConfirmCard(nullptr);
    shots_->forget();
    if (overlay_) overlay_->setNote(QString());
}

// ---- Corrections

// The user says which map the picture shows: on the card, or with the map buttons of the page
void CaptureFlow::chooseMap(int mapIndex) {
    if (!pending_ || mapIndex < 0) return;
    {
        const QScopedValueRollback<bool> mine(applying_, true);
        state_->setMap(mapIndex);                                   // the page shows the map that was named, at once
    }
    if (shots_->isBusy()) { wanted_ = mapIndex; return; }           // asked for when the reading that runs is back
    const int shown = read_.found() ? read_.mapIndex : read_.askedMap;
    if (mapIndex == shown) return;
    if (!shots_->rereadAs(mapIndex)) { showCard(); return; }        // nothing to read again: the card stays as it is
    wanted_ = mapIndex;
    card_->setBusy(true);
    home_->setStatus(QStringLiteral("READING IT AGAIN AS %1...").arg(mapName(mapIndex)));
}

void CaptureFlow::followTheMap() {
    if (!pending_ || applying_) return;
    const int shown = read_.found() ? read_.mapIndex : read_.askedMap;
    const int now = state_->mapIndex();
    if (now != (wanted_ >= 0 ? wanted_ : shown)) chooseMap(now);
}

void CaptureFlow::chooseRing(int ring) {
    const int newest = newestRing();
    if (!pending_ || !newest || ring == newest) return;
    shift_ += ring - newest;
    {
        const QScopedValueRollback<bool> mine(applying_, true);
        state_->restore(before_);
    }
    apply();
    home_->setStatus(QStringLiteral("TAKEN AS RING %1. CHECK IT, THEN CONFIRM.").arg(ring));
}

} // namespace rp
