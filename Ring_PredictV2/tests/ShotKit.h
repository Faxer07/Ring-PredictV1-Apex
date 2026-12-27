// Made-up screens for the tests of the app: the shipped data, the map pictures as the app loads them, and screens with
// the game's map on them (tests/GameScreen.h).
#pragma once

#include <memory>

#include <QFile>
#include <QImage>

#include "DataModels.h"
#include "GameScreen.h"
#include "MapDetector.h"
#include "MapPictures.h"

namespace shotkit {

inline std::string readText(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}

inline QImage toImage(const cv::Mat& bgr) {
    return QImage(bgr.data, bgr.cols, bgr.rows, int(bgr.step), QImage::Format_BGR888).copy();
}

struct Kit {
    std::shared_ptr<const rp::DataSet> data;
    rp::MapPictures pictures;
    std::vector<rp::MapReference> references;

    Kit() {
        data = std::make_shared<const rp::DataSet>(rp::parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
        references = rp::mapReferences(*data, [this](const std::string& file) { return pictures.matchPicture(file); });
    }
    int map(const char* name) const { return data->mapIndex(name); }

    // Ring `n` of a map around the middle (u, v), in fractions of the map's width; n = 0: no ring
    gamescreen::Ring ring(const char* mapName, int n, double u, double v) const {
        return n ? gamescreen::Ring{u, v, references[size_t(map(mapName))].ringRadii[0][size_t(n - 1)]} : gamescreen::Ring{};
    }
    gamescreen::Painted paint(const char* mapName, const gamescreen::Scene& scene) const { return gamescreen::paint(scene, references[size_t(map(mapName))].pictures.back()); }

    // The game's map screen, 16 to 9. `closed` is the ring the storm has reached (0: none yet), `next` the pale ring
    // inside it.
    QImage screen(const char* mapName, int closed, double cu, double cv, int next, double nu, double nv, int height = 1080) const {
        gamescreen::Scene s;
        s.W = height * 16 / 9;
        s.H = height;
        s.storm = ring(mapName, closed, cu, cv);
        s.next = ring(mapName, next, nu, nv);
        s.player = {.3, .7};
        return toImage(paint(mapName, s).picture);
    }
    // A desktop with windows on it and no map
    QImage desktop(int seed = 11, int height = 1080) const { return toImage(gamescreen::paintOther("desktop", height * 16 / 9, height, seed)); }
};

} // namespace shotkit
