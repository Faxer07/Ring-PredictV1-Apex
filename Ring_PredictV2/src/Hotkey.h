// A key combination such as ALT+Z: how it is written, which keys it may use, and the codes Windows and Qt know it by.
#pragma once

#include <QString>
#include <Qt>

namespace rp {

struct Hotkey {
    bool ctrl = false, alt = false, shift = false, win = false;
    QString key;                       // "Z", "7", "F5", "PAGEUP", ... Empty when this is not a usable combination.

    bool isValid() const { return !key.isEmpty(); }
    bool isFunctionKey() const;        // F1 to F24
    QString toString() const;          // always written CTRL+ALT+SHIFT+WIN+KEY, upper case: "ALT+Z"

    // Reads "ALT+Z", "ctrl + shift + f5", "Control+PageUp". Anything else gives an invalid Hotkey.
    static Hotkey parse(const QString& text);
    // From a key press as Qt reports it. A modifier pressed on its own gives an invalid Hotkey.
    static Hotkey fromKeyEvent(int qtKey, Qt::KeyboardModifiers modifiers);
    // From a Windows virtual-key code, which does not change with SHIFT or the keyboard layout
    static Hotkey fromNativeKey(unsigned virtualKey, Qt::KeyboardModifiers modifiers);

    unsigned nativeModifiers() const;  // Windows MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN
    unsigned nativeKey() const;        // Windows virtual-key code, 0 when invalid
    int qtKey() const;                 // Qt::Key, 0 when invalid
    Qt::KeyboardModifiers qtModifiers() const;

    bool operator==(const Hotkey&) const = default;
};

// Why this combination may not be used, or an empty string when it may. `other` is the combination the other
// action already has and `otherLabel` is what Settings calls it ("Overlay Hotkey").
QString validateHotkey(const Hotkey& candidate, const Hotkey& other, const QString& otherLabel);

} // namespace rp
