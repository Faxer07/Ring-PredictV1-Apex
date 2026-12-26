#include "HotkeyManager.h"

namespace rp {
namespace {

QString refusedText(const Hotkey& key) {
    return QString("%1 could not be registered: another program is already using it.").arg(key.toString());
}

HotkeyAction otherAction(HotkeyAction a) { return a == HotkeyAction::Capture ? HotkeyAction::Overlay : HotkeyAction::Capture; }

} // namespace

HotkeyManager::HotkeyManager(std::unique_ptr<HotkeyBackend> backend, QObject* parent) : QObject(parent), backend_(std::move(backend)) {
    qRegisterMetaType<rp::HotkeyAction>();
    backend_->pressed = [this](int id) { onPressed(id); };
}

HotkeyManager::~HotkeyManager() {
    backend_->pressed = nullptr;
    release(HotkeyAction::Capture);
    release(HotkeyAction::Overlay);
}

Hotkey HotkeyManager::defaultFor(HotkeyAction action) {
    return Hotkey::parse(action == HotkeyAction::Capture ? "ALT+Z" : "ALT+Y");
}

QString HotkeyManager::labelFor(HotkeyAction action) {
    return action == HotkeyAction::Capture ? "Capture Hotkey" : "Overlay Hotkey";
}

void HotkeyManager::attach(HotkeyAction action) {
    Slot& s = slot(action);
    if (suspended_ || s.registered || !s.key.isValid()) return;
    s.registered = backend_->registerHotkey(int(action), s.key);
    s.error = s.registered ? QString() : refusedText(s.key) + " Choose a different combination.";
}

void HotkeyManager::release(HotkeyAction action) {
    Slot& s = slot(action);
    if (!s.registered) return;
    backend_->unregisterHotkey(int(action));
    s.registered = false;
}

void HotkeyManager::start(const Hotkey& capture, const Hotkey& overlay) {
    release(HotkeyAction::Capture);
    release(HotkeyAction::Overlay);
    capture_.key = capture.isValid() ? capture : defaultFor(HotkeyAction::Capture);
    overlay_.key = overlay.isValid() ? overlay : defaultFor(HotkeyAction::Overlay);
    attach(HotkeyAction::Capture);
    attach(HotkeyAction::Overlay);
    emit bindingsChanged();
    emit registrationChanged();
}

Hotkey HotkeyManager::binding(HotkeyAction action) const { return slot(action).key; }

QString HotkeyManager::rebind(HotkeyAction action, const Hotkey& key) {
    const HotkeyAction other = otherAction(action);
    const QString unusable = validateHotkey(key, slot(other).key, labelFor(other));
    if (!unusable.isEmpty()) return unusable;

    Slot& s = slot(action);
    if (suspended_) {              // nothing is registered right now; resume() registers the new combination
        s.key = key;
        s.error.clear();
        emit bindingsChanged();
        return {};
    }
    const Hotkey old = s.key;
    const QString oldError = s.error;
    release(action);
    s.key = key;
    attach(action);
    if (!s.registered) {           // refused: put the old combination back exactly as it was
        s.key = old;
        attach(action);
        if (s.registered) s.error.clear(); else s.error = oldError;
        emit registrationChanged();
        return refusedText(key) + QString(" The %1 is still %2.").arg(labelFor(action), old.toString());
    }
    emit bindingsChanged();
    emit registrationChanged();
    return {};
}

void HotkeyManager::resetToDefaults() {
    release(HotkeyAction::Capture);
    release(HotkeyAction::Overlay);
    capture_.key = defaultFor(HotkeyAction::Capture);
    overlay_.key = defaultFor(HotkeyAction::Overlay);
    capture_.error.clear();
    overlay_.error.clear();
    attach(HotkeyAction::Capture);
    attach(HotkeyAction::Overlay);
    emit bindingsChanged();
    emit registrationChanged();
}

QString HotkeyManager::registrationError(HotkeyAction action) const { return slot(action).error; }

bool HotkeyManager::isGlobal() const { return backend_->isGlobal(); }

void HotkeyManager::suspend() {
    if (suspended_) return;
    release(HotkeyAction::Capture);
    release(HotkeyAction::Overlay);
    suspended_ = true;
}

void HotkeyManager::resume() {
    if (!suspended_) return;
    suspended_ = false;
    attach(HotkeyAction::Capture);
    attach(HotkeyAction::Overlay);
    emit registrationChanged();
}

void HotkeyManager::setBusy(HotkeyAction action, bool busy) { slot(action).busy = busy; }

bool HotkeyManager::isBusy(HotkeyAction action) const { return slot(action).busy; }

void HotkeyManager::onPressed(int id) {
    if (id != int(HotkeyAction::Capture) && id != int(HotkeyAction::Overlay)) return;
    const HotkeyAction action = HotkeyAction(id);
    const Slot& s = slot(action);
    if (suspended_ || !s.registered || s.busy) return;
    emit triggered(action);
}

} // namespace rp
