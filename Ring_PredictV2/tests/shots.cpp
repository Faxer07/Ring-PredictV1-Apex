// Paints the app's screens into PNG files, for looking at them without a display:
//     QT_QPA_PLATFORM=offscreen rp_shots <folder>
#include <QApplication>
#include <QDir>
#include <QFile>

#include "GameState.h"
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
    return 0;
}
