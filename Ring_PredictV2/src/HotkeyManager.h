// The two global hotkeys: which combination each has, registering them with the operating system, and what
// happens when a combination is refused or its action is still running.
#pragma once

#include <QObject>

#include <functional>
#include <memory>

#include "Hotkey.h"

namespace rp {

enum class HotkeyAction { Capture = 1, Overlay = 2 };

// What the operating system offers. The Windows one uses RegisterHotKey; the tests use a stand-in.
class HotkeyBackend {
public:
    virtual ~HotkeyBackend() = default;
    // False when the system refuses the combination, which mostly means another program has it
    virtual bool registerHotkey(int id, const Hotkey& key) = 0;
    virtual void unregisterHotkey(int id) = 0;
    // False when the hotkeys only work while this app has the keyboard
    virtual bool isGlobal() const = 0;
    // Set by the manager; the backend calls it with the id of the hotkey that was pressed
    std::function<void(int)> pressed;
};

class HotkeyManager : public QObject {
    Q_OBJECT
public:
    explicit HotkeyManager(std::unique_ptr<HotkeyBackend> backend, QObject* parent = nullptr);
    ~HotkeyManager() override;

    static Hotkey defaultFor(HotkeyAction action);     // ALT+Z for Capture, ALT+Y for Overlay
    static QString labelFor(HotkeyAction action);      // "Capture Hotkey", "Overlay Hotkey"

    // Registers both. A refusal is kept for Settings to show: see registrationError().
    void start(const Hotkey& capture, const Hotkey& overlay);
    Hotkey binding(HotkeyAction action) const;
    // Gives the action a new combination. Returns why not, and keeps the old one working, when the combination is
    // unusable, belongs to the other action, or the system refuses it. Empty string on success.
    QString rebind(HotkeyAction action, const Hotkey& key);
    void resetToDefaults();
    // Empty when the action's hotkey is registered
    QString registrationError(HotkeyAction action) const;
    bool isGlobal() const;

    // While a Settings field is recording, both hotkeys are released so the keys reach the field
    void suspend();
    void resume();
    // A press is ignored while its action is still running
    void setBusy(HotkeyAction action, bool busy);
    bool isBusy(HotkeyAction action) const;

signals:
    void triggered(rp::HotkeyAction action);
    void bindingsChanged();
    void registrationChanged();

private:
    struct Slot {
        Hotkey key;
        bool registered = false;
        bool busy = false;
        QString error;
    };
    Slot& slot(HotkeyAction action) { return action == HotkeyAction::Capture ? capture_ : overlay_; }
    const Slot& slot(HotkeyAction action) const { return action == HotkeyAction::Capture ? capture_ : overlay_; }
    void attach(HotkeyAction action);
    void release(HotkeyAction action);
    void onPressed(int id);

    std::unique_ptr<HotkeyBackend> backend_;
    Slot capture_, overlay_;
    bool suspended_ = false;
};

} // namespace rp

Q_DECLARE_METATYPE(rp::HotkeyAction)
