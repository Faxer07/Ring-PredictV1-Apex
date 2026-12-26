// How the two hotkeys reach the operating system.
//   Windows: RegisterHotKey, so they work while the game has the keyboard. Nothing is hooked or injected: the
//            system itself posts a message to this app when the combination is pressed.
//   Elsewhere: shortcuts that work while this app has the keyboard, so the app can be built and tried anywhere.
#pragma once

#include <memory>

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QShortcut>
#include <QWidget>

#include "HotkeyManager.h"

namespace rp {

// The backend for the system the app was built for. `host` is the main window.
std::unique_ptr<HotkeyBackend> makeHotkeyBackend(QWidget* host);

class LocalHotkeyBackend : public QObject, public HotkeyBackend {
    Q_OBJECT
public:
    explicit LocalHotkeyBackend(QWidget* host);
    ~LocalHotkeyBackend() override;

    bool registerHotkey(int id, const Hotkey& key) override;
    void unregisterHotkey(int id) override;
    bool isGlobal() const override { return false; }

private:
    // The shortcuts belong to the window and go when it goes, whichever of the two is deleted first
    QPointer<QWidget> host_;
    QHash<int, QPointer<QShortcut>> shortcuts_;
};

} // namespace rp
