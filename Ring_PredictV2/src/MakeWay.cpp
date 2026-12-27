#include "MakeWay.h"

#include <QGuiApplication>
#include <QWidget>

#include "OverlayWindow.h"
#include "OwnWindows.h"

namespace rp {

MakeWay::MakeWay(QWidget* window, OverlayWindow* overlay, QObject* parent)
    : QObject(parent), windowShowsIn([window](const QRect& place) { return canBeSeenIn(place, window); }), overlay_(overlay),
      active_(QGuiApplication::applicationState() == Qt::ApplicationActive) {
    looking_.setInterval(250);
    staying_.setSingleShot(true);
    connect(&looking_, &QTimer::timeout, this, &MakeWay::look);
    connect(&staying_, &QTimer::timeout, this, &MakeWay::look);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        active_ = state == Qt::ApplicationActive;
        if (active_) asked_ = false;
        look();
    });
}

void MakeWay::askedFor() {
    asked_ = true;
    look();
}

void MakeWay::askedForAnAnswer() {
    if (!active_) askedFor();
}

void MakeWay::stayFor(int milliseconds) {
    if (milliseconds > 0) staying_.start(milliseconds); else staying_.stop();
    look();
}

void MakeWay::look() {
    if (stopped_) return;
    const bool inTheWay = windowShowsIn(overlay_->geometry());
    if (!inTheWay) asked_ = false;
    overlay_->setMakingWay(inTheWay && !asked_ && !staying_.isActive());
    // Another program gets in front of the window without a word to this one, so it is looked out for. The other way round
    // the app becomes the active program, and that is said.
    if (!inTheWay && !active_) looking_.stop(); else if (!looking_.isActive()) looking_.start();
}

void MakeWay::stop() {
    stopped_ = true;
    looking_.stop();
    staying_.stop();
}

} // namespace rp
