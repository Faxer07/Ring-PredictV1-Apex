#include "Reader.h"

#include <nlohmann/json.hpp>
#include <opencv2/imgproc.hpp>

namespace rp::web {

using nlohmann::json;

namespace {

const char* kindName(RingKind kind) { return kind == RingKind::Closed ? "closed" : kind == RingKind::Next ? "next" : "revealed"; }

Detection look(const MapDetector& detector, const cv::Mat& picture, Reader::Look how) {
    switch (how) {
    case Reader::Look::Screen: return detector.detect(picture);
    case Reader::Look::Photo: return detector.detectInPhoto(picture);
    case Reader::Look::Glance: return detector.detectInPhoto(picture, PhotoLook::Glance);
    case Reader::Look::Either: break;
    }
    return detector.detectInEither(picture);
}

} // namespace

std::string Reader::setMaps(const std::string& mapsJson) {
    auto data = std::make_unique<DataSet>(parseDataSet(mapsJson, "[]", ""));
    data_ = std::move(data);
    files_.clear();
    references_.clear();
    detector_.reset();
    alone_.clear();
    json wanted = json::array();
    mapReferences(*data_, [&wanted](const std::string& file) {
        wanted.push_back(file);
        return cv::Mat();
    });
    return wanted.dump();
}

unsigned char* Reader::room(int width, int height) {
    room_.create(height, width, CV_8UC4);
    return room_.data;
}

void Reader::keepAs(const std::string& file) { cv::cvtColor(room_, files_[file], cv::COLOR_RGBA2BGR); }

void Reader::learn() {
    if (!data_) return;
    references_ = mapReferences(*data_, [this](const std::string& file) {
        const auto it = files_.find(file);
        return it == files_.end() ? cv::Mat() : it->second;
    });
    files_.clear();
    alone_.clear();
    detector_ = std::make_unique<MapDetector>(references_);
}

std::string Reader::read(Look how, int onlyMap) {
    flat_.release();
    cv::Mat picture;
    if (!room_.empty()) cv::cvtColor(room_, picture, cv::COLOR_RGBA2BGR);
    Detection found;
    if (onlyMap >= 0 && onlyMap < int(references_.size())) {
        std::unique_ptr<MapDetector>& one = alone_[onlyMap];
        if (!one) one = std::make_unique<MapDetector>(std::vector<MapReference>{references_[size_t(onlyMap)]});
        found = look(*one, picture, how);
        if (found.found()) found.mapIndex = onlyMap;
    } else if (detector_) {
        found = look(*detector_, picture, how);
    }

    json out{{"map", found.mapIndex}, {"strength", found.strength}, {"hidden", found.hidden}, {"photo", found.photo}};
    json rings = json::array();
    for (const DetectedRing& r : found.rings) rings.push_back({{"kind", kindName(r.kind)}, {"n", r.n}, {"u", r.u}, {"v", r.v}, {"r", r.r}, {"score", r.score}});
    out["rings"] = std::move(rings);
    if (found.found()) {
        json corners = json::array();
        for (const cv::Point2d& p : found.corners) corners.push_back({p.x, p.y});
        out["corners"] = std::move(corners);
        out["shown"] = {found.shown.x, found.shown.y, found.shown.width, found.shown.height};
        if (!found.flat.empty()) cv::cvtColor(found.flat, flat_, cv::COLOR_BGR2RGBA);
        out["flat"] = {flat_.cols, flat_.rows};
    }
    return out.dump();
}

} // namespace rp::web
