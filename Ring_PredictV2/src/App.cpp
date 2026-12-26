#include "App.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QMimeData>
#include <QShortcut>
#include <QStandardPaths>
#include <QUrl>

#include "AppWindow.h"
#include "CaptureFlow.h"
#include "DataModels.h"
#include "GameState.h"
#include "HomePage.h"
#include "HotkeyBackends.h"
#include "MapsPage.h"
#include "OverlayWindow.h"
#include "PoiDetailPage.h"
#include "ScreenshotManager.h"
#include "SettingsManager.h"
#include "SettingsPage.h"
#include "Widgets.h"

namespace rp {

namespace {

// The first local file among what was dragged or copied
QString localFile(const QMimeData* from) {
    if (!from || !from->hasUrls()) return {};
    for (const QUrl& url : from->urls()) if (url.isLocalFile()) return url.toLocalFile();
    return {};
}

bool holdsPicture(const QMimeData* from) { return from && (from->hasImage() || !localFile(from).isEmpty()); }

} // namespace

App::App(const Options& options, QObject* parent) : QObject(parent) {
    settings_ = new SettingsManager(options.settingsFile.isEmpty() ? SettingsManager::defaultFile() : options.settingsFile, this);
    settings_->load();
    const Settings& chosen = settings_->settings();
    overlayEnabled_ = chosen.overlayEnabled;

    store_ = new DataStore(options.dataDir.isEmpty() ? DataStore::defaultDataDir() : options.dataDir, this);
    const bool dataIsGood = store_->load();                         // on a bad file: the built-in data, and a line that says so
    pictures_.setDataDir(store_->dataDir());

    state_ = new GameState(store_->data(), this);
    // The map and ring the Home page opens on. The name is taken however it is capitalized.
    const auto data = store_->data();
    for (size_t i = 0; i < data->maps.size(); i++)
        if (!QString::fromStdString(data->maps[i].name).compare(chosen.initialMap, Qt::CaseInsensitive)) state_->setMap(int(i));
    state_->setStage(chosen.initialRing);

    window_ = new AppWindow(state_, &pictures_);
    window_->setWindowTitle(QStringLiteral("Ring Predictor V2"));
    maps_ = new MapsPage(data, &pictures_);
    detail_ = new PoiDetailPage(data, &pictures_);
    hotkeys_ = new HotkeyManager(options.hotkeyBackend ? options.hotkeyBackend(window_) : makeHotkeyBackend(window_), this);
    hotkeys_->start(Hotkey::parse(chosen.captureHotkey), Hotkey::parse(chosen.overlayHotkey));
    settingsPage_ = new SettingsPage(settings_, hotkeys_, store_);
    window_->setPage(AppWindow::Maps, maps_);
    window_->setPage(AppWindow::Detail, detail_);
    window_->setPage(AppWindow::Settings, settingsPage_);

    overlay_ = new OverlayWindow(state_, settings_);
    shots_ = new ScreenshotManager(data, &pictures_, this);
    flow_ = new CaptureFlow(state_, shots_, window_->home(), overlay_, this);

    chooseScreenshot = [this] {
        const QString from = lastFolder_.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : lastFolder_;
        const QString path = QFileDialog::getOpenFileName(window_, QStringLiteral("Upload Screenshot"), from,
                                                          QStringLiteral("Pictures (*.png *.jpg *.jpeg *.bmp *.webp);;All files (*)"));
        if (!path.isEmpty()) lastFolder_ = QFileInfo(path).absolutePath();
        return path;
    };

    wire();
    refreshHints();
    if (!dataIsGood) reportDataProblem(store_->lastError(), true);
    store_->setWatching(true);                                      // a file saved in an editor is picked up by itself
}

App::~App() {
    delete flow_;                      // gives the confirm card back before the page it sits on goes
    delete hotkeys_;                   // releases the hotkeys while the window they may hang on is still there
    delete overlay_;
    delete window_;                    // with its pages
    delete shots_;                     // waits for a picture that is still being read
}

void App::sayAlreadyRunning() {
    // without the usual icon: it is blue
    QMessageBox(QMessageBox::NoIcon, QStringLiteral("Ring Predictor V2"), QStringLiteral("Ring Predictor is already running."), QMessageBox::Ok).exec();
}

HomePage* App::home() const { return window_->home(); }

void App::show() {
    window_->show();
    if (settings_->settings().overlayEnabled) overlay_->reveal();   // on top of everything, without taking the keyboard
}

void App::wire() {
    // The two hotkeys
    connect(hotkeys_, &HotkeyManager::triggered, this, [this](HotkeyAction action) {
        if (closed_) return;
        if (action == HotkeyAction::Capture) flow_->captureScreen();
        else overlay_->toggle();                                    // does nothing while the overlay is switched off
    });
    connect(hotkeys_, &HotkeyManager::bindingsChanged, this, &App::refreshHints);
    connect(hotkeys_, &HotkeyManager::registrationChanged, this, &App::refreshHints);

    // Reading a picture: one at a time, and the answer is on the Home page
    connect(flow_, &CaptureFlow::busyChanged, this, [this](bool busy) {
        hotkeys_->setBusy(HotkeyAction::Capture, busy);
        window_->setBusy(busy);
    });
    connect(flow_, &CaptureFlow::answered, this, [this] { window_->showPage(AppWindow::Home); });
    connect(window_, &AppWindow::uploadRequested, this, &App::upload);
    window_->setAcceptDrops(true);
    window_->installEventFilter(this);
    connect(new QShortcut(QKeySequence::Paste, window_), &QShortcut::activated, this, &App::paste);

    // Maps, and the page for one location
    connect(maps_, &MapsPage::poiChosen, this, [this](const QString& map, const QString& poi) {
        detail_->showPoi(map, poi);
        window_->showPage(AppWindow::Detail);
    });
    connect(detail_, &PoiDetailPage::backRequested, this, [this] { window_->showPage(AppWindow::Maps); });

    // The data files
    connect(store_, &DataStore::dataChanged, this, &App::applyData);
    connect(store_, &DataStore::loadFailed, this, [this](const QString& problem) { reportDataProblem(problem, false); });
    connect(store_, &DataStore::loaded, this, [this] {
        if (!dataProblem_.isEmpty() && home()->status() == dataProblem_) home()->setStatus(QString());
        dataProblem_.clear();
    });

    // Settings
    connect(settings_, &SettingsManager::changed, this, [this] {
        followOverlaySwitch();
        refreshHints();
    });
    connect(settingsPage_, &SettingsPage::adjustOverlayRequested, overlay_, &OverlayWindow::setAdjusting);
    connect(overlay_, &OverlayWindow::adjustingChanged, settingsPage_, &SettingsPage::setOverlayAdjusting);

    connect(window_, &AppWindow::closing, this, &App::shutDown);
}

// ---- Pictures: the file chooser, the clipboard, a drop

void App::upload() {
    if (flow_->isBusy()) return;
    const QString path = chooseScreenshot ? chooseScreenshot() : QString();
    if (path.isEmpty()) return;
    window_->showPage(AppWindow::Home);
    flow_->readFile(path);
}

bool App::takePicture(const QMimeData* from, const QString& name) {
    if (!from) return false;
    if (from->hasImage()) {
        const QImage picture = qvariant_cast<QImage>(from->imageData());
        if (!picture.isNull()) {
            window_->showPage(AppWindow::Home);
            flow_->readImage(picture, name);
            return true;
        }
    }
    const QString path = localFile(from);
    if (path.isEmpty()) return false;
    window_->showPage(AppWindow::Home);
    flow_->readFile(path);
    return true;
}

void App::paste() {
    if (flow_->isBusy()) return;
    if (takePicture(QGuiApplication::clipboard()->mimeData(), QStringLiteral("THE PASTED PICTURE"))) return;
    window_->showPage(AppWindow::Home);
    home()->setStatus(QStringLiteral("THERE IS NO PICTURE ON THE CLIPBOARD. COPY A SCREENSHOT OF YOUR MAP FIRST."), true);
}

bool App::eventFilter(QObject* watched, QEvent* event) {
    if (watched == window_) {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
            QDragMoveEvent* drag = static_cast<QDragMoveEvent*>(event);
            if (holdsPicture(drag->mimeData()) && !flow_->isBusy()) {
                drag->setDropAction(Qt::CopyAction);
                drag->accept();
            } else {
                drag->ignore();
            }
            return true;
        }
        if (event->type() == QEvent::Drop) {
            QDropEvent* drop = static_cast<QDropEvent*>(event);
            if (!flow_->isBusy() && takePicture(drop->mimeData(), QStringLiteral("THE DROPPED PICTURE"))) {
                drop->setDropAction(Qt::CopyAction);
                drop->accept();
            }
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

// ---- The data files

void App::applyData() {
    const std::shared_ptr<const DataSet> data = store_->data();
    flow_->dismiss();                                               // a reading that waits was made with the old maps
    pictures_.setDataDir(store_->dataDir());
    state_->setData(data);
    maps_->setData(data);
    detail_->setData(data);
    shots_->setData(data);
}

void App::reportDataProblem(const QString& problem, bool atLaunch) {
    dataProblem_ = atLaunch ? QStringLiteral("%1. The built-in data is in use until the file is fixed.").arg(problem)
                            : QStringLiteral("%1. The last good data stays in use.").arg(problem);
    home()->setStatus(dataProblem_, true);
    if (atLaunch) settingsPage_->dataNotice()->say(dataProblem_, true);   // later ones the Settings page hears itself
}

// ---- Settings

void App::followOverlaySwitch() {
    const bool enabled = settings_->settings().overlayEnabled;
    if (enabled == overlayEnabled_) return;
    overlayEnabled_ = enabled;
    if (enabled && !closed_) overlay_->reveal();                    // switched off, the overlay takes itself down
}

QString App::hotkeyHint() const {
    const QString capture = hotkeys_->binding(HotkeyAction::Capture).toString(), overlay = hotkeys_->binding(HotkeyAction::Overlay).toString();
    const bool overlayOn = settings_->settings().overlayEnabled;
    const bool captureWorks = hotkeys_->registrationError(HotkeyAction::Capture).isEmpty();
    const bool overlayWorks = overlayOn && hotkeys_->registrationError(HotkeyAction::Overlay).isEmpty();
    const QString press = hotkeys_->isGlobal() ? QStringLiteral("IN A MATCH, PRESS") : QStringLiteral("WHILE RING PREDICTOR HAS THE KEYBOARD, PRESS");

    QString text;
    if (captureWorks && overlayWorks) text = QStringLiteral("%1 %2 TO READ THE MAP OFF YOUR SCREEN AND %3 TO SHOW OR HIDE THE OVERLAY.").arg(press, capture, overlay);
    else if (captureWorks) text = QStringLiteral("%1 %2 TO READ THE MAP OFF YOUR SCREEN.").arg(press, capture);
    else if (overlayWorks) text = QStringLiteral("%1 %2 TO SHOW OR HIDE THE OVERLAY.").arg(press, overlay);

    QStringList refused;
    if (!captureWorks) refused << capture;
    if (overlayOn && !overlayWorks) refused << overlay;
    if (!refused.isEmpty()) {
        const QString trouble = refused.size() == 2
            ? QStringLiteral("%1 AND %2 COULD NOT BE REGISTERED. PICK OTHER HOTKEYS IN SETTINGS.").arg(refused[0], refused[1])
            : QStringLiteral("%1 COULD NOT BE REGISTERED. PICK ANOTHER HOTKEY IN SETTINGS.").arg(refused[0]);
        text = text.isEmpty() ? trouble : text + QLatin1Char(' ') + trouble;
    }
    return text;
}

void App::refreshHints() {
    home()->setHotkeyHint(hotkeyHint());
    const bool captureWorks = hotkeys_->registrationError(HotkeyAction::Capture).isEmpty();
    overlay_->setIdleText(captureWorks
        ? QStringLiteral("NO RING YET. PRESS %1 WITH THE MAP OPEN, OR TAP THE MAP IN RING PREDICTOR.").arg(hotkeys_->binding(HotkeyAction::Capture).toString())
        : QStringLiteral("NO RING YET. TAP THE MAP IN RING PREDICTOR, OR UPLOAD A SCREENSHOT THERE."));
}

// ---- Closing the main window ends the program

void App::shutDown() {
    if (closed_) return;
    closed_ = true;
    hotkeys_->suspend();                                            // the combinations go back to the system
    overlay_->setAdjusting(false);
    overlay_->hide();
    QCoreApplication::quit();
}

} // namespace rp
