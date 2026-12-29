// The Settings page: the two hotkeys (click a field, press the new combination), the overlay's options, and the
// data files (import, export, reset). Everything is saved to config.json the moment it changes.
#pragma once

#include <functional>

#include <QStringList>
#include <QWidget>

#include "HotkeyManager.h"

class QLabel;

namespace rp {

class Button;
class CheckBox;
class DataStore;
class Notice;
class SettingsManager;
class Slider;

// Shows a key combination. Clicked, or with Enter, it waits for the next combination and reports it.
class HotkeyField : public QWidget {
    Q_OBJECT
public:
    explicit HotkeyField(const QString& name, QWidget* parent = nullptr);      // name: what it sets, "Capture Hotkey"

    QString text() const;              // what the field shows: "ALT+Z", or a prompt while it records
    void setCombination(const QString& combination);
    bool isRecording() const { return recording_; }
    void startRecording();
    void cancelRecording();            // the old combination stays

    QSize sizeHint() const override { return {280, 44}; }
    QSize minimumSizeHint() const override { return {200, 44}; }

signals:
    void recordingStarted();
    void recordingEnded();
    void recorded(const rp::Hotkey& key);      // after recordingEnded; the key may be one that cannot be used

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
    bool event(QEvent*) override;

private:
    void describe();
    void showHeld(Qt::KeyboardModifiers modifiers);
    QString name_, combination_, held_;
    bool recording_ = false;
};

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    SettingsPage(SettingsManager* settings, HotkeyManager* hotkeys, DataStore* store, QWidget* parent = nullptr);
    ~SettingsPage() override;

    HotkeyField* field(HotkeyAction action) const { return action == HotkeyAction::Capture ? capture_ : overlay_; }
    Notice* saveNotice() const { return saveNotice_; }
    Notice* hotkeyNotice() const { return hotkeyNotice_; }
    Notice* dataNotice() const { return dataNotice_; }
    // The overlay is being moved or resized (or no longer is): the button offers the opposite
    void setOverlayAdjusting(bool on);

    // Which files to import and where to export to. They open file dialogs unless replaced.
    std::function<QStringList()> chooseImportFiles;
    std::function<QString()> chooseExportFolder;

signals:
    void adjustOverlayRequested(bool on);

protected:
    void showEvent(QShowEvent*) override;

private:
    QWidget* buildHotkeys();
    QWidget* buildOverlay();
    QWidget* buildData();
    void wire(HotkeyField* field, HotkeyAction action);
    void forgetRefusal();
    void showHotkeys();
    void showOverlay();
    void importData();
    void exportData();
    void resetData();

    SettingsManager* settings_;
    HotkeyManager* hotkeys_;
    DataStore* store_;

    HotkeyField *capture_ = nullptr, *overlay_ = nullptr;
    Notice *saveNotice_ = nullptr, *hotkeyNotice_ = nullptr, *dataNotice_ = nullptr;
    QString refused_;                  // why the last combination was not taken, until the next one is tried
    CheckBox* enabled_ = nullptr;
    Slider* opacity_ = nullptr;
    QLabel *percent_ = nullptr, *faint_ = nullptr;
    Button* move_ = nullptr;
    bool adjusting_ = false;
    QWidget* confirm_ = nullptr;
};

} // namespace rp
