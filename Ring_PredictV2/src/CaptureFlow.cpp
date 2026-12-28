#include "CaptureFlow.h"

#include <algorithm>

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

QString text(const std::string& s) { return QString::fromStdString(s); }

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

Reading::Source sourceOf(ScreenRead::Source source) { return source == ScreenRead::Source::Screen ? Reading::Source::Screen : Reading::Source::File; }

Reading readingOf(const ScreenRead& read) {
    Reading r;
    r.source = sourceOf(read.source);
    r.name = read.name.toStdString();
    r.mapIndex = read.mapIndex;
    r.askedMap = read.askedMap;
    r.strength = read.strength;
    r.hidden = read.hidden;
    r.rings = read.rings;
    return r;
}

// "Reading storm.png..."
QString startedText(ScreenRead::Source source, const QString& name = {}) {
    Reading r;
    r.source = sourceOf(source);
    r.name = name.toStdString();
    return text(r.started());
}

} // namespace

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
        drop();
        home_->setStatus(text(reading_.confirmed(*state_->data())));
    });
    connect(card_, &ConfirmCard::discarded, this, [this] {
        if (!pending_) return;
        drop();
        state_->restore(before_);
        home_->setStatus(QString::fromLatin1(kDiscarded));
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
    home_->setStatus(startedText(ScreenRead::Source::Screen));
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
    home_->setStatus(startedText(ScreenRead::Source::File, QFileInfo(path).fileName()));
}

void CaptureFlow::readImage(const QImage& image, const QString& name) {
    if (waiting_ || !shots_->readImage(image, name)) return;
    closeMiss();
    home_->setStatus(startedText(ScreenRead::Source::File, name));
}

// ---- What came back

void CaptureFlow::finished(const ScreenRead& read) {
    const bool screen = read.source == ScreenRead::Source::Screen;

    if (read.again) {                                               // the same picture, read again as the map the user named
        if (!pending_) return;
        if (wanted_ >= 0 && wanted_ != read.askedMap && shots_->rereadAs(wanted_)) {
            home_->setStatus(text(readingAgainAs(*state_->data(), wanted_)));      // the user has picked another since
            return;
        }
        wanted_ = -1;
        card_->setBusy(false);
        if (read.askedMap < 0) { showCard(); return; }              // the map left the data meanwhile: the reading stands
        read_ = read;
        reading_ = readingOf(read);
        {
            const QScopedValueRollback<bool> mine(applying_, true);
            state_->restore(before_);
        }
        apply();
        home_->setStatus(text(reading_.readAgain(*state_->data())), !read.found());
        return;
    }
    wanted_ = -1;
    card_->setBusy(false);

    if (screen && overlay_) {
        bringOverlayBack();                                         // the answer may be there before the last look
        overlay_->say(QString());                                   // "Reading the map..." has had its time
    }
    if (!read.opened) {
        const QString problem = text(readingOf(read).notOpened());
        home_->setStatus(problem, true);
        if (screen && overlay_) overlay_->say(problem, true);
        emit answered(false);
        return;
    }
    if (!read.found()) {
        const QString problem = text(readingOf(read).noMap());
        home_->setStatus(problem, true);
        if (screen && overlay_) overlay_->say(problem, true);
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
    reading_ = readingOf(read);
    apply();

    const QString summary = text(reading_.summary(*state_->data()));
    home_->setStatus(summary);
    if (overlay_) {
        if (reading_.newestRing()) {
            overlay_->setNote(text(matchText(read.strength)) + (reading_.partHidden() ? QStringLiteral(". Part of the map was hidden. Not confirmed yet.") : QStringLiteral(". Not confirmed yet.")));
        } else {
            overlay_->setNote(QString());
            if (screen) overlay_->say(summary, true);
        }
    }
    emit answered(true);
}

// Puts the reading into the session: the map, and every ring from Ring 2 on, numbered as the user corrected them
void CaptureFlow::apply() {
    const QScopedValueRollback<bool> mine(applying_, true);
    if (reading_.found()) state_->applyDetectedRings(reading_.mapIndex, reading_.placed(*state_->data()));
    else if (reading_.askedMap >= 0) state_->setMap(reading_.askedMap);        // the user said which map it is
    showCard();
}

void CaptureFlow::showCard() {
    const DataSet& data = *state_->data();
    ConfirmCard::Reading shown;
    shown.title = text(reading_.title());
    shown.picture = sketch(read_.panel, read_.circles);
    for (const MapInfo& map : data.maps) shown.maps << text(map.name);
    shown.map = reading_.map();
    shown.ring = reading_.newestRing();
    shown.mapNote = text(reading_.mapNote(data));
    shown.ringNote = text(reading_.ringNote());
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
    if (mapIndex == reading_.map()) return;
    if (!shots_->rereadAs(mapIndex)) { showCard(); return; }        // nothing to read again: the card stays as it is
    wanted_ = mapIndex;
    card_->setBusy(true);
    home_->setStatus(text(readingAgainAs(*state_->data(), mapIndex)));
}

void CaptureFlow::followTheMap() {
    if (!pending_ || applying_) return;
    const int now = state_->mapIndex();
    if (now != (wanted_ >= 0 ? wanted_ : reading_.map())) chooseMap(now);
}

void CaptureFlow::chooseRing(int ring) {
    const int newest = reading_.newestRing();
    if (!pending_ || !newest || ring == newest) return;
    reading_.renumber(ring);
    {
        const QScopedValueRollback<bool> mine(applying_, true);
        state_->restore(before_);
    }
    apply();
    home_->setStatus(text(reading_.renumbered()));
}

} // namespace rp
