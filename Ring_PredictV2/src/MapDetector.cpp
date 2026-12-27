#include "MapDetector.h"

#include <algorithm>
#include <cmath>

#include <opencv2/imgproc.hpp>

#include "MapFinder.h"
#include "MapSheet.h"

namespace rp {

namespace {

cv::Mat asBgr(const cv::Mat& image) {
    if (image.empty() || image.depth() != CV_8U) return {};
    cv::Mat out;
    if (image.channels() == 3) return image;
    if (image.channels() == 4) cv::cvtColor(image, out, cv::COLOR_BGRA2BGR);
    else if (image.channels() == 1) cv::cvtColor(image, out, cv::COLOR_GRAY2BGR);
    return out;
}

// Where nothing is known of the picture (alpha 0); empty when all of it is known
cv::Mat holesOf(const cv::Mat& image) {
    if (image.channels() != 4) return {};
    cv::Mat alpha, holes;
    cv::extractChannel(image, alpha, 3);
    holes = alpha == 0;
    return cv::countNonZero(holes) ? holes : cv::Mat();
}

// The game's map panel is never smaller than this share of the picture's shorter side: a third of it for a small window
// on a big screen. What is smaller is a picture of a map on a web page, or a detail that happens to look alike.
const double kSmallestPanel = .2;

std::vector<std::vector<cv::Mat>> picturesOf(const std::vector<MapReference>& maps) {
    std::vector<std::vector<cv::Mat>> out;
    for (const MapReference& m : maps) out.push_back(m.pictures);
    return out;
}

} // namespace

struct MapDetector::Impl {
    explicit Impl(std::vector<MapReference> maps) : finder(picturesOf(maps)), references(std::move(maps)) {
        for (const MapReference& m : references) {
            drawings.emplace_back();
            for (const cv::Mat& picture : m.pictures) drawings.back().push_back(picture.empty() ? MapDrawing() : MapDrawing(picture));
        }
    }
    MapFinder finder;
    std::vector<MapReference> references;
    std::vector<std::vector<MapDrawing>> drawings;             // the pictures of each map, ready to be compared with
};

std::vector<MapReference> mapReferences(const DataSet& data, const std::function<cv::Mat(const std::string&)>& load) {
    std::vector<MapReference> out;
    for (const MapInfo& m : data.maps) {
        MapReference r;
        std::vector<std::string> files{m.matchImage};
        files.insert(files.end(), m.otherMatchImages.begin(), m.otherMatchImages.end());
        for (const std::string& file : files) {
            const cv::Mat p = file.empty() ? cv::Mat() : asBgr(load(file));
            if (p.empty()) continue;
            cv::Mat square;
            cv::resize(p, square, cv::Size(kSheetSide, kSheetSide), 0, 0, p.cols > kSheetSide ? cv::INTER_AREA : cv::INTER_LINEAR);
            r.pictures.push_back(square);
        }
        const auto fractions = [&m](const std::array<double, 5>& radii) {
            std::array<double, 5> f{};
            for (size_t i = 0; i < 5; ++i) f[i] = radii[i] / m.sizeMeters;
            return f;
        };
        if (m.sizeMeters > 0) {
            r.ringRadii.push_back(fractions(m.ringRadii));
            for (const auto& other : m.otherRingRadii) r.ringRadii.push_back(fractions(other));
        }
        out.push_back(std::move(r));
    }
    return out;
}

Confidence mapConfidence(double strength) { return strength >= .40 ? Confidence::High : strength >= .25 ? Confidence::Medium : Confidence::Low; }
Confidence ringConfidence(double score) { return score >= 2.2 ? Confidence::High : score >= 1.4 ? Confidence::Medium : Confidence::Low; }

MapDetector::MapDetector(std::vector<MapReference> maps) : d_(std::make_unique<Impl>(std::move(maps))) {}
MapDetector::~MapDetector() = default;

Detection MapDetector::detect(const cv::Mat& image) const {
    Detection out;
    const cv::Mat bgr = asBgr(image);
    if (bgr.empty()) return out;
    const cv::Mat holes = holesOf(image);
    const MapPlace place = d_->finder.find(bgr, holes);
    if (!place.found()) return out;

    const MapSheet sheet = layFlat(bgr, holes, place.square, d_->drawings[size_t(place.map)][size_t(place.drawing)]);
    const cv::Point2d from(sheet.square.x + sheet.shown.x * sheet.square.width, sheet.square.y + sheet.shown.y * sheet.square.height);
    const cv::Point2d to(from.x + sheet.shown.width * sheet.square.width, from.y + sheet.shown.height * sheet.square.height);
    const cv::Rect panel = cv::Rect(cv::Point(cvRound(from.x), cvRound(from.y)), cv::Point(cvRound(to.x), cvRound(to.y))) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    out.strength = sheet.strength;
    if (sheet.strength < kAccept || std::min(panel.width, panel.height) < kSmallestPanel * std::min(bgr.cols, bgr.rows)) return out;
    out.mapIndex = place.map;
    out.map = sheet.square;
    out.panel = panel;
    out.hidden = sheet.hidden;
    out.rings = readRings(sheet, d_->references[size_t(place.map)].ringRadii);
    return out;
}

} // namespace rp
