// Made-up screens for the capture tests: the shipped data, the map pictures, and a painter that puts a map with
// rings on a 1920 by 1080 screen the way the game does (tests/SyntheticShot.h).
#pragma once

#include <cmath>
#include <memory>

#include <QFile>
#include <QImage>

#include "DataModels.h"
#include "MapDetector.h"
#include "MapPictures.h"
#include "SyntheticShot.h"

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

    // The game's map screen, 16 to 9: the map fills the height, in the middle. `closed` is the ring the storm
    // has reached (0: none yet), `next` the ring drawn inside it. Middles are fractions of the map's width.
    QImage screen(const char* mapName, int closed, double cu, double cv, int next, double nu, double nv, int height = 1080) const {
        const int m = map(mapName);
        synthetic::Shot s;
        s.H = height; s.W = height * 16 / 9; s.side = height; s.x0 = (s.W - s.side) / 2; s.y0 = 0;
        s.furniture = true;
        const auto ring = [&](int n, double u, double v) {
            synthetic::Ring r;
            r.on = true;
            r.n = n;
            r.cx2 = int(std::lround(2 * (s.x0 + u * s.side)));
            r.cy2 = int(std::lround(2 * (s.y0 + v * s.side)));
            r.r2 = int(std::lround(2 * references[size_t(m)].ringRadii[0][size_t(n - 1)] * s.side));
            return r;
        };
        if (closed) s.storm = ring(closed, cu, cv);
        if (next) s.next = ring(next, nu, nv);
        return toImage(synthetic::paint(s, references[size_t(m)].picture));
    }
    // A desktop with windows on it and no map
    QImage desktop(int seed = 11, int height = 1080) const { return toImage(synthetic::paintOther("desktop", height * 16 / 9, height, seed)); }
};

} // namespace shotkit
