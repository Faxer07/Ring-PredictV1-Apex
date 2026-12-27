// What the tests of the map reader share: the shipped data, the reader made from it, and screens of the game's map
// painted from one short line each (tests/GameScreen.h).
#pragma once

#include <cmath>
#include <memory>

#include <QFile>
#include <QStringList>

#include <opencv2/imgcodecs.hpp>

#include "DataModels.h"
#include "GameScreen.h"
#include "MapDetector.h"

namespace mapkit {

inline std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}

struct Kit {
    rp::DataSet data = rp::parseDataSet(readFile(RP_DATA_DIR "/maps.json"), readFile(RP_DATA_DIR "/zoneStats.json"), "");
    std::vector<rp::MapReference> references = rp::mapReferences(data, [](const std::string& file) { return cv::imread(std::string(RP_IMAGES_DIR "/") + file, cv::IMREAD_COLOR); });
    rp::MapDetector detector{references};

    int map(const char* name) const { return data.mapIndex(name); }
    double meters(int map, double u, double v) const { return std::hypot(u, v) * data.maps[size_t(map)].sizeMeters; }

    // Ring `n` of a map around the middle (u, v). `set`: 0 for today's sizes, 1 for the older ones
    gamescreen::Ring ring(int map, int n, double u, double v, size_t set = 0) const { return {u, v, references[size_t(map)].ringRadii.at(set)[size_t(n - 1)]}; }
    // The screen, painted from the newest picture of the map
    gamescreen::Painted paint(int map, const gamescreen::Scene& scene) const { return gamescreen::paint(scene, references[size_t(map)].pictures.back()); }
};

inline QString listed(const rp::Detection& d) {
    QStringList out;
    for (const rp::DetectedRing& r : d.rings)
        out << QString("%1 Ring %2 at %3, %4 (score %5)").arg(r.kind == rp::RingKind::Closed ? "closed" : r.kind == rp::RingKind::Next ? "next" : "revealed")
                   .arg(r.n).arg(r.u, 0, 'f', 3).arg(r.v, 0, 'f', 3).arg(r.score, 0, 'f', 1);
    return out.isEmpty() ? QString("no rings") : out.join("; ");
}

// The picture with a part that is known to be hidden
inline cv::Mat withHole(const cv::Mat& bgr, const cv::Rect& hole) {
    cv::Mat out;
    cv::cvtColor(bgr, out, cv::COLOR_BGR2BGRA);
    const cv::Rect inside = hole & cv::Rect(0, 0, out.cols, out.rows);
    if (inside.area()) out(inside).setTo(cv::Scalar(0, 0, 0, 0));
    return out;
}

// How far apart two rectangles are at their worst edge
inline double apart(const cv::Rect2d& a, const cv::Rect2d& b) {
    return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.br().x - b.br().x), std::abs(a.br().y - b.br().y)});
}

} // namespace mapkit
