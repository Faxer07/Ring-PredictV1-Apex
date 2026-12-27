#include "CaptureFlow.h"

#include <cmath>

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPainter>
#include <QScopedValueRollback>
#include <QStandardPaths>
#include <QTimer>

#include "CaptureCards.h"
#include "HomePage.h"
#include "OverlayWindow.h"
#include "OwnWindows.h"
#include "Theme.h"

namespace rp {

namespace {

const double kPartHidden = 0.1;            // the app's own window hid this much of the map: worth a word
const QString kNoMapDetected = QString::fromUtf8("No map detected — open the map and try again.");
const int kNameShown = 40, kNameEnd = 14;  // of a file's name, in letters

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

// "Ring 2", "Rings 2 and 3", "Rings 2, 3 and 4"
QString ringsText(const QList<int>& numbers) {
    if (numbers.size() == 1) return QStringLiteral("Ring %1").arg(numbers[0]);
    QStringList parts;
    for (int n : numbers) parts << QString::number(n);
    return QStringLiteral("Rings %1 and %2").arg(parts.mid(0, parts.size() - 1).join(QStringLiteral(", ")), parts.last());
}

// What to call a picture in a sentence. A long file name loses its middle: it could not be broken over two lines.
QString called(const QString& name) {
    if (name.isEmpty()) return QStringLiteral("the picture");
    if (name.size() <= kNameShown) return name;
    return name.left(kNameShown - kNameEnd - 1) + QChar(0x2026) + name.right(kNameEnd);
}

} // namespace

QString confidenceWord(Confidence confidence) {
    return confidence == Confidence::High ? QStringLiteral("high") : confidence == Confidence::Medium ? QStringLiteral("medium") : QStringLiteral("low");
}

QString matchText(double strength) {
    return QStringLiteral("Match %1% (%2)").arg(int(std::lround(std::clamp(strength, 0.0, 1.0) * 100))).arg(confidenceWord(mapConfidence(strength)));
}

// ---- CaptureFlow

CaptureFlow::CaptureFlow(GameState* state, ScreenshotManager* shots, HomePage* home, OverlayWindow* overlay, QObject* parent)
    : QObject(parent), state_(state), shots_(shots), home_(home), overlay_(overlay), card_(new ConfirmCard), miss_(new MissCard) {
    card_->hide();
    miss_->hide();
    connect(shots_, &ScreenshotManager::finished, this, &CaptureFlow::finished);
    connect(shots_, &ScreenshotManager::lastLookTaken, this, [this] {
        if (!overlay_) return;
        bringOverlayBack();
        overlay_->say(QStringLiteral("Reading the map..."), false, 60000);
    });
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
        home_->setStatus(n ? QStringLiteral("Confirmed: Ring %1 on %2.").arg(n).arg(map) : QStringLiteral("Confirmed: %1.").arg(map));
    });
    connect(card_, &ConfirmCard::discarded, this, [this] {
        if (!pending_) return;
        drop();
        state_->restore(before_);
        home_->setStatus(QStringLiteral("Discarded. Your rings are as they were."));
    });
    // NEW GAME while a reading waits: the reading belongs to the game that is over
    connect(state_, &GameState::cleared, this, [this] {
        if (!pending_ && miss_->pictures().isEmpty()) return;
        closeMiss();
        if (pending_) drop();
        home_->setStatus(QString());
    });
    connect(miss_, &MissCard::closed, this, &CaptureFlow::closeMiss);
    connect(miss_, &MissCard::saveRequested, this, &CaptureFlow::saveMiss);
    chooseSaveFile = [this](const QString& suggested) {
        const QDir pictures(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
        return QFileDialog::getSaveFileName(home_->window(), QStringLiteral("Save Picture"), pictures.filePath(suggested), QStringLiteral("PNG picture (*.png)"));
    };
}

ConfirmCard* CaptureFlow::card() const { return card_; }
MissCard* CaptureFlow::missCard() const { return miss_; }

CaptureFlow::~CaptureFlow() {
    if (card_) delete card_.data();
    if (miss_) delete miss_.data();
}

QString CaptureFlow::mapName(int index) const {
    const auto data = state_->data();
    return data && index >= 0 && index < int(data->maps.size()) ? GameState::mapInWords(QString::fromStdString(data->maps[size_t(index)].name)) : QString();
}

int CaptureFlow::newestRing() const {
    int newest = 0;
    for (const DetectedRing& ring : read_.rings) {
        const int n = ring.n + shift_;
        if (n >= 2 && n <= 4) newest = std::max(newest, n);
    }
    return newest;
}

// What can be seen of this app's windows. Not the overlay: it steps aside while the screens are looked at.
QList<QRect> CaptureFlow::ownWindows() const {
    QList<QRect> out;
    for (const QWidget* window : QApplication::topLevelWidgets()) if (window != overlay_) out << visibleParts(window);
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

// ---- A capture without a map

void CaptureFlow::closeMiss() {
    if (miss_->pictures().isEmpty()) return;
    miss_->clear();
    if (!pending_) home_->setConfirmCard(nullptr);
}

// One file for each screen: the first under the name the user chose, the others beside it under names nothing has yet
void CaptureFlow::saveMiss() {
    const QList<QImage> pictures = miss_->pictures();
    QString path = chooseSaveFile && !pictures.isEmpty() ? chooseSaveFile(QStringLiteral("ring-predictor-screen.png")) : QString();
    if (path.isEmpty()) return;
    const QFileInfo chosen(path);
    const QDir folder = chosen.dir();
    const QString base = chosen.completeBaseName();
    if (chosen.suffix().compare(QLatin1String("png"), Qt::CaseInsensitive) != 0) path += QLatin1String(".png");
    QStringList saved;
    int number = 2;
    for (int i = 0; i < pictures.size(); i++) {
        if (i > 0) do path = folder.filePath(QStringLiteral("%1 %2.png").arg(base).arg(number++)); while (QFileInfo::exists(path));
        if (!pictures[i].save(path, "PNG")) {
            miss_->say(QStringLiteral("%1 could not be saved. Pick another folder.").arg(QDir::toNativeSeparators(path)), true);
            return;
        }
        saved << QDir::toNativeSeparators(path);
    }
    miss_->say(QStringLiteral("Saved: %1").arg(saved.join(QStringLiteral(", "))));
}

// ---- Asking for a reading

void CaptureFlow::captureScreen() {
    if (waiting_ || shots_->isBusy()) return;                       // one at a time
    // From here to the last look the overlay is out of the picture, even if it is turned on meanwhile
    aside_ = overlay_ != nullptr;
    if (aside_) overlay_->setConcealed(true);
    if (!aside_ || !overlay_->isVisible()) { grab(); return; }
    waiting_ = true;
    refreshBusy();
    QTimer::singleShot(std::max(0, settleMilliseconds), this, [this] {
        waiting_ = false;
        grab();
    });
}

void CaptureFlow::grab() {
    const bool started = shots_->captureScreens([this] { return ownWindows(); });      // the first look is taken before this returns
    refreshBusy();
    if (!started) { bringOverlayBack(); return; }                   // the picture from before is being read again
    closeMiss();
    home_->setStatus(QStringLiteral("Reading the map off your screen..."));
}

// Once for each capture: an overlay that the user hides after that stays hidden
void CaptureFlow::bringOverlayBack() {
    if (!aside_) return;
    aside_ = false;
    overlay_->setConcealed(false);
    overlay_->reveal();                                             // the answer is wanted in the game
}

void CaptureFlow::readFile(const QString& path) {
    if (waiting_ || !shots_->readFile(path)) return;
    closeMiss();
    home_->setStatus(QStringLiteral("Reading %1...").arg(called(QFileInfo(path).fileName())));
}

void CaptureFlow::readImage(const QImage& image, const QString& name) {
    if (waiting_ || !shots_->readImage(image, name)) return;
    closeMiss();
    home_->setStatus(QStringLiteral("Reading %1...").arg(called(name)));
}

// ---- What came back

void CaptureFlow::finished(const ScreenRead& read) {
    const bool screen = read.source == ScreenRead::Source::Screen;

    if (read.again) {                                               // the same picture, read again as the map the user named
        if (!pending_) return;
        if (wanted_ >= 0 && wanted_ != read.askedMap && shots_->rereadAs(wanted_)) {
            home_->setStatus(QStringLiteral("Reading it again as %1...").arg(mapName(wanted_)));   // the user has picked another since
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
        if (read.found()) home_->setStatus(QStringLiteral("Read again as %1. Check it, then confirm.").arg(mapName(read.mapIndex)));
        else home_->setStatus(QStringLiteral("The picture does not match %1. Pick another map, or tap the map to place your ring.").arg(mapName(read.askedMap)), true);
        return;
    }
    wanted_ = -1;
    card_->setBusy(false);

    if (screen && overlay_) {
        bringOverlayBack();                                         // the answer may be there before the last look
        overlay_->say(QString());                                   // "Reading the map..." has had its time
    }
    if (!read.opened) {
        const QString text = screen ? QStringLiteral("The screen could not be captured. Try again.")
                                    : QStringLiteral("%1 did not open as a picture. Try a PNG or JPG screenshot.").arg(called(read.name));
        home_->setStatus(text, true);
        if (screen && overlay_) overlay_->say(text, true);
        emit answered(false);
        return;
    }
    if (!read.found()) {
        const QString text = screen ? kNoMapDetected
                                    : QString::fromUtf8("No map detected in %1 — use a screenshot of the in-game map and try again.").arg(called(read.name));
        home_->setStatus(text, true);
        if (screen && overlay_) overlay_->say(text, true);
        if (screen && !pending_) {                                  // a reading that waits keeps its card
            miss_->setPictures(read.seen, read.blank);
            home_->setConfirmCard(miss_);
        }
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
    const QString from = screen ? QStringLiteral("off your screen") : QStringLiteral("from %1").arg(called(read.name));
    QList<int> usable;
    bool ring1 = false;
    for (const DetectedRing& ring : read.rings) { if (ring.n >= 2 && ring.n <= 4) usable << ring.n; else if (ring.n == 1) ring1 = true; }
    const bool partHidden = read.hidden >= kPartHidden;
    if (!usable.isEmpty()) {
        const QString check = partHidden          ? QStringLiteral("Ring Predictor's window hid part of the map: check the ring, then confirm.")
                              : usable.size() > 1 ? QStringLiteral("Check them, then confirm.")
                                                  : QStringLiteral("Check it, then confirm.");
        home_->setStatus(QStringLiteral("%1, %2 read %3. %4").arg(map, ringsText(usable), from, check));
        if (overlay_) overlay_->setNote(matchText(read.strength) + (partHidden ? QStringLiteral(". Part of the map was hidden. Not confirmed yet.") : QStringLiteral(". Not confirmed yet.")));
        emit answered(true);
        return;
    }
    // Ring 1 by itself is only ever read when all of it shows, and Ring 2 would lie inside it: nothing is in the way then
    const QString text = (ring1        ? QStringLiteral("%1, Ring 1 only. The odds start at Ring 2: read the map again once Ring 2 shows.")
                          : partHidden ? QStringLiteral("%1, but no ring found. Move Ring Predictor's window off the map and read it again.")
                                       : QStringLiteral("%1, but no ring found. Tap the map to place your newest ring.")).arg(map);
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
    shown.title = screen ? QStringLiteral("Read off your screen") : QStringLiteral("Read from %1").arg(called(read_.name));
    shown.picture = sketch(read_.panel, read_.circles);
    if (const auto data = state_->data()) for (const MapInfo& map : data->maps) shown.maps << QString::fromStdString(map.name);
    shown.map = read_.found() ? read_.mapIndex : read_.askedMap;
    shown.ring = newestRing();
    shown.mapNote = read_.found() ? matchText(read_.strength) : QStringLiteral("No match with %1").arg(mapName(read_.askedMap));
    if (shown.ring) {
        double score = 0;
        for (const DetectedRing& ring : read_.rings) if (ring.n + shift_ == shown.ring) score = ring.score;
        Confidence sure = ringConfidence(score);
        if (read_.hidden >= kPartHidden && sure == Confidence::High) sure = Confidence::Medium;      // a part of a circle fits more than one ring
        shown.ringNote = QStringLiteral("Confidence: %1").arg(confidenceWord(sure));
    } else {
        bool ring1 = false;
        for (const DetectedRing& ring : read_.rings) ring1 = ring1 || ring.n + shift_ == 1;
        shown.ringNote = ring1 ? QStringLiteral("Ring 1 only") : QStringLiteral("No ring found");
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
    home_->setStatus(QStringLiteral("Reading it again as %1...").arg(mapName(mapIndex)));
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
    home_->setStatus(QStringLiteral("Taken as Ring %1. Check it, then confirm.").arg(ring));
}

} // namespace rp
