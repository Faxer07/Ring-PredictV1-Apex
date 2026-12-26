#include "Hotkey.h"

#include <QHash>
#include <QStringList>

#include <vector>

namespace rp {
namespace {

struct KeyName {
    QString name;
    unsigned vk;   // Windows virtual-key code
    int qt;        // Qt::Key
};

// Every key a hotkey may end in
const std::vector<KeyName>& keys() {
    static const std::vector<KeyName> table = [] {
        std::vector<KeyName> t;
        for (int i = 0; i < 26; ++i) t.push_back({QString(QChar('A' + i)), unsigned(0x41 + i), Qt::Key_A + i});
        for (int i = 0; i < 10; ++i) t.push_back({QString(QChar('0' + i)), unsigned(0x30 + i), Qt::Key_0 + i});
        for (int i = 1; i <= 24; ++i) t.push_back({QString("F%1").arg(i), unsigned(0x70 + i - 1), Qt::Key_F1 + i - 1});
        for (int i = 0; i < 10; ++i) t.push_back({QString("NUM%1").arg(i), unsigned(0x60 + i), Qt::Key_0 + i});   // number pad
        const KeyName named[] = {
            {"BACKSPACE", 0x08, Qt::Key_Backspace}, {"TAB", 0x09, Qt::Key_Tab}, {"ENTER", 0x0D, Qt::Key_Return},
            {"PAUSE", 0x13, Qt::Key_Pause}, {"ESC", 0x1B, Qt::Key_Escape}, {"SPACE", 0x20, Qt::Key_Space},
            {"PAGEUP", 0x21, Qt::Key_PageUp}, {"PAGEDOWN", 0x22, Qt::Key_PageDown}, {"END", 0x23, Qt::Key_End},
            {"HOME", 0x24, Qt::Key_Home}, {"LEFT", 0x25, Qt::Key_Left}, {"UP", 0x26, Qt::Key_Up},
            {"RIGHT", 0x27, Qt::Key_Right}, {"DOWN", 0x28, Qt::Key_Down}, {"PRINTSCREEN", 0x2C, Qt::Key_Print},
            {"INSERT", 0x2D, Qt::Key_Insert}, {"DELETE", 0x2E, Qt::Key_Delete},
            {";", 0xBA, Qt::Key_Semicolon}, {"=", 0xBB, Qt::Key_Equal}, {",", 0xBC, Qt::Key_Comma},
            {"-", 0xBD, Qt::Key_Minus}, {".", 0xBE, Qt::Key_Period}, {"/", 0xBF, Qt::Key_Slash},
            {"`", 0xC0, Qt::Key_QuoteLeft}, {"[", 0xDB, Qt::Key_BracketLeft}, {"\\", 0xDC, Qt::Key_Backslash},
            {"]", 0xDD, Qt::Key_BracketRight}, {"'", 0xDE, Qt::Key_Apostrophe},
        };
        for (const KeyName& k : named) t.push_back(k);
        return t;
    }();
    return table;
}

const KeyName* byName(const QString& name) {
    for (const KeyName& k : keys()) if (k.name == name) return &k;
    return nullptr;
}

// Other spellings people type in config.json
QString canonicalKey(const QString& word) {
    static const QHash<QString, QString> alias{
        {"ESCAPE", "ESC"}, {"RETURN", "ENTER"}, {"DEL", "DELETE"}, {"INS", "INSERT"}, {"PGUP", "PAGEUP"},
        {"PGDN", "PAGEDOWN"}, {"PGDOWN", "PAGEDOWN"}, {"SPACEBAR", "SPACE"}, {"PRTSC", "PRINTSCREEN"},
        {"PRINT", "PRINTSCREEN"}, {"BKSP", "BACKSPACE"}};
    return alias.value(word, word);
}

// With SHIFT held, Qt reports the shifted character of a US keyboard; the hotkey is the key itself
int unshifted(int qtKey) {
    static const QHash<int, int> base{
        {Qt::Key_Exclam, Qt::Key_1}, {Qt::Key_At, Qt::Key_2}, {Qt::Key_NumberSign, Qt::Key_3}, {Qt::Key_Dollar, Qt::Key_4},
        {Qt::Key_Percent, Qt::Key_5}, {Qt::Key_AsciiCircum, Qt::Key_6}, {Qt::Key_Ampersand, Qt::Key_7},
        {Qt::Key_Asterisk, Qt::Key_8}, {Qt::Key_ParenLeft, Qt::Key_9}, {Qt::Key_ParenRight, Qt::Key_0},
        {Qt::Key_Underscore, Qt::Key_Minus}, {Qt::Key_Plus, Qt::Key_Equal}, {Qt::Key_BraceLeft, Qt::Key_BracketLeft},
        {Qt::Key_BraceRight, Qt::Key_BracketRight}, {Qt::Key_Bar, Qt::Key_Backslash}, {Qt::Key_Colon, Qt::Key_Semicolon},
        {Qt::Key_QuoteDbl, Qt::Key_Apostrophe}, {Qt::Key_Less, Qt::Key_Comma}, {Qt::Key_Greater, Qt::Key_Period},
        {Qt::Key_Question, Qt::Key_Slash}, {Qt::Key_AsciiTilde, Qt::Key_QuoteLeft}, {Qt::Key_Enter, Qt::Key_Return},
        {Qt::Key_Backtab, Qt::Key_Tab}, {Qt::Key_SysReq, Qt::Key_Print}};
    return base.value(qtKey, qtKey);
}

Hotkey withModifiers(const QString& key, Qt::KeyboardModifiers m) {
    Hotkey h;
    h.ctrl = m.testFlag(Qt::ControlModifier);
    h.alt = m.testFlag(Qt::AltModifier);
    h.shift = m.testFlag(Qt::ShiftModifier);
    h.win = m.testFlag(Qt::MetaModifier);
    h.key = key;
    return h;
}

// Combinations Windows, or nearly every program on it, already gives a meaning
const QStringList& reserved() {
    static const QStringList list{
        "ALT+TAB", "ALT+SHIFT+TAB", "CTRL+ALT+TAB", "ALT+F4", "ALT+ESC", "ALT+SHIFT+ESC", "ALT+SPACE", "ALT+ENTER",
        "ALT+PRINTSCREEN", "CTRL+ESC", "CTRL+SHIFT+ESC", "CTRL+ALT+DELETE", "CTRL+F4",
        "CTRL+A", "CTRL+C", "CTRL+F", "CTRL+N", "CTRL+O", "CTRL+P", "CTRL+S", "CTRL+V", "CTRL+W", "CTRL+X", "CTRL+Y", "CTRL+Z",
        "F1", "F10", "F11", "F12"};
    return list;
}

} // namespace

bool Hotkey::isFunctionKey() const {
    if (key.size() < 2 || key[0] != 'F') return false;
    bool number = false;
    const int n = key.mid(1).toInt(&number);
    return number && n >= 1 && n <= 24;
}

QString Hotkey::toString() const {
    if (!isValid()) return {};
    QStringList parts;
    if (ctrl) parts << "CTRL";
    if (alt) parts << "ALT";
    if (shift) parts << "SHIFT";
    if (win) parts << "WIN";
    parts << key;
    return parts.join('+');
}

Hotkey Hotkey::parse(const QString& text) {
    QStringList parts = text.split('+');
    for (QString& p : parts) p = p.trimmed().toUpper();
    if (parts.isEmpty()) return {};
    const QString last = canonicalKey(parts.takeLast());
    Hotkey h;
    for (const QString& m : parts) {
        if (m == "CTRL" || m == "CONTROL") h.ctrl = true;
        else if (m == "ALT") h.alt = true;
        else if (m == "SHIFT") h.shift = true;
        else if (m == "WIN" || m == "WINDOWS" || m == "META" || m == "SUPER") h.win = true;
        else return {};
    }
    if (!byName(last)) return {};
    h.key = last;
    return h;
}

Hotkey Hotkey::fromKeyEvent(int qtKey, Qt::KeyboardModifiers modifiers) {
    const int k = unshifted(qtKey);
    if (modifiers.testFlag(Qt::KeypadModifier) && k >= Qt::Key_0 && k <= Qt::Key_9)
        return withModifiers(QString("NUM%1").arg(k - Qt::Key_0), modifiers);
    for (const KeyName& entry : keys())
        if (entry.qt == k && !entry.name.startsWith("NUM")) return withModifiers(entry.name, modifiers);
    return {};
}

Hotkey Hotkey::fromNativeKey(unsigned virtualKey, Qt::KeyboardModifiers modifiers) {
    for (const KeyName& entry : keys())
        if (entry.vk == virtualKey) return withModifiers(entry.name, modifiers);
    return {};
}

unsigned Hotkey::nativeModifiers() const {
    return (alt ? 0x0001u : 0u) | (ctrl ? 0x0002u : 0u) | (shift ? 0x0004u : 0u) | (win ? 0x0008u : 0u);
}

unsigned Hotkey::nativeKey() const {
    const KeyName* k = byName(key);
    return k ? k->vk : 0u;
}

int Hotkey::qtKey() const {
    const KeyName* k = byName(key);
    return k ? k->qt : 0;
}

Qt::KeyboardModifiers Hotkey::qtModifiers() const {
    Qt::KeyboardModifiers m;
    if (ctrl) m |= Qt::ControlModifier;
    if (alt) m |= Qt::AltModifier;
    if (shift) m |= Qt::ShiftModifier;
    if (win) m |= Qt::MetaModifier;
    if (key.startsWith("NUM")) m |= Qt::KeypadModifier;
    return m;
}

QString validateHotkey(const Hotkey& candidate, const Hotkey& other, const QString& otherLabel) {
    if (!candidate.isValid()) return "That is not a key combination. Press a key together with CTRL or ALT.";
    const QString name = candidate.toString();
    if (candidate.win) return "Combinations with the Windows key belong to Windows. Choose one without it.";
    if (other.isValid() && candidate == other)
        return QString("%1 is already the %2. Choose a different combination.").arg(name, otherLabel);
    if (reserved().contains(name)) return QString("%1 is a Windows shortcut. Choose a different combination.").arg(name);
    if (!candidate.ctrl && !candidate.alt && !candidate.isFunctionKey())
        return QString("%1 would fire during normal typing. Add CTRL or ALT, or use a function key.").arg(name);
    return {};
}

} // namespace rp
