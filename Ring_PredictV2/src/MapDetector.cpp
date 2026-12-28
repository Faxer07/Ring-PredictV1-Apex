#include "MapDetector.h"

#include <algorithm>
#include <cmath>

#include <opencv2/imgproc.hpp>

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

// Is this an upright rectangle? On screenshots the corners are at most a thousandth of the map's width off, on photos
// taken from as straight ahead as one can by hand nearly a hundredth.
bool liesStraight(const std::array<cv::Point2d, 4>& c) {
    const double left = (c[0].x + c[3].x) / 2, right = (c[1].x + c[2].x) / 2, top = (c[0].y + c[1].y) / 2, bottom = (c[2].y + c[3].y) / 2;
    const double off = std::max({std::abs(c[0].x - left), std::abs(c[1].x - right), std::abs(c[0].y - top), std::abs(c[2].y - bottom)});
    return off < .004 * std::min(right - left, bottom - top);
}

void keepFlat(const MapSheet& sheet, Detection& out) {
    out.shown = sheet.shown;
    const cv::Rect part(cvRound(sheet.shown.x * kSheetSide), cvRound(sheet.shown.y * kSheetSide), cvRound(sheet.shown.width * kSheetSide), cvRound(sheet.shown.height * kSheetSide));
    out.flat = sheet.flat(part & cv::Rect(0, 0, kSheetSide, kSheetSide)).clone();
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
    out.corners = {sheet.square.tl(), {sheet.square.br().x, sheet.square.y}, sheet.square.br(), {sheet.square.x, sheet.square.br().y}};
    keepFlat(sheet, out);
    return out;
}

Detection MapDetector::detectInPhoto(const cv::Mat& photo, PhotoLook how) const {
    Detection out;
    out.photo = true;
    const cv::Mat bgr = asBgr(photo);
    if (bgr.empty()) return out;
    const MapView view = d_->finder.findInPhoto(bgr, how);
    if (!view.found()) return out;
    const MapSheet sheet = layFlat(bgr, view.onto, d_->drawings[size_t(view.map)][size_t(view.drawing)]);
    out.strength = sheet.strength;
    if (sheet.strength < kAccept) return out;
    out.mapIndex = view.map;
    out.map = sheet.square;
    out.panel = cv::Rect(sheet.square) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    out.corners = {view.at(0, 0), view.at(1, 0), view.at(1, 1), view.at(0, 1)};
    out.hidden = sheet.hidden;
    out.rings = readRings(sheet, d_->references[size_t(view.map)].ringRadii);
    keepFlat(sheet, out);
    return out;
}

Detection MapDetector::detectInEither(const cv::Mat& picture) const {
    const Detection photo = detectInPhoto(picture);
    if (photo.found() && !liesStraight(photo.corners)) return photo;
    // As straight as in a screenshot, or nowhere to be seen at an angle. A screenshot is read as well one way as the
    // other; a photo is not, not even one taken from right in front.
    const Detection shot = detect(picture);
    return shot.found() && shot.strength > photo.strength - .1 ? shot : photo;
}

} // namespace rp
