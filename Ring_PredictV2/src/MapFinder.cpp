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
const double kUnit = 4096;                      // the length of every description
const int kEnough = 8;                          // points that agree on a place; pictures without a map never had more than 4
const int kTries = 6000;
const double kNarrowest = 0.6, kWidest = 2.1;   // width to height of the map. Stretched games reach 1.42, on a 21 to 9 screen 1.9
const double kSmallest = 60;                    // pixels: a smaller map cannot be read anyway

// ---- Points that look alike

// For one point of the picture: the point of the drawing that is most like it, how alike the two are, and how alike the
// next best is
struct Match { int which = -1, alike = -1, next = -1; };

int alikeness(const PicturePoints::Look& a, const PicturePoints::Look& b) {
    int sum = 0;
    for (size_t k = 0; k < a.size(); ++k) sum += a[k] * b[k];
    return sum;
}

// Compares the points of the picture with those of the drawing from number `from` on up to `to`. `matches`, one for each
// point of the picture, keeps the best two of all comparisons so far.
void compare(const PicturePoints& mine, const PicturePoints& map, size_t from, size_t to, std::vector<Match>& matches) {
    matches.resize(mine.looks.size());
    const size_t few = 64;                                       // as many of the drawing at a time as stay close at hand
    for (size_t start = from; start < to; start += few)
        for (size_t i = 0; i < mine.looks.size(); ++i) {
            Match& m = matches[i];
            for (size_t j = start; j < std::min(to, start + few); ++j) {
                const int alike = alikeness(mine.looks[i], map.looks[j]);
                if (alike > m.alike) { m.next = m.alike; m.alike = alike; m.which = int(j); }
                else if (alike > m.next) m.next = alike;
            }
        }
}

struct Pair {
    cv::Point2d map, picture;
    float doubt = 0;                            // its distance in looks against that of the next best match: 0 to kClearlyBest
};

double doubtOf(const Match& m) {
    if (m.which < 0 || m.next < 0) return 1;
    const auto distance = [](int alike) { return std::sqrt(std::max(0.0, 2 - 2 * alike / (kUnit * kUnit))); };
    return distance(m.alike) / std::max(distance(m.next), 1e-6);
}

// Each point of the picture with the point of the map's drawing that looks like it, where one clearly does
std::vector<Pair> pairsOf(const PicturePoints& mine, const PicturePoints& map, const std::vector<Match>& matches) {
    std::vector<Pair> pairs;
    for (size_t i = 0; i < matches.size(); ++i) {
        const double doubt = doubtOf(matches[i]);
        if (doubt < kClearlyBest) pairs.push_back({map.at[size_t(matches[i].which)], mine.at[i], float(doubt)});
    }
    return pairs;
}

std::vector<Pair> pairsOf(const PicturePoints& mine, const PicturePoints& map) {
    std::vector<Match> matches;
    compare(mine, map, 0, map.looks.size(), matches);
    return pairsOf(mine, map, matches);
}

// ---- A map that lies straight in the picture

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

// ---- Photos

// The longer side of a photo when it is looked at, at the second look, and at a glance
const double kPhotoSide = 1100, kCloserPhotoSide = 1800, kGlanceSide = 900;
const int kPhotoTries = 5000;
const int kEnoughInPhoto = 10;
const size_t kMostPoints = 3000;                                 // of a photo: the rest of it is a room, and other parts of the screen
const double kSure = .7;                                         // a match beyond doubt. The map in a photo has a hundred of them, any other about ten.
const int kPromising = 3;                                        // that many among a quarter of a drawing's points: worth a closer comparison
const double kMostTurned = 32;                                   // degrees a photo may be turned beside the turns tried

cv::Point2d seen(const cv::Matx33d& onto, const cv::Point2d& p) {
    const cv::Vec3d q = onto * cv::Vec3d(p.x, p.y, 1);
    return {q[0] / q[2], q[1] / q[2]};
}

// The view of a flat map that fits the pairs best, by least squares; each pair counts by its weight. False when they
// do not settle it.
bool fitView(const std::vector<Pair>& pairs, const std::vector<double>& weights, const cv::Point2d& middle, double scale, cv::Matx33d& onto) {
    // picture = (h0 x + h1 y + h2) / (h6 x + h7 y + 1), made linear by multiplying with the divisor of the view before
    cv::Matx<double, 8, 8> a = cv::Matx<double, 8, 8>::zeros();
    cv::Vec<double, 8> b = cv::Vec<double, 8>::all(0);
    int used = 0;
    for (size_t i = 0; i < pairs.size(); ++i) {
        const double w = weights[i];
        if (w <= 0) continue;
        ++used;
        const double x = pairs[i].map.x - .5, y = pairs[i].map.y - .5;
        const double u = (pairs[i].picture.x - middle.x) / scale, v = (pairs[i].picture.y - middle.y) / scale;
        const double rows[2][8] = {{x, y, 1, 0, 0, 0, -u * x, -u * y}, {0, 0, 0, x, y, 1, -v * x, -v * y}};
        const double right[2] = {u, v};
        for (int r = 0; r < 2; ++r)
            for (int p = 0; p < 8; ++p) {
                b[p] += w * rows[r][p] * right[r];
                for (int q = 0; q < 8; ++q) a(p, q) += w * rows[r][p] * rows[r][q];
            }
    }
    if (used < 6) return false;
    for (int p = 0; p < 8; ++p) a(p, p) += 1e-9;
    cv::Vec<double, 8> h;
    if (!cv::solve(a, b, h, cv::DECOMP_CHOLESKY)) return false;
    const cv::Matx33d back(scale, 0, middle.x, 0, scale, middle.y, 0, 0, 1), centered(1, 0, -.5, 0, 1, -.5, 0, 0, 1);
    onto = back * cv::Matx33d(h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7], 1) * centered;
    return true;
}

// Length of the map's side in the picture, about its middle
double sizeOf(const cv::Matx33d& onto) {
    const cv::Point2d m = seen(onto, {.5, .5}), x = seen(onto, {.51, .5}) - m, y = seen(onto, {.5, .51}) - m;
    return std::sqrt(std::abs(x.x * y.y - x.y * y.x)) / .01;
}

// Can this be a flat map in front of a camera? All of it on this side of the lens, not mirrored, not a sliver, and
// turned no further than `turn` give or take
bool canBe(const cv::Matx33d& onto, double turn, const cv::Size& picture) {
    cv::Point2d corner[4];
    const cv::Point2d unit[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; ++i) {
        const cv::Vec3d q = onto * cv::Vec3d(unit[i].x, unit[i].y, 1);
        if (q[2] <= .2) return false;
        corner[i] = {q[0] / q[2], q[1] / q[2]};
    }
    double side[4];
    for (int i = 0; i < 4; ++i) {
        const cv::Point2d a = corner[(i + 1) % 4] - corner[i], b = corner[(i + 2) % 4] - corner[(i + 1) % 4];
        side[i] = cv::norm(a);
        if (side[i] < kSmallest || side[i] > 6 * std::max(picture.width, picture.height)) return false;
        const double bend = a.cross(b) / (cv::norm(a) * cv::norm(b) + 1e-9);         // the sine of the corner's angle
        if (bend < .5) return false;
    }
    if (std::max(side[0], side[2]) > 2.2 * std::min(side[0], side[2]) || std::max(side[1], side[3]) > 2.2 * std::min(side[1], side[3])) return false;
    const double across = side[0] + side[2], down = side[1] + side[3];
    if (across < .45 * down || across > 2.6 * down) return false;
    const cv::Point2d right = corner[1] + corner[2] - corner[0] - corner[3];
    double off = std::atan2(right.y, right.x) * 180 / CV_PI - turn;
    while (off > 180) off -= 360;
    while (off < -180) off += 360;
    return std::abs(off) <= kMostTurned;
}

// The view most of the pairs agree on. First without depth, from three pairs each, with room for what depth changes;
// then the best of these is bent to fit, with less and less room. 0 when there is none, else how many places agree.
int mostAgreedView(std::vector<Pair> pairs, double turn, const cv::Size& picture, cv::Matx33d& onto) {
    if (pairs.size() < size_t(kEnoughInPhoto)) return 0;
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.doubt < b.doubt; });
    std::mt19937 dice(7);
    const auto pick = [&] {                                      // the surer a pair is, the more often it is tried
        const double u = double(dice()) / 4294967296.0;
        return size_t(double(pairs.size()) * u * std::sqrt(u));
    };
    struct Guess { cv::Matx33d onto; int count; };
    std::vector<Guess> best;
    for (int n = 0; n < kPhotoTries; ++n) {
        const Pair &a = pairs[pick()], &b = pairs[pick()], &c = pairs[pick()];
        const cv::Point2d p = b.map - a.map, q = c.map - a.map;
        const double area = p.cross(q);
        if (std::abs(area) < .008) continue;                     // too close together, or in a line
        const cv::Point2d s = b.picture - a.picture, t = c.picture - a.picture;
        const double xx = (s.x * q.y - t.x * p.y) / area, xy = (t.x * p.x - s.x * q.x) / area;
        const double yx = (s.y * q.y - t.y * p.y) / area, yy = (t.y * p.x - s.y * q.x) / area;
        const cv::Matx33d view(xx, xy, a.picture.x - xx * a.map.x - xy * a.map.y, yx, yy, a.picture.y - yx * a.map.x - yy * a.map.y, 0, 0, 1);
        if (!canBe(view, turn, picture)) continue;
        const double within = .025 * sizeOf(view), near = within * within;
        int count = 0;
        for (const Pair& pair : pairs) {
            const double dx = xx * pair.map.x + xy * pair.map.y + view(0, 2) - pair.picture.x, dy = yx * pair.map.x + yy * pair.map.y + view(1, 2) - pair.picture.y;
            count += dx * dx + dy * dy < near;
        }
        if (count < 6) continue;
        if (best.size() < 4) best.push_back({view, count});
        else {
            auto least = std::min_element(best.begin(), best.end(), [](const Guess& x, const Guess& y) { return x.count < y.count; });
            if (count > least->count) *least = {view, count};
        }
    }
    int most = 0;
    for (const Guess& guess : best) {
        cv::Matx33d view = guess.onto;
        bool good = true;
        for (const double room : {.04, .03, .02, .015, .01, .008, .006, .006}) {
            const double size = sizeOf(view), within = std::max(2.0, room * size);
            std::vector<double> weights(pairs.size(), 0);
            for (size_t i = 0; i < pairs.size(); ++i) {
                const double t = cv::norm(seen(view, pairs[i].map) - pairs[i].picture) / within;
                if (t < 1) weights[i] = (1 - t * t) * (1 - t * t);
            }
            cv::Matx33d better;
            if (!fitView(pairs, weights, seen(view, {.5, .5}), size, better) || !canBe(better, turn, picture)) { good = false; break; }
            view = better;
        }
        if (!good) continue;
        const double within = std::max(2.5, .008 * sizeOf(view));
        std::set<std::pair<int, int>> places;                    // several points of the photo may be paired with one place: it counts once
        for (const Pair& p : pairs) if (cv::norm(seen(view, p.map) - p.picture) < within) places.insert({int(p.map.x * 512), int(p.map.y * 512)});
        if (int(places.size()) > most) { most = int(places.size()); onto = view; }
    }
    return most;
}

double shrinkTo(const cv::Size& size, double height, double area) {
    return std::min({1.0, height / size.height, std::sqrt(area / (double(size.width) * size.height))});
}

} // namespace

// Brightness with the same contrast everywhere: over a part of the map that lies in the storm the game leaves a quarter
// of it, and points are to be found there as well
cv::Mat MapFinder::evenGray(const cv::Mat& bgr) {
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

void MapFinder::strongestFirst(std::vector<cv::KeyPoint>& points, size_t most) {
    std::stable_sort(points.begin(), points.end(), [](const cv::KeyPoint& a, const cv::KeyPoint& b) { return a.response > b.response; });
    if (points.size() > most) points.resize(most);
}

std::vector<cv::KeyPoint> MapFinder::standOut(const cv::Mat& gray, const cv::Mat& usable) {
    std::vector<cv::KeyPoint> seen, once;
    cv::SIFT::create(0, 3, .05)->detect(gray, seen, usable);
    std::set<std::array<int, 3>> known;                          // a point with several directions is listed once for each
    for (const cv::KeyPoint& p : seen) if (known.insert({cvRound(p.pt.x * 10), cvRound(p.pt.y * 10), cvRound(p.size * 10)}).second) once.push_back(p);
    // Points are described as they stand, without turning each upright first: north is always at the top of the game's map
    for (cv::KeyPoint& p : once) p.angle = 0;
    return once;
}

MapFinder::Points MapFinder::describe(const cv::Mat& gray, std::vector<cv::KeyPoint> points) {
    Points out;
    if (points.empty()) return out;
    cv::Mat looks;
    cv::SIFT::create(0, 3, .05)->compute(gray, points, looks);
    for (const cv::KeyPoint& p : points) out.at.push_back({p.pt.x + .5, p.pt.y + .5});
    // the square roots of the shares: with these, the plain distance between two descriptions compares them more fairly
    out.looks.resize(size_t(looks.rows));
    for (int i = 0; i < looks.rows; ++i) {
        const float* row = looks.ptr<float>(i);
        double sum = 1e-7;
        for (int k = 0; k < looks.cols; ++k) sum += row[k];
        for (int k = 0; k < looks.cols; ++k) out.looks[size_t(i)][size_t(k)] = std::int16_t(std::lround(kUnit * std::sqrt(row[k] / sum)));
    }
    return out;
}

MapFinder::MapFinder(const std::vector<std::vector<cv::Mat>>& maps) {
    for (size_t m = 0; m < maps.size(); ++m)
        for (size_t k = 0; k < maps[m].size(); ++k) {
            const cv::Mat& picture = maps[m][k];
            if (picture.empty()) continue;
            const cv::Mat gray = evenGray(picture);
            std::vector<cv::KeyPoint> points = standOut(gray, {});
            strongestFirst(points, points.size());
            Drawing d{int(m), int(k), describe(gray, points)};
            for (cv::Point2d& p : d.points.at) p = {p.x / picture.cols, p.y / picture.rows};
            drawings_.push_back(std::move(d));
        }
}

MapPlace MapFinder::look(const cv::Mat& bgr, const cv::Mat& usable) const {
    const cv::Mat gray = evenGray(bgr);
    const Points mine = describe(gray, standOut(gray, usable));
    MapPlace best;
    if (int(mine.looks.size()) < kEnough) return best;
    std::vector<MapPlace> places;
    for (const Drawing& d : drawings_) {
        const std::vector<Pair> pairs = pairsOf(mine, d.points);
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

// ---- Photos

cv::Point2d MapView::at(double x, double y) const { return seen(onto, {x, y}); }

MapView MapFinder::lookInPhoto(const Points& mine, double turn, const cv::Size& size, int& hope) const {
    // First with a quarter of each drawing's points, those that stand out most: the right map shows by then
    struct Start { size_t drawing; std::vector<Match> matches; int sure; };
    std::vector<Start> starts;
    hope = 0;
    for (size_t i = 0; i < drawings_.size(); ++i) {
        Start start{i, {}, 0};
        compare(mine, drawings_[i].points, 0, drawings_[i].points.looks.size() / 4, start.matches);
        std::set<int> places;                                    // where there is no map, many points look like the same one
        for (const Match& m : start.matches) if (doubtOf(m) < kSure) places.insert(m.which);
        start.sure = int(places.size());
        hope = std::max(hope, start.sure);
        starts.push_back(std::move(start));
    }
    MapView best;
    if (hope < kPromising) return best;
    std::vector<int> agreeing;                                   // for each map, the points that agree on one of its pictures
    for (Start& start : starts) {
        if (start.sure < std::max(kPromising, hope / 4)) continue;
        const Drawing& d = drawings_[start.drawing];
        compare(mine, d.points, d.points.looks.size() / 4, d.points.looks.size(), start.matches);
        MapView view{d.map, d.number, {}, 0};
        view.agreeing = mostAgreedView(pairsOf(mine, d.points, start.matches), turn, size, view.onto);
        if (d.map >= int(agreeing.size())) agreeing.resize(size_t(d.map) + 1, 0);
        agreeing[size_t(d.map)] = std::max(agreeing[size_t(d.map)], view.agreeing);
        if (view.agreeing > best.agreeing) best = view;
    }
    int next = 0;
    for (size_t m = 0; m < agreeing.size(); ++m) if (int(m) != best.map) next = std::max(next, agreeing[m]);
    if (best.agreeing < kEnoughInPhoto || best.agreeing < 2 * next) return {};
    return best;
}

MapView MapFinder::findInPhoto(const cv::Mat& photo, PhotoLook how) const {
    if (photo.empty() || drawings_.empty()) return {};
    const bool glance = how == PhotoLook::Glance;
    // the turns to try beside upright, and what there was to go on in the look before
    struct Turn { double degrees; int hope; };
    std::vector<Turn> turns{{20, 0}, {-20, 0}};
    if (!glance) turns.insert(turns.end(), {{90, 0}, {-90, 0}, {180, 0}});
    double tried = 0;
    for (const double side : {glance ? kGlanceSide : kPhotoSide, kCloserPhotoSide}) {
        const double k = std::min(1.0, side / std::max(photo.cols, photo.rows));
        if (k < kWorthwhile * tried) break;
        tried = k;
        cv::Mat small = photo;
        if (k < 1) cv::resize(photo, small, cv::Size(std::max(1, cvRound(photo.cols * k)), std::max(1, cvRound(photo.rows * k))), 0, 0, cv::INTER_AREA);
        const auto full = [&](MapView view) {
            view.onto = cv::Matx33d(double(photo.cols) / small.cols, 0, 0, 0, double(photo.rows) / small.rows, 0, 0, 0, 1) * view.onto;
            return view;
        };
        const cv::Mat gray = evenGray(small);
        std::vector<cv::KeyPoint> points = standOut(gray, {});
        strongestFirst(points, glance ? kMostPoints / 2 : kMostPoints);
        int hope = 0;
        const MapView upright = lookInPhoto(describe(gray, points), 0, small.size(), hope);
        if (upright.found()) return full(upright);

        // the other turns are described together, which takes little more time than one
        std::vector<cv::KeyPoint> turned;
        std::vector<size_t> ends;
        for (const Turn& turn : turns) {
            const size_t many = std::abs(turn.degrees) > 45 ? std::min(points.size(), kMostPoints / 2) : points.size();      // on its side: rare
            for (size_t i = 0; i < many; ++i) {
                turned.push_back(points[i]);
                turned.back().angle = float(turn.degrees < 0 ? turn.degrees + 360 : turn.degrees);
            }
            ends.push_back(turned.size());
        }
        const Points all = describe(gray, std::move(turned));
        for (size_t t = 0, start = 0; t < turns.size(); start = ends[t++]) {
            const Points mine{{all.at.begin() + long(start), all.at.begin() + long(ends[t])}, {all.looks.begin() + long(start), all.looks.begin() + long(ends[t])}};
            const MapView view = lookInPhoto(mine, turns[t].degrees, small.size(), turns[t].hope);
            if (view.found()) return full(view);
        }
        if (glance) break;
        // closer: only the turn that promised most
        std::stable_sort(turns.begin(), turns.end(), [](const Turn& a, const Turn& b) { return a.hope > b.hope; });
        turns.resize(1);
    }
    return {};
}

} // namespace rp
