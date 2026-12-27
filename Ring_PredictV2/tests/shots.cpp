// Paints the app's screens into PNG files, for looking at them without a display:
//     QT_QPA_PLATFORM=offscreen rp_shots <folder> [map] [home] [window] [maps] [poi] [settings] [app] [cards] [overlay]
#include <tuple>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QAbstractButton>
#include <QTemporaryDir>

#include "App.h"
#include "AppWindow.h"
#include "MapsPage.h"
#include "PoiDetailPage.h"
#include "CaptureFlow.h"
#include "ScreenshotManager.h"
#include "ShotKit.h"
#include "OverlayWindow.h"
#include "SettingsManager.h"
#include "SettingsPage.h"
#include "DataModels.h"
#include "HotkeyManager.h"
#include "GameState.h"
#include "HomePage.h"
#include "MapPictures.h"
#include "MapRenderer.h"
#include "Theme.h"
#include "Widgets.h"

using namespace rp;

static std::string readText(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().toStdString() : std::string();
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    Theme::install(app);
    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("shots");
    QDir().mkpath(out);
    const QStringList asked = app.arguments().mid(2);                  // nothing named: everything
    const auto wanted = [&](const char* part) { return asked.isEmpty() || asked.contains(QLatin1String(part)); };
    const auto data = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));

    MapPictures pictures;
    if (wanted("map")) {
        GameState state(data);
        MapRenderer map(&state, &pictures);
        map.setAnimated(false);
        map.resize(700, 700);
        map.show();
        app.processEvents();
        map.grab().save(out + "/map-example.png");
        state.placeRing(2, 1534.6, 947.1);
        map.setZoomedIn(false);
        map.grab().save(out + "/map-ring2.png");
        map.setZoomedIn(true);
        map.grab().save(out + "/map-ring2-close.png");
        state.setStage(3);
        state.placeRing(3, 1600, 1000);
        map.setZoomedIn(true);
        map.grab().save(out + "/map-ring3-close.png");
        for (int i = 1; i < 5; i++) {
            state.setMap(i);
            map.grab().save(out + QString("/map-%1.png").arg(i));
        }
    }

    // the Home page, wide and narrow
    if (wanted("home")) for (const QSize size : {QSize(1440, 860), QSize(1280, 720), QSize(1920, 1010), QSize(760, 2300)}) {
        GameState session(data);
        HomePage page(&session, &pictures);
        page.map()->setAnimated(false);
        page.setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
        page.resize(size);
        page.show();
        app.processEvents();
        const QString name = out + QString("/home-%1x%2").arg(size.width()).arg(size.height());
        page.grab().save(name + "-start.png");
        session.placeRing(2, 1534.6, 947.1);
        app.processEvents();
        page.grab().save(name + "-ring2.png");
        if (size.width() != 1440) continue;
        const MapInfo& m = *session.map();
        session.setStage(3);
        session.placeRing(3, 1534.6 + 345 + m.ringRadii[1] - m.ringRadii[2], 947.1);
        app.processEvents();
        page.grab().save(name + "-clash.png");
        session.placeRing(3, 1580, 990);
        page.map()->setZoomedIn(true);
        page.setStatus(QString::fromUtf8("No map detected \u2014 open the map and try again."), true);
        app.processEvents();
        page.grab().save(name + "-ring3.png");
    }
    // the whole window
    if (wanted("window")) {
        GameState session(data);
        AppWindow window(&session, &pictures);
        window.home()->map()->setAnimated(false);
        window.home()->setHotkeyHints("In a match", {{"ALT+Z", "Read the map off your screen"}, {"ALT+Y", "Show or hide the overlay"}});
        window.resize(1360, 860);
        window.show();
        app.processEvents();
        session.placeRing(2, 1534.6, 947.1);
        app.processEvents();
        window.grab().save(out + "/window-home.png");
    }
    // the Maps page and a location's page
    if (wanted("maps")) {
        MapsPage maps(data, &pictures);
        maps.resize(1360, 804);
        maps.show();
        app.processEvents();
        maps.grab().save(out + "/maps-closed.png");
        maps.card("E-DISTRICT")->setExpanded(true);
        app.processEvents();
        maps.grab().save(out + "/maps-open.png");
        maps.resize(760, 1500);
        app.processEvents();
        maps.grab().save(out + "/maps-narrow.png");
    }
    if (wanted("poi")) for (const auto& [mapName, poiName, tag] : {std::tuple{"E-DISTRICT", "Vibe Isle", "vibe"}, std::tuple{"E-DISTRICT", "Energy Bank", "bank"}, std::tuple{"STORM POINT", "", "storm"}}) {
        PoiDetailPage page(data, &pictures);
        page.map()->setAnimated(false);
        page.resize(1360, 804);
        const MapInfo& m = data->maps[size_t(data->mapIndex(mapName))];
        page.showPoi(mapName, *poiName ? QString(poiName) : QString::fromStdString(m.pois[3].name));
        page.show();
        app.processEvents();
        page.grab().save(out + QString("/poi-%1-wide.png").arg(tag));
        page.resize(760, 2700);
        app.processEvents();
        page.grab().save(out + QString("/poi-%1-narrow.png").arg(tag));
        page.resize(1360, 2000);
        app.processEvents();
        page.grab().save(out + QString("/poi-%1-tall.png").arg(tag));
    }
    // the Settings page: as it opens, while a field records, and with an error and the reset question showing
    if (wanted("settings")) {
        struct NoSystem : HotkeyBackend {
            bool registerHotkey(int, const Hotkey& key) override { return key.toString() != "ALT+Y"; }
            void unregisterHotkey(int) override {}
            bool isGlobal() const override { return true; }
        };
        QTemporaryDir dir;
        SettingsManager settings(dir.filePath("config.json"));
        settings.load();
        HotkeyManager hotkeys(std::make_unique<NoSystem>());
        hotkeys.start(Hotkey::parse("ALT+Z"), Hotkey::parse("ALT+O"));
        DataStore store(dir.filePath("data"));
        store.load();
        SettingsPage page(&settings, &hotkeys, &store);
        page.resize(1360, 804);
        page.show();
        app.processEvents();
        page.grab().save(out + "/settings.png");
        page.field(HotkeyAction::Capture)->startRecording();
        app.processEvents();
        page.grab().save(out + "/settings-recording.png");
        page.field(HotkeyAction::Capture)->cancelRecording();
        emit page.field(HotkeyAction::Overlay)->recorded(Hotkey::parse("ALT+Y"));
        for (QAbstractButton* b : page.findChildren<QAbstractButton*>()) if (b->text() == "Reset Data to Defaults") b->click();
        settings.setOverlayOpacity(5);
        app.processEvents();
        page.grab().save(out + "/settings-error.png");
        page.resize(760, 1000);
        app.processEvents();
        page.grab().save(out + "/settings-narrow.png");
    }
    // the whole application, as it comes up, page by page
    if (wanted("app")) {
        QTemporaryDir fresh;
        App::Options options;
        options.dataDir = fresh.filePath("data");
        options.settingsFile = fresh.filePath("config.json");
        App whole(options);
        whole.home()->map()->setAnimated(false);
        whole.window()->resize(1360, 860);
        whole.show();
        app.processEvents();
        whole.window()->grab().save(out + "/app-home.png");
        whole.window()->showPage(AppWindow::Maps);
        whole.maps()->card("E-DISTRICT")->setExpanded(true);
        app.processEvents();
        whole.window()->grab().save(out + "/app-maps.png");
        emit whole.maps()->poiChosen("E-DISTRICT", "Energy Bank");
        app.processEvents();
        whole.window()->grab().save(out + "/app-detail.png");
        whole.window()->showPage(AppWindow::Settings);
        app.processEvents();
        whole.window()->grab().save(out + "/app-settings.png");
        whole.overlay()->grab().save(out + "/app-overlay.png");
    }

    // the Home page with a reading waiting to be confirmed, and after captures without a map: one screen, three, and one
    // that came out black
    if (wanted("cards")) {
        shotkit::Kit kit;
        QImage black(1920, 1080, QImage::Format_RGB32);
        black.fill(Qt::black);
        const QList<std::pair<QString, QList<QImage>>> captures = {
            {"confirm", {kit.screen("E-DISTRICT", 1, .50, .52, 2, .53, .49)}},
            {"miss", {kit.desktop()}},
            {"miss3", {kit.desktop(), kit.desktop(5, 720), kit.desktop(3)}},
            {"black", {black}},
        };
        for (const QSize size : {QSize(1440, 860), QSize(1060, 800), QSize(760, 1500)}) for (const auto& [name, screens] : captures) {
            GameState session(data);
            HomePage page(&session, &pictures);
            page.map()->setAnimated(false);
            ScreenshotManager shots(data, &pictures);
            shots.moreLooks = {};
            CaptureFlow flow(&session, &shots, &page, nullptr);
            page.resize(size);
            page.show();
            app.processEvents();
            shots.grabScreens = [&, screens = screens](const QList<QRect>&) { return screens; };
            flow.captureScreen();
            while (shots.isBusy()) app.processEvents(QEventLoop::AllEvents, 50);
            app.processEvents();
            page.grab().save(out + QString("/home-%1-%2.png").arg(name).arg(size.width()));
        }
    }
    // the overlay in each of its states, pasted onto one sheet over a bright and a dark backdrop
    if (wanted("overlay")) {
        QTemporaryDir dir;
        SettingsManager settings(dir.filePath("config.json"));
        settings.load();
        GameState session(data);
        OverlayWindow overlay(&session, &settings);
        overlay.toggle();
        app.processEvents();
        QList<QImage> states;
        const auto snap = [&] { app.processEvents(); states << overlay.grab().toImage(); };
        snap();                                                        // no ring yet
        session.placeRing(2, 1534.6, 947.1);
        snap();                                                        // the odds
        overlay.setNote("Match 86% (high). Not confirmed yet.");
        snap();
        overlay.say(QString::fromUtf8("No map detected — open the map and try again."), true, 60000);
        snap();
        overlay.say(QString());
        overlay.setNote(QString());
        session.setStage(3);
        session.placeRing(3, 400, 400);
        snap();                                                        // rings that cannot be right
        session.placeRing(3, 1500, 1000);
        overlay.setAdjusting(true);
        snap();
        overlay.setAdjusting(false);
        overlay.resize(OverlayWindow::smallest());
        snap();
        session.setMapByName("BROKEN MOON");
        for (int i = 0; i < 40 && !session.results().spots.value(0).location.startsWith("BETWEEN"); i++) session.placeRing(2, 650 + 140 * (i % 6), 650 + 100 * (i / 6));
        overlay.resize(kOverlaySize);
        overlay.setNote("Match 72% (medium). Part of the map was hidden. Not confirmed yet.");
        snap();                                                        // long names
        overlay.setNote(QString());
        overlay.resize(660, 285);
        snap();
        QImage sheet(940, 1130, QImage::Format_RGB32);
        QPainter p(&sheet);
        QLinearGradient sky(0, 0, 940, 0);
        sky.setColorAt(0, QColor(170, 178, 170));
        sky.setColorAt(1, QColor(30, 40, 50));
        p.fillRect(sheet.rect(), sky);
        int x = 20, y = 20, row = 0;
        for (int i = 0; i < states.size(); i++) {
            if (x + states[i].width() > sheet.width() - 10) { x = 20; y += row + 20; row = 0; }
            p.setOpacity(i == 5 ? .9 : .7);                            // as the window is shown: 70%, 90% while adjusting
            p.drawImage(x, y, states[i]);
            x += states[i].width() + 20;
            row = std::max(row, states[i].height());
        }
        p.end();
        sheet.save(out + "/overlay.png");
    }
    return 0;
}
