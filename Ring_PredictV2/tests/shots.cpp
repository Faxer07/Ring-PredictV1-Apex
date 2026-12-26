// Paints the app's screens into PNG files, for looking at them without a display:
//     QT_QPA_PLATFORM=offscreen rp_shots <folder>
#include <tuple>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QAbstractButton>
#include <QTemporaryDir>

#include "AppWindow.h"
#include "MapsPage.h"
#include "PoiDetailPage.h"
#include "SettingsManager.h"
#include "SettingsPage.h"
#include "DataModels.h"
#include "HotkeyManager.h"
#include "GameState.h"
#include "HomePage.h"
#include "MapPictures.h"
#include "MapRenderer.h"
#include "Theme.h"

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
    const auto data = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));

    GameState state(data);
    MapPictures pictures;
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

    // the Home page, wide and narrow
    for (const QSize size : {QSize(1440, 860), QSize(1280, 720), QSize(1920, 1010), QSize(760, 2300)}) {
        GameState session(data);
        HomePage page(&session, &pictures);
        page.map()->setAnimated(false);
        page.setHotkeyHint("IN A MATCH, PRESS ALT+Z TO READ THE MAP OFF YOUR SCREEN AND ALT+Y TO SHOW OR HIDE THE OVERLAY.");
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
    {
        GameState session(data);
        AppWindow window(&session, &pictures);
        window.home()->map()->setAnimated(false);
        window.home()->setHotkeyHint("IN A MATCH, PRESS ALT+Z TO READ THE MAP OFF YOUR SCREEN AND ALT+Y TO SHOW OR HIDE THE OVERLAY.");
        window.resize(1360, 860);
        window.show();
        app.processEvents();
        session.placeRing(2, 1534.6, 947.1);
        app.processEvents();
        window.grab().save(out + "/window-home.png");
    }
    // the Maps page and a location's page
    {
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
    for (const auto& [mapName, poiName, tag] : {std::tuple{"E-DISTRICT", "Vibe Isle", "vibe"}, std::tuple{"E-DISTRICT", "Energy Bank", "bank"}, std::tuple{"STORM POINT", "", "storm"}}) {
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
    {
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
    return 0;
}
