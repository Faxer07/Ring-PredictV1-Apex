#include "SettingsPage.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include "DataModels.h"
#include "SettingsManager.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kPageWidth = 760, kLabelColumn = 170;
const QString kPrompt = QStringLiteral("Press a key combination...");

QLabel* note(const QString& text) { return makeLabel(text, 13, false, Tone::Secondary, true); }
Button* smallButton(const QString& text, Button::Style style = Button::Outlined) {
    Button* b = new Button(text, style);
    b->setCompact(true);
    return b;
}
// "a", "a and b", "a, b and c"
QString listed(const QStringList& names) {
    if (names.size() < 2) return names.join(QString());
    return names.mid(0, names.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(" and ") + names.last();
}
QWidget* section(const QString& heading, QVBoxLayout** inside) {
    QWidget* w = new QWidget;
    QVBoxLayout* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(12);
    v->addWidget(makeLabel(heading, 20, true));
    *inside = v;
    return w;
}
bool isModifierKey(int key) {
    return key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_AltGr || key == Qt::Key_Shift || key == Qt::Key_Meta
        || key == Qt::Key_Super_L || key == Qt::Key_Super_R;
}
class Rule : public QWidget {
public:
    Rule() { setFixedHeight(1); }
protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), colors().accentInactive); }
};

} // namespace

// ---- HotkeyField

HotkeyField::HotkeyField(const QString& name, QWidget* parent) : QWidget(parent), name_(name) {
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    describe();
}

QString HotkeyField::text() const { return !recording_ ? combination_ : held_.isEmpty() ? kPrompt : held_ + QStringLiteral("+..."); }

void HotkeyField::setCombination(const QString& combination) {
    combination_ = combination;
    describe();
    update();
}

void HotkeyField::describe() {
    setAccessibleName(name_);
    setAccessibleDescription(recording_ ? QStringLiteral("Waiting for a key combination. Escape keeps %1.").arg(combination_)
                                        : QStringLiteral("%1. Press Enter, then the new combination.").arg(combination_));
}

void HotkeyField::startRecording() {
    if (recording_) return;
    recording_ = true;
    held_.clear();
    setFocus(Qt::OtherFocusReason);
    describe();
    update();
    emit recordingStarted();
}

void HotkeyField::cancelRecording() {
    if (!recording_) return;
    recording_ = false;
    describe();
    update();
    emit recordingEnded();
}

void HotkeyField::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) { QWidget::mousePressEvent(e); return; }
    window()->setAttribute(Qt::WA_KeyboardFocusChange, false);
    if (recording_) cancelRecording(); else startRecording();
}

void HotkeyField::keyPressEvent(QKeyEvent* e) {
    if (!recording_) {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space) { startRecording(); return; }
        QWidget::keyPressEvent(e);
        return;
    }
    if (e->isAutoRepeat()) return;
    const Qt::KeyboardModifiers modifiers = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
    if (e->key() == Qt::Key_Escape && !modifiers) { cancelRecording(); return; }
    if (isModifierKey(e->key())) { showHeld(modifiers); return; }      // a modifier on its own: keep waiting
#ifdef Q_OS_WIN
    // the virtual-key code names the physical key, whatever SHIFT or the keyboard layout make of it
    Hotkey key = e->nativeVirtualKey() ? Hotkey::fromNativeKey(e->nativeVirtualKey(), modifiers) : Hotkey::fromKeyEvent(e->key(), modifiers);
    if (!key.isValid()) key = Hotkey::fromKeyEvent(e->key(), modifiers);
#else
    const Hotkey key = Hotkey::fromKeyEvent(e->key(), modifiers);
#endif
    recording_ = false;
    held_.clear();
    describe();
    update();
    emit recordingEnded();
    emit recorded(key);
}

void HotkeyField::keyReleaseEvent(QKeyEvent* e) {
    if (recording_ && isModifierKey(e->key())) showHeld(e->modifiers());
    QWidget::keyReleaseEvent(e);
}

// The modifiers held so far, shown while the field waits for the key that completes the combination
void HotkeyField::showHeld(Qt::KeyboardModifiers modifiers) {
    QStringList parts;
    if (modifiers & Qt::ControlModifier) parts << QStringLiteral("CTRL");
    if (modifiers & Qt::AltModifier) parts << QStringLiteral("ALT");
    if (modifiers & Qt::ShiftModifier) parts << QStringLiteral("SHIFT");
    if (modifiers & Qt::MetaModifier) parts << QStringLiteral("WIN");
    held_ = parts.join(QLatin1Char('+'));
    update();
}

void HotkeyField::focusOutEvent(QFocusEvent* e) {
    cancelRecording();
    update();
    QWidget::focusOutEvent(e);
}

bool HotkeyField::event(QEvent* e) {
    // while recording, a combination that is also a shortcut somewhere in the app belongs to the field
    if (e->type() == QEvent::ShortcutOverride && recording_) { e->accept(); return true; }
    if (e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave || e->type() == QEvent::FocusIn) update();
    return QWidget::event(e);
}

void HotkeyField::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const QRectF box = QRectF(rect());
    p.fillRect(box, recording_ ? t.raised : t.background);
    if (recording_) {
        p.setPen(QPen(t.accent, 2));
        p.drawRect(box.adjusted(1, 1, -1, -1));
    } else {
        p.setPen(QPen(underMouse() ? t.accent : t.accentInactive, 1));
        p.drawRect(box.adjusted(.5, .5, -.5, -.5));
    }
    const bool prompt = recording_ && held_.isEmpty();
    p.setFont(Theme::font(15, !prompt));
    p.setPen(prompt ? t.textSecondary : t.text);
    p.drawText(box.adjusted(14, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
    if (showsKeyboardFocus(this) && !recording_) paintFocusFrame(p, box);
}

// ---- SettingsPage

SettingsPage::SettingsPage(SettingsManager* settings, HotkeyManager* hotkeys, DataStore* store, QWidget* parent)
    : QWidget(parent), settings_(settings), hotkeys_(hotkeys), store_(store) {
    chooseImportFiles = [this] {
        return QFileDialog::getOpenFileNames(this, QStringLiteral("Import Data"), QString(), QStringLiteral("Data files (*.json);;All files (*)"));
    };
    chooseExportFolder = [this] { return QFileDialog::getExistingDirectory(this, QStringLiteral("Export Data")); };

    QWidget* holder = new QWidget;
    QHBoxLayout* hold = new QHBoxLayout(holder);
    hold->setContentsMargins(24, 24, 24, 32);
    QWidget* column = new QWidget;
    column->setMaximumWidth(kPageWidth);
    hold->addWidget(column, 100);
    hold->addStretch(1);
    QVBoxLayout* down = new QVBoxLayout(column);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(20);
    down->addWidget(makeLabel(QStringLiteral("Settings"), 34, true));
    saveNotice_ = new Notice;
    down->addWidget(saveNotice_);
    down->addWidget(buildHotkeys());
    down->addWidget(new Rule);
    down->addWidget(buildOverlay());
    down->addWidget(new Rule);
    down->addWidget(buildData());
    down->addStretch(1);

    QScrollArea* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidget(holder);
    QVBoxLayout* whole = new QVBoxLayout(this);
    whole->setContentsMargins(0, 0, 0, 0);
    whole->addWidget(scroll);

    connect(hotkeys_, &HotkeyManager::bindingsChanged, this, &SettingsPage::showHotkeys);
    connect(hotkeys_, &HotkeyManager::registrationChanged, this, &SettingsPage::showHotkeys);
    connect(settings_, &SettingsManager::changed, this, &SettingsPage::showOverlay);
    connect(settings_, &SettingsManager::changed, this, [this] {      // every change is saved at once, or was meant to be
        const QString trouble = settings_->saveError();
        saveNotice_->say(trouble.isEmpty() ? QString() : trouble + QStringLiteral(". They stay as you set them until you close Ring Predictor."), true);
    });
    connect(store_, &DataStore::loadFailed, this, [this](const QString& message) {
        dataNotice_->say(message + QStringLiteral(". The last good data stays in use."), true);
    });
    connect(store_, &DataStore::loaded, this, [this] { if (dataNotice_->isProblem()) dataNotice_->say(QString()); });
    showHotkeys();
    showOverlay();
}

// A field that still waits for its keys stops now, while the page that hears about it is whole
SettingsPage::~SettingsPage() {
    for (HotkeyField* field : {capture_, overlay_}) field->cancelRecording();
}

void SettingsPage::showEvent(QShowEvent* e) {
    if (!e->spontaneous()) forgetRefusal();                          // opened anew, not brought back from the taskbar
    QWidget::showEvent(e);
}

// ---- Hotkeys

QWidget* SettingsPage::buildHotkeys() {
    QVBoxLayout* v = nullptr;
    QWidget* w = section(QStringLiteral("Hotkeys"), &v);
    QGridLayout* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(4);
    grid->setColumnMinimumWidth(0, kLabelColumn);
    grid->setColumnStretch(2, 1);
    const struct { HotkeyAction action; const char* label; const char* does; HotkeyField** field; } rows[] = {
        {HotkeyAction::Capture, "Capture Hotkey:", "Reads the map off your screen while you play.", &capture_},
        {HotkeyAction::Overlay, "Overlay Hotkey:", "Shows or hides the overlay.", &overlay_},
    };
    int row = 0;
    for (const auto& r : rows) {
        QLabel* label = makeLabel(QString::fromLatin1(r.label), 15);
        *r.field = new HotkeyField(HotkeyManager::labelFor(r.action));
        label->setBuddy(*r.field);
        grid->addWidget(label, row, 0, Qt::AlignVCenter);
        grid->addWidget(*r.field, row, 1);
        grid->addWidget(note(QString::fromLatin1(r.does)), row + 1, 1, 1, 2);
        grid->setRowMinimumHeight(row + 2, 8);
        wire(*r.field, r.action);
        row += 3;
    }
    v->addLayout(grid);
    hotkeyNotice_ = new Notice;
    v->addWidget(hotkeyNotice_);
    Button* reset = smallButton(QStringLiteral("Reset to Defaults"));
    v->addWidget(reset, 0, Qt::AlignLeft);
    v->addWidget(note(QStringLiteral("Click a field, then press the new combination. Esc keeps the old one. The defaults are ALT+Z and ALT+Y.")));
    if (!hotkeys_->isGlobal())
        v->addWidget(note(QStringLiteral("On this system the hotkeys only work while Ring Predictor has the keyboard. On Windows they also work while the game has it.")));
    connect(reset, &Button::clicked, this, [this] {
        refused_.clear();
        hotkeys_->resetToDefaults();
        settings_->setHotkeys(hotkeys_->binding(HotkeyAction::Capture).toString(), hotkeys_->binding(HotkeyAction::Overlay).toString());
        showHotkeys();
    });
    return w;
}

void SettingsPage::wire(HotkeyField* field, HotkeyAction action) {
    // While a field waits, both hotkeys are let go so that their keys reach it. The manager itself is the receiver:
    // when the app closes it goes before the page does, and nobody may call it after that.
    connect(field, &HotkeyField::recordingStarted, hotkeys_, &HotkeyManager::suspend);
    connect(field, &HotkeyField::recordingEnded, hotkeys_, &HotkeyManager::resume);
    connect(field, &HotkeyField::recordingStarted, this, &SettingsPage::forgetRefusal);
    connect(field, &HotkeyField::recorded, this, [this, action](const Hotkey& key) {
        refused_ = hotkeys_->rebind(action, key);
        if (refused_.isEmpty())
            settings_->setHotkeys(hotkeys_->binding(HotkeyAction::Capture).toString(), hotkeys_->binding(HotkeyAction::Overlay).toString());
        showHotkeys();
    });
}

void SettingsPage::forgetRefusal() {
    refused_.clear();
    showHotkeys();
}

void SettingsPage::showHotkeys() {
    capture_->setCombination(hotkeys_->binding(HotkeyAction::Capture).toString());
    overlay_->setCombination(hotkeys_->binding(HotkeyAction::Overlay).toString());
    QStringList wrong;
    if (!refused_.isEmpty()) wrong << refused_;
    else for (HotkeyAction a : {HotkeyAction::Capture, HotkeyAction::Overlay}) if (!hotkeys_->registrationError(a).isEmpty()) wrong << hotkeys_->registrationError(a);
    hotkeyNotice_->say(wrong.join(QLatin1Char(' ')), true);
}

// ---- Overlay

QWidget* SettingsPage::buildOverlay() {
    QVBoxLayout* v = nullptr;
    QWidget* w = section(QStringLiteral("Overlay"), &v);
    enabled_ = new CheckBox(QStringLiteral("Enable Overlay"));
    v->addWidget(enabled_, 0, Qt::AlignLeft);

    QHBoxLayout* row = new QHBoxLayout;
    row->setSpacing(16);
    QLabel* label = makeLabel(QStringLiteral("Overlay Opacity"), 15);
    label->setMinimumWidth(kLabelColumn);
    opacity_ = new Slider;
    opacity_->setRange(0, 100);
    opacity_->setAccessibleName(QStringLiteral("Overlay Opacity, percent"));
    label->setBuddy(opacity_);
    percent_ = makeLabel(QStringLiteral("100%"), 15, true);
    percent_->setMinimumWidth(percent_->sizeHint().width());
    row->addWidget(label);
    row->addWidget(opacity_);
    row->addWidget(percent_);
    row->addStretch(1);
    v->addLayout(row);
    faint_ = note(QStringLiteral("At 10% or less the overlay is hard to see. At 0% it cannot be seen at all."));
    v->addWidget(faint_);

    move_ = smallButton(QStringLiteral("Move or Resize Overlay"));
    v->addWidget(move_, 0, Qt::AlignLeft);
    v->addWidget(note(QStringLiteral("The overlay stays on top of the game and lets every click and key through, so it never takes the mouse or the keyboard from the game. "
                                     "To move it or change its size, use the button above, drag the overlay or its corner, then press Done on it. "
                                     "The game has to run in Borderless or Windowed mode: nothing can be drawn over exclusive full screen.")));

    connect(enabled_, &CheckBox::toggled, this, [this](bool on) { settings_->setOverlayEnabled(on); showOverlay(); });
    connect(opacity_, &Slider::valueChanged, this, [this](int value) { settings_->setOverlayOpacity(value); showOverlay(); });
    connect(move_, &Button::clicked, this, [this] { emit adjustOverlayRequested(!adjusting_); });
    return w;
}

void SettingsPage::showOverlay() {
    const Settings& s = settings_->settings();
    if (enabled_->isChecked() != s.overlayEnabled) enabled_->setChecked(s.overlayEnabled);
    if (opacity_->value() != s.overlayOpacity) opacity_->setValue(s.overlayOpacity);
    percent_->setText(QStringLiteral("%1%").arg(s.overlayOpacity));
    faint_->setVisible(s.overlayOpacity <= 10);
    move_->setEnabled(s.overlayEnabled);
    move_->setText(adjusting_ ? QStringLiteral("Done Moving Overlay") : QStringLiteral("Move or Resize Overlay"));
}

void SettingsPage::setOverlayAdjusting(bool on) {
    adjusting_ = on;
    showOverlay();
}

// ---- Data

QWidget* SettingsPage::buildData() {
    QVBoxLayout* v = nullptr;
    QWidget* w = section(QStringLiteral("Data"), &v);
    QWidget* buttons = new QWidget;
    FlowLayout* flow = new FlowLayout(buttons, 12, 8);
    Button* import = smallButton(QStringLiteral("Import Data..."));
    Button* exportTo = smallButton(QStringLiteral("Export Data..."));
    Button* reset = smallButton(QStringLiteral("Reset Data to Defaults"));
    Button* open = smallButton(QStringLiteral("Open Data Folder"));
    for (Button* b : {import, exportTo, reset, open}) flow->addWidget(b);
    v->addWidget(buttons);

    confirm_ = new QWidget;
    QVBoxLayout* ask = new QVBoxLayout(confirm_);
    ask->setContentsMargins(0, 0, 0, 0);
    ask->setSpacing(10);
    ask->addWidget(makeLabel(QStringLiteral("This replaces maps.json, zoneStats.json and recordedGames.json with the built-in data, and your edits to them are lost."), 15, false, Tone::Primary, true));
    QHBoxLayout* answer = new QHBoxLayout;
    answer->setSpacing(12);
    Button* yes = smallButton(QStringLiteral("Yes, Reset"), Button::Filled);
    Button* no = smallButton(QStringLiteral("Keep My Data"));
    answer->addWidget(yes);
    answer->addWidget(no);
    answer->addStretch(1);
    ask->addLayout(answer);
    confirm_->hide();
    v->addWidget(confirm_);

    dataNotice_ = new Notice;
    v->addWidget(dataNotice_);
    QLabel* where = note(QStringLiteral("Data folder: %1\nSettings file: %2").arg(QDir::toNativeSeparators(store_->dataDir()), QDir::toNativeSeparators(settings_->file())));
    where->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(where);
    v->addWidget(note(QStringLiteral("maps.json, zoneStats.json and recordedGames.json are plain text. Save an edit and the app reloads the file; "
                                     "README.md in the data folder explains every field and where real numbers go in place of placeholders.")));

    connect(import, &Button::clicked, this, &SettingsPage::importData);
    connect(exportTo, &Button::clicked, this, &SettingsPage::exportData);
    connect(reset, &Button::clicked, this, [this] { confirm_->show(); });
    connect(no, &Button::clicked, this, [this] { confirm_->hide(); });
    connect(yes, &Button::clicked, this, &SettingsPage::resetData);
    connect(open, &Button::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(store_->dataDir())); });
    return w;
}

void SettingsPage::importData() {
    confirm_->hide();
    const QStringList files = chooseImportFiles ? chooseImportFiles() : QStringList();
    if (files.isEmpty()) return;
    if (!store_->importFiles(files)) {
        dataNotice_->say(QStringLiteral("Nothing was imported. %1.").arg(store_->lastError()), true);
        return;
    }
    QStringList names;
    for (const QString& file : files) names << QFileInfo(file).fileName();
    dataNotice_->say(QStringLiteral("Imported %1. The app is using the new data.").arg(listed(names)));
}

void SettingsPage::exportData() {
    confirm_->hide();
    const QString folder = chooseExportFolder ? chooseExportFolder() : QString();
    if (folder.isEmpty()) return;
    if (!store_->exportTo(folder)) {
        dataNotice_->say(QStringLiteral("Nothing was exported. %1.").arg(store_->lastError()), true);
        return;
    }
    dataNotice_->say(QStringLiteral("Exported %1 to %2.").arg(listed(DataStore::fileNames()), QDir::toNativeSeparators(folder)));
}

void SettingsPage::resetData() {
    confirm_->hide();
    if (!store_->resetToDefaults()) {
        dataNotice_->say(QStringLiteral("The data could not be reset. %1.").arg(store_->lastError()), true);
        return;
    }
    dataNotice_->say(QStringLiteral("The built-in data is back in use."));
}

} // namespace rp
