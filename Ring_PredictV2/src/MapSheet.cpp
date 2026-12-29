#include "MapSheet.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <opencv2/imgproc.hpp>

namespace rp {

namespace {

const int N = kSheetSide;
const float kUnknown = std::numeric_limits<float>::quiet_NaN();

cv::Mat grayOf(const cv::Mat& bgr) {
    cv::Mat gray, out;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
    gray.convertTo(out, CV_32F);
    return out;
}

// Blurs what is known of a plane; what is not known has no say. `known`: 1 or 0 per pixel (CV_32F), empty for all of it
cv::Mat smooth(const cv::Mat& plane, const cv::Mat& known, double sigma) {
    cv::Mat out;
    if (known.empty()) {
        cv::GaussianBlur(plane, out, {}, sigma, sigma, cv::BORDER_REPLICATE);
        return out;
    }
    cv::Mat share;
    cv::GaussianBlur(plane.mul(known), out, {}, sigma, sigma, cv::BORDER_REPLICATE);
    cv::GaussianBlur(known, share, {}, sigma, sigma, cv::BORDER_REPLICATE);
    out /= cv::max(share, 1e-3);
    return out;
}

// Fine detail, as strong in a dark or washed-out place as in a bright one, and next to nothing where a picture is flat
cv::Mat textureOf(const cv::Mat& gray, const cv::Mat& known) {
    cv::Mat fine = smooth(gray, known, 1) - smooth(gray, known, 4);
    cv::Mat strength;
    cv::sqrt(smooth(fine.mul(fine), known, 6) + 4, strength);
    fine /= strength;
    return cv::min(cv::max(fine, -2), 2);
}

struct Cut {
    cv::Mat colors;                    // 8-bit BGR
    cv::Mat known, inside;             // 1 or 0 (CV_32F): what comes from the picture; the same with the holes counted in
};

// The square out of the picture, laid flat
Cut cutOut(const cv::Mat& bgr, const cv::Mat& holes, const cv::Rect2d& square) {
    Cut out;
    cv::Rect part(cv::Point(cvFloor(square.x) - 4, cvFloor(square.y) - 4), cv::Point(cvCeil(square.br().x) + 4, cvCeil(square.br().y) + 4));
    part &= cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (part.empty()) return out;
    cv::Mat colors = bgr(part), clear(part.size(), CV_8U, cv::Scalar(255));
    if (!holes.empty()) clear.setTo(0, holes(part));
    cv::Rect2d at(square.x - part.x, square.y - part.y, square.width, square.height);

    // A map larger than the sheet is averaged down first, so that no detail turns into noise
    const cv::Size small(std::max(1, cvRound(part.width * std::min(1.0, N / square.width))), std::max(1, cvRound(part.height * std::min(1.0, N / square.height))));
    if (small != part.size()) {
        const double kx = double(small.width) / part.width, ky = double(small.height) / part.height;
        cv::Mat a, b;
        cv::resize(colors, a, small, 0, 0, cv::INTER_AREA);
        cv::resize(clear, b, small, 0, 0, cv::INTER_AREA);
        colors = a;
        clear = b;
        at = {at.x * kx, at.y * ky, at.width * kx, at.height * ky};
    }
    const cv::Matx23d where(at.width / N, 0, at.x + .5 * at.width / N - .5, 0, at.height / N, at.y + .5 * at.height / N - .5);
    const auto laid = [&](const cv::Mat& from, int border) {
        cv::Mat to;
        cv::warpAffine(from, to, where, {N, N}, cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, border, cv::Scalar(0));
        return to;
    };
    const auto mask = [&](const cv::Mat& from) {
        cv::Mat ones;
        cv::Mat(laid(from, cv::BORDER_CONSTANT) > 250).convertTo(ones, CV_32F, 1.0 / 255);
        return ones;
    };
    out.colors = laid(colors, cv::BORDER_REPLICATE);
    out.known = mask(clear);
    out.inside = mask(cv::Mat(small, CV_8U, cv::Scalar(255)));
    return out;
}

// Where between three neighboring values the top lies, from -.5 to .5
double topBetween(double before, double top, double after) {
    const double bend = before - 2 * top + after;
    return std::abs(bend) < 1e-9 ? 0 : std::clamp(.5 * (before - after) / bend, -.5, .5);
}

// How far the sheet lies beside the map's picture, measured on blocks all over it, corrected in `square`:
// a shift and a change of size, for each axis. False when too little of the map shows to measure it.
bool settle(const cv::Mat& mine, const cv::Mat& reference, const cv::Mat& known, cv::Rect2d& square) {
    const int block = 64, reach = 5;
    struct Sums { double at = 0, atAt = 0, off = 0, atOff = 0; } across, down;
    double weights = 0;
    int used = 0;
    for (int y = block / 2; y + block + reach <= N; y += block / 2)
        for (int x = block / 2; x + block + reach <= N; x += block / 2) {
            const cv::Rect around(x - reach, y - reach, block + 2 * reach, block + 2 * reach);
            if (cv::countNonZero(known(around)) < around.area()) continue;
            cv::Mat fit;
            cv::matchTemplate(mine(around), reference(cv::Rect(x, y, block, block)), fit, cv::TM_CCORR_NORMED);
            double best = 0;
            cv::Point at;
            cv::minMaxLoc(fit, nullptr, &best, nullptr, &at);
            if (best < .25 || at.x == 0 || at.y == 0 || at.x == 2 * reach || at.y == 2 * reach) continue;
            const double dx = at.x - reach + topBetween(fit.at<float>(at.y, at.x - 1), best, fit.at<float>(at.y, at.x + 1));
            const double dy = at.y - reach + topBetween(fit.at<float>(at.y - 1, at.x), best, fit.at<float>(at.y + 1, at.x));
            const double w = best * best, cx = x + block / 2.0, cy = y + block / 2.0;
            weights += w;
            across.at += w * cx; across.atAt += w * cx * cx; across.off += w * dx; across.atOff += w * cx * dx;
            down.at += w * cy; down.atAt += w * cy * cy; down.off += w * dy; down.atOff += w * cy * dy;
            ++used;
        }
    if (used < 4) return false;
    // a point at q on the map lies at q + grow * q + shift on the sheet
    const auto correct = [weights](const Sums& s, double& start, double& length) {
        const double spread = weights * s.atAt - s.at * s.at;
        const double grow = spread > 1e-6 ? (weights * s.atOff - s.at * s.off) / spread : 0;
        const double shift = (s.off - grow * s.at) / weights;
        start += shift * length / N;
        length *= 1 + grow;
    };
    correct(across, square.x, square.width);
    correct(down, square.y, square.height);
    return true;
}

// Correlation of two textures over what is known: 1 for the same picture, 0 for two that have nothing in common
double agreement(const cv::Mat& a, const cv::Mat& b, const cv::Mat& known) {
    const cv::Mat mine = a.mul(known), other = b.mul(known);
    return mine.dot(other) / std::sqrt(mine.dot(mine) * other.dot(other) + 1);
}

const double kLeast = .18;             // detail that agrees less well than this speaks against the map

// The part of the map that shows. The game's map panel is a square and the map in it can be zoomed in, so this is the
// square in which the picture's detail agrees with the map's and beyond which it does not.
cv::Rect partShown(const cv::Mat& mine, const cv::Mat& reference, const Cut& cut) {
    // for and against, first in cells: how well a cell's detail agrees, counting less where there is little of it
    const int cell = 16, cells = N / cell;
    cv::Mat vote(cells, cells, CV_64F, cv::Scalar(0));
    const cv::Mat a = mine.mul(cut.known), b = reference.mul(cut.known);
    for (int j = 0; j < cells; ++j)
        for (int i = 0; i < cells; ++i) {
            const cv::Rect r(i * cell, j * cell, cell, cell);
            const double count = cv::sum(cut.known(r))[0];
            if (count < cell * cell / 2) continue;                                   // hidden, or beyond the edge of the picture: no vote
            const double both = a(r).dot(b(r)) / count, most = std::sqrt(a(r).dot(a(r)) * b(r).dot(b(r))) / count;
            vote.at<double>(j, i) = (both - kLeast * most) * std::min(1.0, 2 * most) - .004;
        }
    cv::Mat total;
    cv::integral(vote, total, CV_64F);
    const auto inside = [](const cv::Mat& sums, const cv::Rect& r) {
        return sums.at<double>(r.y, r.x) + sums.at<double>(r.br().y, r.br().x) - sums.at<double>(r.y, r.br().x) - sums.at<double>(r.br().y, r.x);
    };
    cv::Rect best(0, 0, cells, cells);
    double most = inside(total, best);
    for (int side = 2; side < cells; ++side)
        for (int y = 0; y + side <= cells; ++y)
            for (int x = 0; x + side <= cells; ++x) {
                const cv::Rect r(x, y, side, side);
                const double sum = inside(total, r);
                if (sum > most) { most = sum; best = r; }
            }
    best = {best.x * cell, best.y * cell, best.width * cell, best.height * cell};

    // then pixel by pixel
    const cv::Mat product = a.mul(b);
    cv::Mat fine = product - kLeast * cv::abs(product) - .02 * cut.known;
    cv::integral(fine, total, CV_64F);
    most = inside(total, best);
    for (int step = cell; step >= 1; step /= 2)
        for (bool moved = true; moved;) {
            moved = false;
            const cv::Rect from = best;
            for (int grow = -step; grow <= step; grow += step)
                for (int dy = -step; dy <= step; dy += step)
                    for (int dx = -step; dx <= step; dx += step) {
                        const cv::Rect r(from.x + dx, from.y + dy, from.width + grow, from.height + grow);
                        if (r.x < 0 || r.y < 0 || r.width < 2 * cell || r.br().x > N || r.br().y > N) continue;
                        const double sum = inside(total, r);
                        if (sum > most + 1e-6) { most = sum; best = r; moved = true; }
                    }
        }
    return best;
}

// Whether the whole map can be there. The edge of the panel is not to be seen where it lies under a hole or where the
// map is open sea; then nothing beside `part` speaks against the map going on to its own edge.
bool wholeMapFits(const cv::Mat& mine, const cv::Mat& reference, const Cut& cut, const cv::Rect& part) {
    if (cv::mean(cut.inside)[0] < .97) return false;                                 // it reaches past the picture
    cv::Mat beside = cut.known.clone();
    beside(part).setTo(0);
    const cv::Mat a = mine.mul(beside), b = reference.mul(beside);
    return a.dot(b) - kLeast * std::sqrt(a.dot(a) * b.dot(b)) >= -.02 * cv::sum(beside)[0];
}

// The rest is the same for every sheet: which part of the map shows, how well it agrees, and the colors to compare
void finish(MapSheet& out, const Cut& cut, const cv::Mat& texture, const MapDrawing& drawing) {
    cv::Rect shown = partShown(texture, drawing.texture, cut);
    if (shown.width > .95 * N || wholeMapFits(texture, drawing.texture, cut, shown)) shown = {0, 0, N, N};
    out.shown = cv::Rect2d(double(shown.x) / N, double(shown.y) / N, double(shown.width) / N, double(shown.height) / N);

    // what lies right at the edge of the panel is mixed with what is beside it
    const int left = shown.x ? 2 : 0, top = shown.y ? 2 : 0, right = shown.br().x < N ? 2 : 0, bottom = shown.br().y < N ? 2 : 0;
    cv::Mat part = cv::Mat::zeros(N, N, CV_32F);
    part(cv::Rect(shown.x + left, shown.y + top, shown.width - left - right, shown.height - top - bottom)).setTo(1);
    const cv::Mat known = cut.known.mul(part);
    const cv::Mat inside = cut.inside.mul(part);
    out.covered = inside > known;
    out.hidden = double(cv::countNonZero(out.covered)) / std::max(1, cv::countNonZero(inside));
    out.strength = agreement(texture, drawing.texture, known);
    out.known = known;
    out.flat = cut.colors;
    const auto smoothed = [](const cv::Mat& bgr, const cv::Mat& from, double sigma) {
        std::vector<cv::Mat> c;
        cv::split(bgr, c);
        for (cv::Mat& plane : c) {
            plane.convertTo(plane, CV_32F);
            plane = smooth(plane, from, sigma);
        }
        cv::Mat all;
        cv::merge(c, all);
        return all;
    };
    out.colors = smoothed(cut.colors, cut.known, .8);
    out.map = smoothed(drawing.colors, {}, 1);
}

// ---- Photos

// How the sheet still lies beside the map's picture, as a bend that changes slowly over the sheet: for each axis
// a + bx + cy + dxx + exy + fyy, with x and y from -1 to 1
struct Bend {
    cv::Matx<double, 6, 2> by = cv::Matx<double, 6, 2>::zeros();
    static cv::Vec<double, 6> terms(double x, double y) { return {1, x, y, x * x, x * y, y * y}; }
    cv::Point2d at(double px, double py) const {
        const cv::Vec<double, 6> t = terms(2 * px / N - 1, 2 * py / N - 1);
        cv::Point2d p;
        for (int k = 0; k < 6; ++k) { p.x += t[k] * by(k, 0); p.y += t[k] * by(k, 1); }
        return p;
    }
};

// Measures the bend on blocks all over the sheet and adds it to `bend`. False when too little shows to measure it.
bool measureBend(const cv::Mat& mine, const cv::Mat& reference, const cv::Mat& known, int reach, Bend& bend) {
    const int block = 56, step = 28;
    struct Seen { cv::Vec<double, 6> t; cv::Point2d off; double weight; };
    std::vector<Seen> seen;
    for (int y = reach; y + block + reach <= N; y += step)
        for (int x = reach; x + block + reach <= N; x += step) {
            const cv::Rect around(x - reach, y - reach, block + 2 * reach, block + 2 * reach);
            if (cv::countNonZero(known(around)) < around.area()) continue;
            cv::Mat fit;
            cv::matchTemplate(mine(around), reference(cv::Rect(x, y, block, block)), fit, cv::TM_CCORR_NORMED);
            double best = 0;
            cv::Point at;
            cv::minMaxLoc(fit, nullptr, &best, nullptr, &at);
            if (best < .25 || at.x == 0 || at.y == 0 || at.x == 2 * reach || at.y == 2 * reach) continue;
            const cv::Point2d off(at.x - reach + topBetween(fit.at<float>(at.y, at.x - 1), best, fit.at<float>(at.y, at.x + 1)),
                                  at.y - reach + topBetween(fit.at<float>(at.y - 1, at.x), best, fit.at<float>(at.y + 1, at.x)));
            seen.push_back({Bend::terms(2 * (x + block / 2.0) / N - 1, 2 * (y + block / 2.0) / N - 1), off, best * best});
        }
    if (seen.size() < 12) return false;
    cv::Matx<double, 6, 2> found = cv::Matx<double, 6, 2>::zeros();
    for (int round = 0; round < 8; ++round) {                    // blocks that disagree with the others lose their say
        cv::Matx<double, 6, 6> a = cv::Matx<double, 6, 6>::zeros();
        cv::Matx<double, 6, 2> b = cv::Matx<double, 6, 2>::zeros();
        for (const Seen& s : seen) {
            cv::Point2d left = s.off;
            for (int k = 0; k < 6; ++k) { left.x -= s.t[k] * found(k, 0); left.y -= s.t[k] * found(k, 1); }
            const double t = cv::norm(left) / (round < 3 ? reach : 2.0);
            const double w = round == 0 ? s.weight : t < 1 ? s.weight * (1 - t * t) * (1 - t * t) : 0;
            for (int p = 0; p < 6; ++p) {
                b(p, 0) += w * s.t[p] * s.off.x;
                b(p, 1) += w * s.t[p] * s.off.y;
                for (int q = 0; q < 6; ++q) a(p, q) += w * s.t[p] * s.t[q];
            }
        }
        // the parts that bend are held back a little: where only a corner of the map shows they could run away
        for (int p = 0; p < 6; ++p) a(p, p) += p < 3 ? 1e-6 : .3;
        if (!cv::solve(a, b, found, cv::DECOMP_CHOLESKY)) return false;
    }
    bend.by += found;
    return true;
}

// Where light on the screen, or a photo that is too bright, has left nothing but white: larger places in which two of
// the three colors are at their limit. Names and marks on the map are white as well, but thin.
cv::Mat burntOut(const cv::Mat& bgr) {
    std::vector<cv::Mat> c;
    cv::split(bgr, c);
    cv::Mat low, high, second;
    cv::min(c[0], c[1], low);
    cv::max(c[0], c[1], high);
    cv::min(high, c[2], high);
    cv::max(low, high, second);
    cv::Mat out = second >= 250;
    cv::morphologyEx(out, out, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_ELLIPSE, {9, 9}));
    cv::dilate(out, out, cv::getStructuringElement(cv::MORPH_ELLIPSE, {13, 13}));
    return out;
}

// The map out of a photo, laid flat along the view and the bend
Cut cutOut(const cv::Mat& photo, const cv::Matx33d& onto, const Bend& bend) {
    Cut out;
    cv::Mat ax(N, N, CV_32F), ay(N, N, CV_32F);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const cv::Point2d off = bend.at(x + .5, y + .5);
            const cv::Vec3d q = onto * cv::Vec3d((x + .5 + off.x) / N, (y + .5 + off.y) / N, 1);
            const bool ahead = q[2] > 1e-6;
            ax.at<float>(y, x) = ahead ? float(q[0] / q[2] - .5) : -1e4f;
            ay.at<float>(y, x) = ahead ? float(q[1] / q[2] - .5) : -1e4f;
        }
    cv::remap(photo, out.colors, ax, ay, cv::INTER_LINEAR, cv::BORDER_REPLICATE);
    out.known = cv::Mat(N, N, CV_32F);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float u = ax.at<float>(y, x), v = ay.at<float>(y, x);
            out.known.at<float>(y, x) = u >= 1 && v >= 1 && u <= float(photo.cols - 2) && v <= float(photo.rows - 2) ? 1.f : 0.f;
        }
    out.inside = out.known.clone();
    out.known.setTo(0, burntOut(out.colors));
    return out;
}

} // namespace

MapDrawing::MapDrawing(const cv::Mat& bgr) : colors(bgr), texture(textureOf(grayOf(bgr), {})) {}

MapSheet layFlat(const cv::Mat& bgr, const cv::Mat& holes, const cv::Rect2d& square, const MapDrawing& drawing) {
    MapSheet out;
    out.square = square;
    Cut cut;
    cv::Mat texture;
    for (int turn = 0;; ++turn) {
        cut = cutOut(bgr, holes, out.square);
        if (cut.colors.empty()) return out;
        texture = textureOf(grayOf(cut.colors), cut.known);
        if (turn == 2 || !settle(texture, drawing.texture, cut.known, out.square)) break;
    }
    finish(out, cut, texture, drawing);
    return out;
}

MapSheet layFlat(const cv::Mat& photo, const cv::Matx33d& onto, const MapDrawing& drawing) {
    MapSheet out;
    out.photo = true;
    const auto at = [&onto](double x, double y) { const cv::Vec3d q = onto * cv::Vec3d(x, y, 1); return cv::Point2d(q[0] / q[2], q[1] / q[2]); };
    const cv::Point2d corners[4] = {at(0, 0), at(1, 0), at(1, 1), at(0, 1)};
    cv::Point2d least = corners[0], most = corners[0];
    double area = 0;
    for (int i = 0; i < 4; ++i) {
        least = {std::min(least.x, corners[i].x), std::min(least.y, corners[i].y)};
        most = {std::max(most.x, corners[i].x), std::max(most.y, corners[i].y)};
        area += corners[i].cross(corners[(i + 1) % 4]) / 2;
    }
    out.square = cv::Rect2d(least, most);

    // A map larger than the sheet is averaged down first, so that the screen's own pixels do not turn into noise
    cv::Mat small = photo;
    cv::Matx33d view = onto;
    const double k = N / std::sqrt(std::max(std::abs(area), 1.0));
    if (k < 1) {
        cv::resize(photo, small, cv::Size(std::max(1, cvRound(photo.cols * k)), std::max(1, cvRound(photo.rows * k))), 0, 0, cv::INTER_AREA);
        view = cv::Matx33d(double(small.cols) / photo.cols, 0, 0, 0, double(small.rows) / photo.rows, 0, 0, 0, 1) * onto;
    }
    Bend bend;
    Cut cut;
    cv::Mat texture;
    for (const int reach : {9, 5, 4, 0}) {
        cut = cutOut(small, view, bend);
        if (cv::countNonZero(cut.known) < N * N / 25) return out;
        texture = textureOf(grayOf(cut.colors), cut.known);
        if (!reach || !measureBend(texture, drawing.texture, cut.known, reach, bend)) break;
    }
    finish(out, cut, texture, drawing);
    return out;
}

// The game paints evenly over the map, which leaves its fine detail as it is, only fainter. So the detail tells how much
// of the map to take away, for each color.
cv::Mat paintOver(const MapSheet& sheet, const cv::Mat& where) {
    std::vector<cv::Mat> mine, map;
    cv::split(sheet.colors, mine);
    cv::split(sheet.map, map);
    for (size_t c = 0; c < 3; ++c) {
        const cv::Mat a = mine[c] - smooth(mine[c], sheet.known, 4), b = map[c] - smooth(map[c], {}, 4);
        cv::Mat plain;                                                                // names and marks have no say in it
        cv::Mat(cv::abs(a) < 40).convertTo(plain, CV_32F, 1.0 / 255);
        plain = plain.mul(sheet.known);
        if (!where.empty()) plain.setTo(0, where == 0);
        const double share = std::clamp(a.dot(b.mul(plain)) / (b.dot(b.mul(plain)) + 1), 0.0, 1.3);
        mine[c] -= share * map[c];
        mine[c].setTo(kUnknown, sheet.known == 0);
    }
    cv::Mat out;
    cv::merge(mine, out);
    return out;
}

} // namespace rp
