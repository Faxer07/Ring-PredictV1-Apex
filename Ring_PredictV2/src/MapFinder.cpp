#include "MapFinder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <set>
#include <utility>

#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

namespace rp {

namespace {

// Pictures are read at no more than this size: the map is then some 500 to 750 pixels high, about as large as the
// pictures it is compared with. When nothing is found in a bigger one, it is looked at again at the second size,
// for a game that runs in a window.
const double kHeight = 800, kArea = 2.5e6;
const double kCloserHeight = 1500, kCloserArea = 4.0e6;
const double kWorthwhile = 1.3;                 // how much bigger the second look has to be to be worth the time

const double kClearlyBest = 0.8;                // a point's best match has to beat the next best by this much
const int kEnough = 8;                          // points that agree on a place; pictures without a map never had more than 4
const int kTries = 6000;
const double kNarrowest = 0.6, kWidest = 2.1;   // width to height of the map. Stretched games reach 1.42, on a 21 to 9 screen 1.9
const double kSmallest = 60;                    // pixels: a smaller map cannot be read anyway

struct Pair { cv::Point2d map, picture; };

// How far a point may lie from where the place puts it: the map's own pictures are 512 pixels wide
double tolerance(const cv::Rect2d& square) { return std::max(2.5, 1.2 * std::max(square.width, square.height) / 512); }

bool agrees(const Pair& p, const cv::Rect2d& square, double within) {
    return std::abs(square.x + p.map.x * square.width - p.picture.x) < within && std::abs(square.y + p.map.y * square.height - p.picture.y) < within;
}

// The place most of the pairs agree on, out of many made from two pairs each. Empty when there is none.
cv::Rect2d mostAgreed(const std::vector<Pair>& pairs) {
    cv::Rect2d best;
    size_t most = 2;
    if (pairs.size() < 3) return best;
    std::mt19937 dice(7);                       // the same picture always gives the same answer
    for (int n = 0; n < kTries; ++n) {
        const Pair &a = pairs[dice() % pairs.size()], &b = pairs[dice() % pairs.size()];
        const cv::Point2d across = a.map - b.map, moved = a.picture - b.picture;
        if (std::abs(across.x) < .03 || std::abs(across.y) < .03) continue;         // too close together to measure a size by
        cv::Rect2d square;
        square.width = moved.x / across.x;
        square.height = moved.y / across.y;
        if (square.width < kSmallest || square.height < kSmallest) continue;
        if (square.width < kNarrowest * square.height || square.width > kWidest * square.height) continue;
        square.x = a.picture.x - a.map.x * square.width;
        square.y = a.picture.y - a.map.y * square.height;
        const double within = tolerance(square);
        const size_t count = size_t(std::count_if(pairs.begin(), pairs.end(), [&](const Pair& p) { return agrees(p, square, within); }));
        if (count > most) { most = count; best = square; }
    }
    return best;
}

// Start and length along one axis that fit the pairs best: picture = start + map * length, by least squares
bool fitAxis(const std::vector<std::pair<double, double>>& points, double& start, double& length) {
    double n = 0, m = 0, p = 0, mm = 0, mp = 0;
    for (const auto& [onMap, inPicture] : points) { n += 1; m += onMap; p += inPicture; mm += onMap * onMap; mp += onMap * inPicture; }
    const double spread = n * mm - m * m;
    if (n < 3 || spread < 1e-9) return false;
    length = (n * mp - m * p) / spread;
    start = (p - length * m) / n;
    return true;
}

cv::Rect2d refined(const std::vector<Pair>& pairs, cv::Rect2d square) {
    for (int turn = 0; turn < 5; ++turn) {
        std::vector<std::pair<double, double>> across, down;
        const double within = tolerance(square);
        for (const Pair& p : pairs) if (agrees(p, square, within)) { across.push_back({p.map.x, p.picture.x}); down.push_back({p.map.y, p.picture.y}); }
        if (!fitAxis(across, square.x, square.width) || !fitAxis(down, square.y, square.height)) break;
    }
    return square;
}

// How many places on the map agree. Several points of the picture may be paired with one place: it counts once.
int placesAgreeing(const std::vector<Pair>& pairs, const cv::Rect2d& square) {
    std::set<std::pair<int, int>> places;
    const double within = tolerance(square);
    for (const Pair& p : pairs) if (agrees(p, square, within)) places.insert({int(p.map.x * 512), int(p.map.y * 512)});
    return int(places.size());
}

// Brightness with the same contrast everywhere: over a part of the map that lies in the storm the game leaves a quarter
// of it, and points are to be found there as well
cv::Mat evenGray(const cv::Mat& bgr) {
    cv::Mat gray, mean, spread, out;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
    gray.convertTo(gray, CV_32F);
    cv::GaussianBlur(gray, mean, {}, 12);
    gray -= mean;
    cv::GaussianBlur(gray.mul(gray), spread, {}, 16);
    cv::sqrt(spread + 16, spread);
    cv::Mat(gray / spread).convertTo(out, CV_8U, 36, 128);
    return out;
}

double shrinkTo(const cv::Size& size, double height, double area) {
    return std::min({1.0, height / size.height, std::sqrt(area / (double(size.width) * size.height))});
}

} // namespace

// Points are described as they stand, without turning them upright first: north is always at the top of the game's map
MapFinder::Points MapFinder::pointsOf(const cv::Mat& bgr, const cv::Mat& usable) {
    const cv::Mat gray = evenGray(bgr);
    const cv::Ptr<cv::SIFT> sift = cv::SIFT::create(0, 3, .05);
    std::vector<cv::KeyPoint> seen, once;
    sift->detect(gray, seen, usable);
    std::set<std::array<int, 3>> known;                          // a point with several directions is listed once for each
    for (cv::KeyPoint& p : seen) {
        if (!known.insert({cvRound(p.pt.x * 10), cvRound(p.pt.y * 10), cvRound(p.size * 10)}).second) continue;
        p.angle = 0;
        once.push_back(p);
    }
    Points out;
    if (once.empty()) return out;
    sift->compute(gray, once, out.looks);
    for (const cv::KeyPoint& p : once) out.at.push_back({p.pt.x + .5, p.pt.y + .5});
    // the square roots of the shares: with these, the plain distance between two rows compares them more fairly
    for (int i = 0; i < out.looks.rows; ++i) {
        cv::Mat row = out.looks.row(i);
        row /= cv::sum(row)[0] + 1e-7;
        cv::sqrt(row, row);
    }
    return out;
}

MapFinder::MapFinder(const std::vector<std::vector<cv::Mat>>& maps) {
    for (size_t m = 0; m < maps.size(); ++m)
        for (size_t k = 0; k < maps[m].size(); ++k) {
            const cv::Mat& picture = maps[m][k];
            if (picture.empty()) continue;
            Drawing d{int(m), int(k), pointsOf(picture, {})};
            for (cv::Point2d& p : d.points.at) p = {p.x / picture.cols, p.y / picture.rows};
            drawings_.push_back(std::move(d));
        }
}

MapPlace MapFinder::look(const cv::Mat& bgr, const cv::Mat& usable) const {
    const Points mine = pointsOf(bgr, usable);
    MapPlace best;
    if (mine.looks.rows < kEnough) return best;
    std::vector<MapPlace> places;
    const cv::BFMatcher matcher(cv::NORM_L2);
    for (const Drawing& d : drawings_) {
        if (d.points.looks.rows < 2) continue;
        std::vector<std::vector<cv::DMatch>> near;
        matcher.knnMatch(mine.looks, d.points.looks, near, 2);
        std::vector<Pair> pairs;
        for (const auto& two : near)
            if (two.size() == 2 && two[0].distance < kClearlyBest * two[1].distance)
                pairs.push_back({d.points.at[size_t(two[0].trainIdx)], mine.at[size_t(two[0].queryIdx)]});
        MapPlace place{d.map, d.number, mostAgreed(pairs), 0};
        if (place.square.empty()) continue;
        place.square = refined(pairs, place.square);
        place.agreeing = placesAgreeing(pairs, place.square);
        places.push_back(place);
        if (place.agreeing > best.agreeing) best = place;
    }
    // clearly this map and no other
    int next = 0;
    for (const MapPlace& p : places) if (p.map != best.map) next = std::max(next, p.agreeing);
    if (best.agreeing < kEnough || best.agreeing < 2 * next) return {};
    return best;
}

MapPlace MapFinder::find(const cv::Mat& picture, const cv::Mat& holes) const {
    if (picture.empty() || drawings_.empty()) return {};
    cv::Mat usable;
    if (!holes.empty()) {                                        // nor what lies right beside a hole
        cv::dilate(holes, usable, cv::Mat::ones(9, 9, CV_8U));
        usable = usable == 0;
    }
    double tried = 0;
    for (const double k : {shrinkTo(picture.size(), kHeight, kArea), shrinkTo(picture.size(), kCloserHeight, kCloserArea)}) {
        if (k < kWorthwhile * tried) break;
        tried = k;
        cv::Mat small = picture, smallUsable = usable;
        if (k < 1) {
            const cv::Size size(std::max(1, cvRound(picture.cols * k)), std::max(1, cvRound(picture.rows * k)));
            cv::resize(picture, small, size, 0, 0, cv::INTER_AREA);
            if (!usable.empty()) {
                cv::resize(usable, smallUsable, size, 0, 0, cv::INTER_AREA);
                smallUsable = smallUsable == 255;
            }
        }
        MapPlace place = look(small, smallUsable);
        if (!place.found()) continue;
        const double kx = double(small.cols) / picture.cols, ky = double(small.rows) / picture.rows;
        place.square = {place.square.x / kx, place.square.y / ky, place.square.width / kx, place.square.height / ky};
        return place;
    }
    return {};
}

} // namespace rp
