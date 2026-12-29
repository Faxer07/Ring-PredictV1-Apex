#include "HotkeyBackends.h"

#include <QKeySequence>
#include <QShortcut>
#include <QWidget>

#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QSet>
#include <qt_windows.h>
#endif

namespace rp {

// ---- Shortcuts inside the app

LocalHotkeyBackend::LocalHotkeyBackend(QWidget* host) : host_(host) {}

LocalHotkeyBackend::~LocalHotkeyBackend() {
    for (const QPointer<QShortcut>& shortcut : std::as_const(shortcuts_)) delete shortcut.data();
}

bool LocalHotkeyBackend::registerHotkey(int id, const Hotkey& key) {
    if (!key.isValid() || !key.qtKey() || !host_) return false;
    unregisterHotkey(id);
    QShortcut* shortcut = new QShortcut(QKeySequence(QKeyCombination(key.qtModifiers(), Qt::Key(key.qtKey()))), host_);
    shortcut->setContext(Qt::ApplicationShortcut);
    shortcut->setAutoRepeat(false);                    // a key held down counts once
    connect(shortcut, &QShortcut::activated, this, [this, id] { if (pressed) pressed(id); });
    shortcuts_.insert(id, shortcut);
    return true;
}

void LocalHotkeyBackend::unregisterHotkey(int id) { delete shortcuts_.take(id).data(); }

// ---- Windows

#ifdef Q_OS_WIN

namespace {

// RegisterHotKey without a window: Windows posts WM_HOTKEY to this thread's message queue, where Qt lets a native
// event filter see it. The game never notices: nothing is installed in it and no key is taken away from it except
// the registered combination itself.
class WindowsHotkeyBackend : public QObject, public HotkeyBackend, public QAbstractNativeEventFilter {
public:
    WindowsHotkeyBackend() {
        if (QCoreApplication::instance()) QCoreApplication::instance()->installNativeEventFilter(this);
    }
    ~WindowsHotkeyBackend() override {
        for (int id : std::as_const(ids_)) UnregisterHotKey(nullptr, id);
        if (QCoreApplication::instance()) QCoreApplication::instance()->removeNativeEventFilter(this);
    }

    bool registerHotkey(int id, const Hotkey& key) override {
        if (!key.isValid() || !key.nativeKey()) return false;
        unregisterHotkey(id);
        // MOD_NOREPEAT: holding the keys down does not fire again and again
        if (!RegisterHotKey(nullptr, id, key.nativeModifiers() | MOD_NOREPEAT, key.nativeKey())) return false;
        ids_.insert(id);
        return true;
    }
    void unregisterHotkey(int id) override {
        if (ids_.remove(id)) UnregisterHotKey(nullptr, id);
    }
    bool isGlobal() const override { return true; }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override {
        const MSG* msg = static_cast<const MSG*>(message);
        if (!msg || msg->message != WM_HOTKEY || msg->hwnd != nullptr) return false;
        const int id = int(msg->wParam);
        if (!ids_.contains(id)) return false;
        // answer from the event loop, not from inside the message filter
        QMetaObject::invokeMethod(this, [this, id] { if (pressed && ids_.contains(id)) pressed(id); }, Qt::QueuedConnection);
        return true;
    }

private:
    QSet<int> ids_;
};

} // namespace

std::unique_ptr<HotkeyBackend> makeHotkeyBackend(QWidget*) { return std::make_unique<WindowsHotkeyBackend>(); }

#else

std::unique_ptr<HotkeyBackend> makeHotkeyBackend(QWidget* host) { return std::make_unique<LocalHotkeyBackend>(host); }

#endif

} // namespace rp
