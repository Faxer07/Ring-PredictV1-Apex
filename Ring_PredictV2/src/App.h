// The application put together: the data and settings files, the session, the main window with its pages, the
// overlay, the two hotkeys and the screenshot reader, and how they talk to each other.
#pragma once

#include <functional>
#include <memory>

#include <QObject>
#include <QString>

#include "HotkeyManager.h"
#include "MapPictures.h"

class QMimeData;

namespace rp {

class AppWindow;
class CaptureFlow;
class DataStore;
class GameState;
class HomePage;
class MakeWay;
class MapsPage;
class OverlayWindow;
class PoiDetailPage;
class ScreenshotManager;
class SettingsManager;
class SettingsPage;

class App : public QObject {
    Q_OBJECT
public:
    struct Options {
        QString dataDir;               // empty: the data folder beside the program, or the user's application-data folder
        QString settingsFile;          // empty: config.json in the user's configuration folder
        // What registers the hotkeys with the system. Empty: RegisterHotKey on Windows, shortcuts inside the app
        // elsewhere. The tests put a stand-in here.
        std::function<std::unique_ptr<HotkeyBackend>(QWidget* window)> hotkeyBackend;
    };
    explicit App(const Options& options = Options(), QObject* parent = nullptr);
    ~App() override;

    // What a second copy of the program says instead of starting. Returns when the message has been read.
    static void sayAlreadyRunning();

    // The main window, and the overlay when it is enabled in Settings
    void show();

    AppWindow* window() const { return window_; }
    HomePage* home() const;
    MapsPage* maps() const { return maps_; }
    PoiDetailPage* detail() const { return detail_; }
    SettingsPage* settingsPage() const { return settingsPage_; }
    OverlayWindow* overlay() const { return overlay_; }
    MakeWay* makeWay() const { return makeWay_; }
    GameState* state() const { return state_; }
    SettingsManager* settings() const { return settings_; }
    DataStore* store() const { return store_; }
    HotkeyManager* hotkeys() const { return hotkeys_; }
    ScreenshotManager* shots() const { return shots_; }
    CaptureFlow* flow() const { return flow_; }

    // UPLOAD: which picture to read. Opens a file chooser unless replaced; an empty answer means none.
    std::function<QString()> chooseScreenshot;
    void upload();
    // Reads the picture on the clipboard
    void paste();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;     // pictures dragged onto the main window

private:
    void wire();
    void applyData();
    void reportDataProblem(const QString& problem, bool atLaunch);
    void refreshHints();
    void followOverlaySettings();
    bool takePicture(const QMimeData* from, const QString& name);
    void shutDown();

    SettingsManager* settings_;
    DataStore* store_;
    MapPictures pictures_;
    GameState* state_;
    AppWindow* window_;
    MapsPage* maps_;
    PoiDetailPage* detail_;
    HotkeyManager* hotkeys_;
    SettingsPage* settingsPage_;
    OverlayWindow* overlay_;
    MakeWay* makeWay_;                 // keeps the overlay off the main window
    ScreenshotManager* shots_;
    CaptureFlow* flow_;

    bool overlayEnabled_ = true, closed_ = false;
    int overlayOpacity_ = 0;
    QString dataProblem_;              // what the Home page says about a data file, while it says it
    QString lastFolder_;               // where the last screenshot was picked from
};

} // namespace rp
