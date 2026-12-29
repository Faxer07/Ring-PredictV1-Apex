#include "RingReader.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <opencv2/imgproc.hpp>

namespace rp {

namespace {

const int N = kSheetSide;

// A circle on the sheet, in pixels, and how a plane steps down across it from the inside to the outside
struct Circle {
    double x = 0, y = 0, r = 0;
    double step = 0;                   // the step at the middle one of all the places looked at
    double score = 0;                  // that, weighed against how uneven it is around the circle
    double shown = 0;                  // share of the circle that could be looked at
    double worth() const { return score * std::sqrt(r * shown); }       // the same step on a larger circle is less likely to be chance
};

// ---- The three planes. Each is higher inside its circle than outside.

struct Planes { cv::Mat pale, green, clear; };

Planes planesOf(const cv::Mat& paint) {
    std::vector<cv::Mat> c;                                                        // blue, green, red
    cv::split(paint, c);
    Planes out;
    out.pale = (c[0] + c[1] + c[2]) / 3;
    out.green = c[1] - (c[0] + c[2]) / 2;
    out.clear = (c[0] + c[1]) / 2 - c[2];                                         // clear of the storm's red
    return out;
}

// ---- Circles of a known size

// The places at which circles of one size are judged: a little inside and a little outside, all the way round
class Probe {
public:
    explicit Probe(double r, int most = 240) : r_(r) {
        const int rays = std::clamp(cvRound(CV_PI * r), 48, most);                  // one every other pixel
        const double in[3] = {std::max(2.0, .04 * r), std::max(3.5, .08 * r), std::max(5.0, .13 * r)};
        const double out[3] = {std::max(2.0, .03 * r), std::max(3.5, .055 * r), std::max(5.0, .08 * r)};
        for (int i = 0; i < rays; ++i) {
            const cv::Point2d way(std::cos(2 * CV_PI * i / rays), std::sin(2 * CV_PI * i / rays));
            std::array<cv::Point2d, 6> ray;
            for (size_t k = 0; k < 3; ++k) { ray[k] = way * (r - std::min(in[k], 12.0)); ray[k + 3] = way * (r + std::min(out[k], 9.0)); }
            rays_.push_back(ray);
        }
    }

    Circle judge(const cv::Mat& plane, double x, double y) const {
        Circle c{x, y, r_};
        std::array<float, 240> steps;
        size_t count = 0;
        for (const auto& ray : rays_) {
            float step = 0;
            for (size_t k = 0; k < 6; ++k) {
                const int a = cvRound(x + ray[k].x), b = cvRound(y + ray[k].y);
                const float v = a < 0 || b < 0 || a >= N || b >= N ? std::numeric_limits<float>::quiet_NaN() : plane.ptr<float>(b)[a];
                step += k < 3 ? v : -v;
            }
            if (!std::isnan(step)) steps[count++] = step / 3;
        }
        c.shown = double(count) / double(rays_.size());
        if (c.shown < .2 || count < 14) return c;
        const auto middle = [&] {
            std::nth_element(steps.begin(), steps.begin() + count / 2, steps.begin() + count);
            return double(steps[count / 2]);
        };
        c.step = middle();
        if (c.step <= 0) return c;
        size_t along = 0;                                                          // where the step is there at all
        for (size_t i = 0; i < count; ++i) {
            along += steps[i] > .4 * c.step;
            steps[i] = float(std::abs(steps[i] - c.step));
        }
        c.score = double(along) / double(count) * c.step / (middle() + 2) * std::sqrt(c.shown);
        return c;
    }

private:
    double r_;
    std::vector<std::array<cv::Point2d, 6>> rays_;
};

float between(const cv::Mat& plane, double x, double y) {
    const int a = cvFloor(x), b = cvFloor(y);
    if (a < 0 || b < 0 || a >= N - 1 || b >= N - 1) return std::numeric_limits<float>::quiet_NaN();
    const double s = x - a, t = y - b;
    const float *up = plane.ptr<float>(b), *low = plane.ptr<float>(b + 1);
    return float((up[a] * (1 - s) + up[a + 1] * s) * (1 - t) + (low[a] * (1 - s) + low[a + 1] * s) * t);
}

// Moves a circle onto its edge: the places, one on each ray from its middle, where the plane falls fastest.
// The size stays as it is unless `anySize`.
Circle onEdge(const cv::Mat& plane, Circle c, bool anySize) {
    struct Edge { double cos, sin, off, step; };
    for (int turn = 0; turn < 6; ++turn) {
        const int reach = turn < 2 ? 9 : turn < 4 ? 6 : 4;
        const int rays = std::clamp(cvRound(2 * c.r), 60, 360);
        std::vector<Edge> edges;
        std::vector<double> v(size_t(2 * reach + 7));
        for (int i = 0; i < rays; ++i) {
            const double cos = std::cos(2 * CV_PI * i / rays), sin = std::sin(2 * CV_PI * i / rays);
            bool known = true;
            for (size_t k = 0; k < v.size() && known; ++k) {
                const double at = c.r + double(k) - reach - 3;
                v[k] = between(plane, c.x + at * cos, c.y + at * sin);
                known = !std::isnan(v[k]);
            }
            if (!known) continue;
            const auto fall = [&](size_t k) { return (v[k - 3] + v[k - 2] + v[k - 1] - v[k + 1] - v[k + 2] - v[k + 3]) / 3; };
            size_t best = 3;
            for (size_t k = 4; k + 3 < v.size(); ++k) if (fall(k) > fall(best)) best = k;
            if (fall(best) < 4) continue;
            double off = double(best) - reach - 3;
            if (best > 3 && best + 4 < v.size()) {                                 // the top of the parabola through three of them
                const double before = fall(best - 1), after = fall(best + 1), bend = before - 2 * fall(best) + after;
                if (std::abs(bend) > 1e-9) off += std::clamp(.5 * (before - after) / bend, -.5, .5);
            }
            edges.push_back({cos, sin, off, fall(best)});
        }
        if (edges.size() < 12) break;
        // a shift of the middle and a change of the radius that bring the circle to these places; places that stay
        // far off (a name, a coast, another circle) lose their say
        cv::Vec3d move(0, 0, 0);
        for (int round = 0; round < 8; ++round) {
            cv::Matx33d a = cv::Matx33d::eye();
            cv::Vec3d b(0, 0, 0);
            if (!anySize) a(2, 2) = 1e9;
            for (const Edge& e : edges) {
                const cv::Vec3d f(e.cos, e.sin, 1);
                const double left = e.off - move.dot(f), t = left / 2.5;
                const double w = (round == 0 ? 1 / (1 + std::abs(left)) : std::abs(t) < 1 ? (1 - t * t) * (1 - t * t) : 0) * std::min(e.step, 30.0);
                for (int p = 0; p < 3; ++p) {
                    b[p] += w * f[p] * e.off;
                    for (int q = 0; q < 3; ++q) a(p, q) += w * f[p] * f[q];
                }
            }
            move = a.solve(b, cv::DECOMP_CHOLESKY);
        }
        c.x += std::clamp(move[0], -double(reach), double(reach));
        c.y += std::clamp(move[1], -double(reach), double(reach));
        c.r += std::clamp(move[2], -double(reach), double(reach));
        if (turn >= 3 && cv::norm(move) < .02) break;
    }
    return Probe(c.r).judge(plane, c.x, c.y);
}

// How much of a circle's step falls within a few pixels: about 1 for a painted edge, far less where a plane only
// slopes, as light on a screen does
const double kEdge = .55;
double edgeOf(const cv::Mat& plane, const Circle& c) {
    if (c.step <= 0) return 0;
    std::vector<float> steps;
    const int rays = std::clamp(cvRound(CV_PI * c.r), 48, 240);
    for (int i = 0; i < rays; ++i) {
        const double cos = std::cos(2 * CV_PI * i / rays), sin = std::sin(2 * CV_PI * i / rays);
        const float step = between(plane, c.x + (c.r - 3.5) * cos, c.y + (c.r - 3.5) * sin) - between(plane, c.x + (c.r + 3.5) * cos, c.y + (c.r + 3.5) * sin);
        if (!std::isnan(step)) steps.push_back(step);
    }
    if (steps.size() < 14) return 0;
    std::nth_element(steps.begin(), steps.begin() + long(steps.size() / 2), steps.end());
    return steps[steps.size() / 2] / c.step;
}

struct Area { double x = 0, y = 0, within = 1e9; };                                 // where the middle of a circle may be

// The best circles of radius `r` with their middle on the map and in `area`
std::vector<Circle> circlesOf(const cv::Mat& plane, double r, const Area& area, size_t most) {
    const Probe rough(r, 72), fine(r);
    std::vector<Circle> seen, best;
    const double apart = std::clamp(.06 * r, 2.5, 5.0);
    const auto allowed = [&](double x, double y) { return x >= 0 && y >= 0 && x <= N && y <= N && std::hypot(x - area.x, y - area.y) <= area.within; };
    for (double y = 0; y <= N; y += apart)
        for (double x = 0; x <= N; x += apart) {
            if (!allowed(x, y)) continue;
            const Circle c = rough.judge(plane, x, y);
            if (c.score > .35 && c.step > 2) seen.push_back(c);
        }
    const auto better = [](const Circle& a, const Circle& b) { return a.score > b.score; };
    std::sort(seen.begin(), seen.end(), better);
    for (const Circle& c : seen) {
        if (best.size() == most) break;
        if (std::none_of(best.begin(), best.end(), [&](const Circle& b) { return std::hypot(c.x - b.x, c.y - b.y) < std::max(10.0, .2 * r); })) best.push_back(c);
    }
    for (Circle& c : best) {
        c = fine.judge(plane, c.x, c.y);
        for (const double far : {3.0, 1.5, .7, .35})
            for (bool moved = true; moved;) {
                moved = false;
                const Circle from = c;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!allowed(from.x + dx * far, from.y + dy * far)) continue;
                        const Circle to = fine.judge(plane, from.x + dx * far, from.y + dy * far);
                        if (to.score > c.score + 1e-6) { c = to; moved = true; }
                    }
            }
        c = onEdge(plane, c, false);
    }
    std::sort(best.begin(), best.end(), better);
    return best;
}

bool touches(const cv::Mat& covered, const Circle& c) {
    cv::Mat disc = cv::Mat::zeros(N, N, CV_8U);
    cv::circle(disc, {cvRound(c.x), cvRound(c.y)}, cvRound(c.r), 255, cv::FILLED);
    return cv::countNonZero(disc & covered) > 0;
}

// ---- The storm

// The circle the storm starts at, of whatever size it has at this moment: the one that parts the map best into a red
// outside and a clear inside. Radius 0 when there is no storm on the sheet.
Circle stormCircle(const cv::Mat& clear) {
    // the plane in cells of 8 by 8 pixels: the storm lies over areas, a red roof does not
    const int side = 8;
    std::vector<cv::Vec3d> cells;                                                  // x, y and how clear
    for (int j = 0; j < N; j += side)
        for (int i = 0; i < N; i += side) {
            double sum = 0;
            int count = 0;
            for (int y = j; y < j + side; ++y) {
                const float* row = clear.ptr<float>(y);
                for (int x = i; x < i + side; ++x) if (!std::isnan(row[x])) { sum += std::clamp(double(row[x]), -120.0, 40.0); ++count; }
            }
            if (count >= side * side / 2) cells.push_back({i + side / 2.0, j + side / 2.0, sum / count});
        }
    if (cells.size() < 200) return {};
    double all = 0;
    for (const cv::Vec3d& c : cells) all += c[2];

    Circle best;
    double most = 0;
    const auto attempt = [&](double x, double y) {                                 // every radius around one middle
        const int bin = 3, bins = 2 * N / bin;
        std::vector<cv::Vec2d> at(size_t(bins), cv::Vec2d(0, 0));
        for (const cv::Vec3d& c : cells) at[size_t(std::min(bins - 1, int(std::hypot(c[0] - x, c[1] - y) / bin)))] += cv::Vec2d(1, c[2]);
        double inside = 0, sum = 0;
        for (int k = 0; k + 1 < bins; ++k) {
            inside += at[size_t(k)][0];
            sum += at[size_t(k)][1];
            const double outside = double(cells.size()) - inside;
            if (inside < 3 || outside < 12) continue;
            const double gap = sum / inside - (all - sum) / outside;
            const double parted = inside * outside * gap * gap;
            if (gap > 0 && parted > most) { most = parted; best = {x, y, double((k + 1) * bin)}; }
        }
    };
    for (int y = 0; y <= N; y += 16) for (int x = 0; x <= N; x += 16) attempt(x, y);
    if (most <= 0) return {};
    for (const int far : {8, 4, 2}) {
        const Circle from = best;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) attempt(from.x + dx * far, from.y + dy * far);
    }

    // Is it a storm? The outside has to be red, not only less clear than one pale place; both sides even, and a clear
    // step between them.
    double in = 0, out = 0, inside = 0, right = 0, rightIn = 0;
    const auto isInside = [&](const cv::Vec3d& c) { return std::hypot(c[0] - best.x, c[1] - best.y) <= best.r; };
    for (const cv::Vec3d& c : cells) { if (isInside(c)) { in += c[2]; ++inside; } else out += c[2]; }
    const double outside = double(cells.size()) - inside;
    in /= inside;
    out /= outside;
    for (const cv::Vec3d& c : cells) { if (isInside(c)) rightIn += c[2] > (in + out) / 2; else right += c[2] <= (in + out) / 2; }
    if (out > -14 || in - out < 14 || rightIn < .85 * inside || right < .85 * outside) return {};
    return onEdge(clear, best, true);
}

// The paint without the storm's. On its side of the circle the storm lets less of the map show through, so the map is
// matched there by itself, and it lies evenly over it: that is taken off, so that no step is left at its edge.
cv::Mat withoutStorm(const MapSheet& sheet, const Circle& storm) {
    cv::Mat share(N, N, CV_32F);                                                   // how much of the storm there is: its edge is 3 pixels soft
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) share.ptr<float>(y)[x] = float(std::clamp((std::hypot(x - storm.x, y - storm.y) - storm.r) / 3 + .5, 0.0, 1.0));
    std::vector<cv::Mat> clear, red;
    cv::split(paintOver(sheet, share == 0), clear);
    cv::split(paintOver(sheet, share == 1), red);
    const Probe edge(storm.r);
    for (size_t c = 0; c < 3; ++c) {
        clear[c] = clear[c].mul(1 - share) + red[c].mul(share);
        clear[c] += edge.judge(clear[c], storm.x, storm.y).step * share;
    }
    cv::Mat out;
    cv::merge(clear, out);
    return out;
}

// The paint without what changes slowly over the sheet: light that lies on the screen in a photo
cv::Mat withoutLight(const cv::Mat& paint) {
    const int part = 4;                                                            // measured on a smaller copy: it is smooth anyway
    const double sigma = 25.0 / part;
    cv::Mat clean = paint.clone(), known(N, N, CV_32F), slow, share;
    for (int y = 0; y < N; ++y) {
        cv::Vec3f* row = clean.ptr<cv::Vec3f>(y);
        float* there = known.ptr<float>(y);
        for (int x = 0; x < N; ++x) {
            there[x] = std::isnan(row[x][0]) ? 0.f : 1.f;
            if (!there[x]) row[x] = {0, 0, 0};
        }
    }
    cv::resize(clean, slow, {N / part, N / part}, 0, 0, cv::INTER_AREA);
    cv::resize(known, share, {N / part, N / part}, 0, 0, cv::INTER_AREA);
    cv::GaussianBlur(slow, slow, {}, sigma, sigma, cv::BORDER_REPLICATE);
    cv::GaussianBlur(share, share, {}, sigma, sigma, cv::BORDER_REPLICATE);
    for (int y = 0; y < slow.rows; ++y) for (int x = 0; x < slow.cols; ++x) slow.ptr<cv::Vec3f>(y)[x] /= std::max(share.ptr<float>(y)[x], 1e-3f);
    cv::resize(slow, slow, {N, N}, 0, 0, cv::INTER_LINEAR);
    return paint - slow;                                                           // what is not known stays not known
}

} // namespace

std::vector<DetectedRing> readRings(const MapSheet& sheet, const std::vector<std::array<double, 5>>& sizes) {
    std::vector<DetectedRing> out;
    if (sheet.colors.empty() || sizes.empty()) return out;
    cv::Mat paint = paintOver(sheet);
    const Circle storm = stormCircle(planesOf(paint).clear);
    if (storm.r > 0) paint = withoutStorm(sheet, storm);
    if (sheet.photo) paint = withoutLight(paint);
    const Planes planes = planesOf(paint);
    const bool wholeMap = sheet.shown.width > .93;

    struct Found { Circle circle; int n = 0; const std::array<double, 5>* size = nullptr; };
    const auto radius = [](const std::array<double, 5>& size, int n) { return size[size_t(n - 1)] * N; };

    // The pale ring. The storm is at the ring before it, or on its way from there.
    Found next;
    for (const auto& size : sizes)
        for (int n = 1; n <= 4; ++n) {
            const double r = radius(size, n);
            Area area;
            if (storm.r > 0) {
                const double loose = .03 + .2 * std::max(0.0, .8 - storm.shown);       // how far off the storm's radius may be
                if (storm.r < r * (1 - loose) || (n > 1 && storm.r > radius(size, n - 1) * (1 + loose) + 5)) continue;
                if (storm.r < .6 * N) area = {storm.x, storm.y, std::max(6.0, 1.1 * (storm.r - r) + 6)};
            } else if (wholeMap && n > 1) continue;                                    // without a storm on the map there is only Ring 1
            for (Circle c : circlesOf(planes.pale, r, area, 4)) {
                if (c.score < 1 || c.step < 5) continue;
                if (storm.r <= 0 && n > 1 && c.shown < .7) continue;                   // an arc alone may belong to a ring of another size
                double least = 1e9, most = 0;                                          // pale, not colored: it shows in all three colors
                for (int k = 0; k < 3; ++k) {
                    cv::Mat color;
                    cv::extractChannel(paint, color, k);
                    const double step = Probe(r).judge(color, c.x, c.y).step;
                    least = std::min(least, step);
                    most = std::max(most, step);
                }
                if (least < .35 * most) continue;
                if (sheet.photo && edgeOf(planes.pale, c) < kEdge) continue;
                if (c.worth() > next.circle.worth()) next = {c, n, &size};
            }
        }

    // The storm stands still at a ring, or is between two
    Found closed;
    if (storm.r > 0)
        for (const auto& size : sizes)
            for (int n = 1; n <= 4; ++n) {
                if (next.n && (&size != next.size || (n != next.n - 1 && n != next.n))) continue;
                const double share = storm.r / radius(size, n);
                if (share < .985 || share > 1.045) continue;
                if (!closed.n || std::abs(share - 1.01) < std::abs(storm.r / radius(*closed.size, closed.n) - 1.01)) closed = {storm, n, &size};
            }

    const auto add = [&](RingKind kind, const Found& f) {
        out.push_back({kind, f.n, (f.circle.x + .5) / N, (f.circle.y + .5) / N, (*f.size)[size_t(f.n - 1)], f.circle.score});
    };
    if (closed.n) add(RingKind::Closed, closed);
    if (next.n && next.n != closed.n) add(RingKind::Next, next);

    // The green ring lies inside the newest of the others. Before Ring 1 is shown it can be the only one: then it is Ring 2.
    const Found newest = next.n ? next : closed;
    Area area;
    if (newest.n) area = {newest.circle.x, newest.circle.y, 1.06 * (radius(*newest.size, newest.n) - radius(*newest.size, newest.n + 1)) + 3};
    if (newest.n ? newest.n < 4 : wholeMap && storm.r <= 0) {
        Found revealed{{}, newest.n ? newest.n + 1 : 2, nullptr};
        for (const auto& size : sizes) {
            if (newest.n && &size != newest.size) continue;
            for (const Circle& c : circlesOf(planes.green, radius(size, revealed.n), area, 3))
if (c.score >= 1 && c.step >= 4 && c.score > revealed.circle.score && (!sheet.photo || edgeOf(planes.green, c) >= kEdge)) { revealed.circle = c; revealed.size = &size; }
        }
        if (revealed.size) add(RingKind::Revealed, revealed);
    }
    if (out.size() == 1 && closed.n && touches(sheet.covered, closed.circle)) out.clear();
    return out;
}

} // namespace rp
