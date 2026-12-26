#include "MapDetector.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <opencv2/imgproc.hpp>

namespace rp {
namespace {

// The numbers below are V1's (photo.js). The pictures they were tuned on are real screenshots, which this
// repository does not hold, so they are kept exactly.
const int kSide = 512;                 // map pictures are compared at this size
const int kShot = 640;                 // screenshots are read at this size (long side)
const double kFrom = .22, kMiddle = .54, kTo = 1.9, kStep = 1.055;   // sizes searched: screenshot width in map widths
const double kClear = 26;              // a rough fit this strong ends the search early
// Additions to V1
const double kFarTo = 6.5;             // the wider search goes up to here: a map a sixth as wide as the picture
const double kFarFloor = 10;           // rough fits weaker than this are not worth a closer look (pictures without a map give 11 to 17)
const double kEvidence = 40;           // least agreement times the square root of the map pixels it was measured on
const double kDetail = 6;              // local contrast (variance of fine detail, in gray levels squared) that counts as detail
const double kDetailShare = 0.12;      // share of the matched area that must have it
const double kLeastPart = .35;         // share of a circle that has to show when some of it is hidden (V1: .22, cut off by the frame)
const double kLeastScore = 1.5;        // how clear a ring has to be when something of it is hidden
const double kPi = 3.14159265358979323846;

using Plane = cv::Mat;                 // one channel of 32-bit floats

// JavaScript's Math.round: halves go up
inline double roundHalfUp(double v) { return std::floor(v + 0.5); }
inline int roundInt(double v) { return int(roundHalfUp(v)); }

Plane blur(const Plane& p, double sigma) {
    const int n = int(std::ceil(sigma * 3));
    Plane out;
    cv::GaussianBlur(p, out, cv::Size(2 * n + 1, 2 * n + 1), sigma, sigma, cv::BORDER_REPLICATE);
    return out;
}

// Area average when shrinking, straight-line blend when enlarging: b rows of a values become b rows of n values,
// turned on its side
std::vector<float> resizePass(const float* src, int a, int b, int n) {
    std::vector<float> out(size_t(n) * size_t(b), 0.f);
    const double k = double(a) / n;
    for (int i = 0; i < n; ++i) {
        float* to_ = out.data() + size_t(i) * size_t(b);
        const double from = i * k, to = std::min(double(a), from + k);
        if (k <= 1) {
            const double c = from + k / 2 - .5;
            const int l = std::max(0, int(std::floor(c))), r = std::min(a - 1, l + 1);
            const double t = std::max(0.0, c - l);
            for (int j = 0; j < b; ++j) to_[j] = float(src[size_t(j) * size_t(a) + size_t(l)] * (1 - t) + src[size_t(j) * size_t(a) + size_t(r)] * t);
            continue;
        }
        const int lo = int(std::floor(from)), hi = std::min(a - 1, int(std::ceil(to)) - 1);
        const double all = to - from;
        for (int x = lo; x <= hi; ++x) {
            const double share = (std::min(to, double(x + 1)) - std::max(from, double(x))) / all;
            for (int j = 0; j < b; ++j) to_[j] = float(to_[j] + src[size_t(j) * size_t(a) + size_t(x)] * share);
        }
    }
    return out;
}
Plane resized(const Plane& p, int w, int h) {
    const Plane src = p.isContinuous() ? p : p.clone();
    const std::vector<float> columns = resizePass(src.ptr<float>(), src.cols, src.rows, w);
    const std::vector<float> both = resizePass(columns.data(), src.rows, w, h);
    return Plane(h, w, CV_32F, const_cast<float*>(both.data())).clone();
}

// Brightness of an 8-bit BGR picture
Plane gray(const cv::Mat& bgr) {
    Plane out(bgr.rows, bgr.cols, CV_32F);
    for (int y = 0; y < bgr.rows; ++y) {
        const cv::Vec3b* in = bgr.ptr<cv::Vec3b>(y);
        float* to = out.ptr<float>(y);
        for (int x = 0; x < bgr.cols; ++x) to[x] = float(.299 * in[x][2] + .587 * in[x][1] + .114 * in[x][0]);
    }
    return out;
}
// One color of an 8-bit BGR picture: 0 red, 1 green, 2 blue
Plane channel(const cv::Mat& bgr, int k) {
    Plane out(bgr.rows, bgr.cols, CV_32F);
    for (int y = 0; y < bgr.rows; ++y) {
        const cv::Vec3b* in = bgr.ptr<cv::Vec3b>(y);
        float* to = out.ptr<float>(y);
        for (int x = 0; x < bgr.cols; ++x) to[x] = float(in[x][2 - k]);
    }
    return out;
}

// Fine detail only, and how strong it is around each pixel
void detail(const Plane& p, Plane& fine, Plane& strength) {
    const Plane a = blur(p, 1), b = blur(p, 4);
    fine.create(p.rows, p.cols, CV_32F);
    Plane squared(p.rows, p.cols, CV_32F);
    for (int y = 0; y < p.rows; ++y) {
        const float* pa = a.ptr<float>(y);
        const float* pb = b.ptr<float>(y);
        float* h = fine.ptr<float>(y);
        float* s = squared.ptr<float>(y);
        for (int x = 0; x < p.cols; ++x) {
            h[x] = float(double(pa[x]) - double(pb[x]));
            s[x] = float(double(h[x]) * double(h[x]));
        }
    }
    strength = blur(squared, 6);
}
// Fine texture, evened out so bright and dark areas count the same
Plane texture(const Plane& p) {
    Plane h, e;
    detail(p, h, e);
    for (int y = 0; y < p.rows; ++y) {
        float* ph = h.ptr<float>(y);
        const float* pe = e.ptr<float>(y);
        for (int x = 0; x < p.cols; ++x) ph[x] = float(std::max(-2.0, std::min(2.0, double(ph[x]) / std::sqrt(double(pe[x]) + 4))));
    }
    return h;
}

// Sums of squares over any box, from a table of running sums
struct Squares {
    std::vector<double> s;
    int n = 0;                         // values in a row of the table: width + 1
    double box(int x0, int y0, int x1, int y1) const {
        return s[size_t(y1) * size_t(n) + size_t(x1)] - s[size_t(y0) * size_t(n) + size_t(x1)] - s[size_t(y1) * size_t(n) + size_t(x0)] + s[size_t(y0) * size_t(n) + size_t(x0)];
    }
};
Squares squares(const Plane& p) {
    Squares q;
    q.n = p.cols + 1;
    q.s.assign(size_t(p.cols + 1) * size_t(p.rows + 1), 0.0);
    for (int y = 0; y < p.rows; ++y) {
        const float* v = p.ptr<float>(y);
        double run = 0;
        for (int x = 0; x < p.cols; ++x) {
            run += double(v[x]) * double(v[x]);
            q.s[size_t(y + 1) * size_t(q.n) + size_t(x + 1)] = q.s[size_t(y) * size_t(q.n) + size_t(x + 1)] + run;
        }
    }
    return q;
}

// The map pictures' texture at one size, ready to be compared with
struct Grid {
    int G = 0, n = 0;                  // textures are G by G, transforms n by n
    std::vector<cv::Mat> spectrum;     // per map
    std::vector<Squares> sq;
};

// One placement of a screenshot on a map
struct Fit {
    int map = -1;                      // index among the maps that have a picture
    double size = 0, x = 0, y = 0;     // screenshot width in map widths; its top-left corner on the map
    double r = 0, z = 0;               // agreement, and agreement weighed by how much picture it rests on
    double coarse = 0, sure = 0;
};

// A circle that may be a ring
struct Circle {
    double x = 0, y = 0, r = 0;
    double score = 0;
    double tone[3] = {0, 0, 0};        // tint inside minus tint outside: red, green, blue
    bool closed = false;
    int n = 0;
    double r0 = 0;                     // the radius this ring should have
    double shown = 0;                  // length of the part of it that can be seen, in pixels
    bool whole = true;                 // nothing of it is hidden, neither its line nor what lies inside
};

// How cleanly the tint steps across a circle: 0 for nothing, 1 and up for a painted edge
void stepAt(const Plane D[3], int w, int h, double x, double y, double r, Circle& out) {
    const int n = std::max(40, std::min(120, roundInt(r * 1.2)));
    const double gap = std::max(2.2, std::min(4.0, r * .09));
    const double signs[4] = {1, 1, -1, -1}, by[4] = {gap, gap * 2, gap, gap * 2};
    std::vector<std::array<double, 3>> v;
    v.reserve(size_t(n));
    bool hidden = false;
    for (int i = 0; i < n; ++i) {
        const double c = std::cos(2 * kPi * i / n), s = std::sin(2 * kPi * i / n);
        std::array<double, 3> d{0, 0, 0};
        bool fine = true;
        for (int q = 0; q < 4; ++q) {
            const int a = roundInt(x + c * (r - signs[q] * by[q])), b = roundInt(y + s * (r - signs[q] * by[q]));
            if (a < 1 || b < 1 || a >= w - 1 || b >= h - 1) { fine = false; break; }
            for (int k = 0; k < 3; ++k) d[size_t(k)] += signs[q] * double(D[k].ptr<float>(b)[a]) / 2;
        }
        if (!fine) continue;
        if (std::isnan(d[0])) hidden = true;
        else v.push_back(d);
    }
    const int seen = int(v.size());
    out.shown = 2 * kPi * r * seen / n;
    out.score = 0;
    out.tone[0] = out.tone[1] = out.tone[2] = 0;
    if (seen < n * (hidden ? kLeastPart : .22) || seen < 12) return;
    // the middle value of each color resists names and icons on the line
    std::vector<double> sorted(static_cast<size_t>(seen));
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < seen; ++i) sorted[size_t(i)] = v[size_t(i)][size_t(k)];
        std::nth_element(sorted.begin(), sorted.begin() + (seen >> 1), sorted.end());
        out.tone[k] = sorted[size_t(seen >> 1)];
    }
    double size = std::sqrt(out.tone[0] * out.tone[0] + out.tone[1] * out.tone[1] + out.tone[2] * out.tone[2]);
    if (size == 0) size = 1;
    int same = 0;
    for (int i = 0; i < seen; ++i) {
        const double along = (v[size_t(i)][0] * out.tone[0] + v[size_t(i)][1] * out.tone[1] + v[size_t(i)][2] * out.tone[2]) / size;
        if (along > size * .4) ++same;
        sorted[size_t(i)] = std::abs(along - size);
    }
    std::nth_element(sorted.begin(), sorted.begin() + (seen >> 1), sorted.end());
    const double off = sorted[size_t(seen >> 1)];
    out.score = (double(same) / seen) * size / (off + 5) * std::min(1.0, std::sqrt(double(seen) / n / .5));
}

// Likely centers of circles of about this radius, by letting every edge vote
std::vector<cv::Point2d> centers(const Plane D[3], int w, int h, double r, size_t most) {
    const double cell = std::max(2.0, r / 22);
    const int gw = int(std::ceil((w + 2 * r) / cell)) + 1, gh = int(std::ceil((h + 2 * r) / cell)) + 1, step = r > 60 ? 2 : 1;
    cv::Mat votes = cv::Mat::zeros(gh, gw, CV_32F);
    for (int k = 0; k < 3; ++k)
        for (int y = 2; y < h - 2; y += step) {
            const float* row = D[k].ptr<float>(y);
            const float* up = D[k].ptr<float>(y - 2);
            const float* down = D[k].ptr<float>(y + 2);
            for (int x = 2; x < w - 2; x += step) {
                const double gx = double(row[x + 2]) - double(row[x - 2]), gy = double(down[x]) - double(up[x]), g = std::hypot(gx, gy);
                if (!(g >= 3)) continue;                    // too faint an edge, or something unknown next to it
                const double u = g * (std::min(g, 25.0) / g);
                for (const double sign : {r, -r}) {
                    const double a = (x + gx / g * sign + r) / cell, b = (y + gy / g * sign + r) / cell;
                    const int c = int(std::floor(a)), d = int(std::floor(b));
                    if (c < 0 || d < 0 || c >= gw - 1 || d >= gh - 1) continue;
                    const double s = a - c, t = b - d;
                    float* v0 = votes.ptr<float>(d);
                    float* v1 = votes.ptr<float>(d + 1);
                    v0[c] = float(v0[c] + u * (1 - s) * (1 - t));
                    v0[c + 1] = float(v0[c + 1] + u * s * (1 - t));
                    v1[c] = float(v1[c] + u * (1 - s) * t);
                    v1[c + 1] = float(v1[c + 1] + u * s * t);
                }
            }
        }
    Plane soft = blur(votes, 1);
    // fewer edge pixels can vote for a center whose circle is partly cut off, so weigh by how much of it shows
    double top = 0;
    for (int j = 0; j < gh; ++j) {
        float* v = soft.ptr<float>(j);
        for (int i = 0; i < gw; ++i) {
            int n = 0;
            for (int k = 0; k < 24; ++k) {
                const double x = i * cell - r + r * std::cos(k * kPi / 12), y = j * cell - r + r * std::sin(k * kPi / 12);
                n += x > 0 && y > 0 && x < w && y < h && !std::isnan(D[0].at<float>(int(y), int(x)));
            }
            v[i] = float(v[i] * (n < 5 ? 0.0 : 1 / std::sqrt(n / 24.0)));
            top = std::max(top, double(v[i]));
        }
    }
    std::vector<int> order;
    const float* all = soft.ptr<float>(0);
    for (int i = 0; i < gw * gh; ++i) if (all[i] > top * .3) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [all](int a, int b) { return all[a] > all[b]; });
    std::vector<cv::Point2d> out;
    for (const int i : order) {
        const cv::Point2d p((i % gw) * cell - r, (i / gw) * cell - r);
        bool near = false;
        for (const cv::Point2d& q : out) if (std::hypot(q.x - p.x, q.y - p.y) < r * .2) { near = true; break; }
        if (near) continue;
        out.push_back(p);
        if (out.size() >= most) break;
    }
    return out;
}

// Moves and resizes a circle a little at a time for as long as its edge gets cleaner
Circle polish(const Plane D[3], int w, int h, const cv::Point2d& c, double r0, double loose) {
    static const int moves[18][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 1, 0}, {-1, -1, 0}, {1, -1, 0},
                                     {-1, 1, 0}, {1, 0, 1}, {-1, 0, 1}, {0, 1, 1}, {0, -1, 1}, {1, 0, -1}, {-1, 0, -1}, {0, 1, -1}, {0, -1, -1}};
    Circle best;
    best.x = c.x; best.y = c.y; best.r = r0;
    stepAt(D, w, h, c.x, c.y, r0, best);
    for (const double by : {std::max(3.0, r0 * .06), std::max(1.5, r0 * .025), 1.0, .5}) {
        bool again = true;
        for (int turns = 0; again && turns < 8; ++turns) {
            again = false;
            const Circle p = best;
            for (const auto& m : moves) {
                Circle s;
                s.x = p.x + m[0] * by; s.y = p.y + m[1] * by; s.r = p.r + m[2] * by;
                if (std::abs(s.r / r0 - 1) > loose) continue;
                stepAt(D, w, h, s.x, s.y, s.r, s);
                if (s.score > best.score + 1e-6) { best = s; again = true; }
            }
        }
    }
    return best;
}

// Whether nothing is hidden on a circle and inside it
bool allShows(const Plane& plane, const Circle& c) {
    const double reach = c.r + 3;                           // the line has a width
    for (int y = std::max(0, int(c.y - reach)); y <= std::min(plane.rows - 1, int(c.y + reach)); ++y) {
        const float* row = plane.ptr<float>(y);
        for (int x = std::max(0, int(c.x - reach)); x <= std::min(plane.cols - 1, int(c.x + reach)); ++x)
            if (std::isnan(row[x]) && std::hypot(x - c.x, y - c.y) <= reach) return false;
    }
    return true;
}

// Which circles to believe. The game draws the closed ring with the next one inside it, or only the next one;
// a survey scan can add one more. With `partly` hidden, a short arc fits circles of several sizes, so what counts then
// is the length of the edges a choice accounts for.
std::vector<Circle> choose(const std::vector<Circle> list[5], double storm, bool partly) {
    struct Set { double worth; std::vector<Circle> rings; };
    std::vector<Set> sets;
    std::vector<Circle> all;
    for (int n = 1; n <= 4; ++n) all.insert(all.end(), list[n].begin(), list[n].end());
    for (const Circle& a : all) {
        if (a.n >= 4) continue;
        for (const Circle& b : list[a.n + 1]) {
            const bool fits = std::hypot(a.x - b.x, a.y - b.y) < (a.r0 - b.r0) * 1.05 + 4;
            if (!fits || b.closed) continue;
            if (a.closed && a.score > .9 && b.score > .9 && a.score + b.score > 3) sets.push_back({a.score + b.score, {a, b}});
            if (!a.closed && a.n == 1 && storm < .25 && a.score > 2 && b.score > 1.1) sets.push_back({a.score * 1.6 + b.score, {a, b}});
        }
    }
    for (const Circle& a : all) {
        if (a.closed) { if (a.score > 2.4) sets.push_back({a.score * .8, {a}}); }
        else if (a.n == 1) { if (a.score > 1.9 && storm < .25) sets.push_back({a.score * 1.6, {a}}); }
        else if (a.score > (a.r < 45 ? 4 : 3.2) && storm > .04) sets.push_back({a.score * .8, {a}});
    }
    if (partly)
        for (Set& s : sets) {
            s.worth = 0;
            for (const Circle& c : s.rings) s.worth += c.score * c.shown;
        }
    const Set* best = nullptr;
    for (const Set& s : sets) if (!best || s.worth > best->worth) best = &s;
    if (!best) return {};
    // Something of it is hidden: one ring is not enough then, for the next one may lie in the part that does not show,
    // and neither is a faint one. No other choice takes the place of the best: it would only explain the picture worse.
    for (const Circle& c : best->rings) if (!c.whole && (best->rings.size() == 1 || c.score < kLeastScore)) return {};
    return best->rings;
}

// Where nothing is known of a picture: its fully transparent pixels. 255 there and 0 elsewhere; empty when it has none.
cv::Mat holesOf(const cv::Mat& image) {
    if (image.empty() || image.type() != CV_8UC4) return {};
    cv::Mat alpha;
    cv::extractChannel(image, alpha, 3);
    const cv::Mat holes = alpha == 0;
    return cv::countNonZero(holes) ? holes : cv::Mat();
}

// Paints the holes with the average color of what surrounds them, so that no edge is left where they begin
void fillHoles(cv::Mat& bgr, const cv::Mat& holes) {
    const cv::Scalar everywhere = cv::mean(bgr, holes == 0);
    Plane known;
    cv::Mat(holes == 0).convertTo(known, CV_32F, 1 / 255.0);
    const Plane weight = blur(known, 8);
    for (int k = 0; k < 3; ++k) {
        const Plane near = blur(channel(bgr, k).mul(known), 8);
        for (int y = 0; y < bgr.rows; ++y) {
            const uchar* hole = holes.ptr<uchar>(y);
            const float* sum = near.ptr<float>(y);
            const float* of = weight.ptr<float>(y);
            cv::Vec3b* to = bgr.ptr<cv::Vec3b>(y);
            for (int x = 0; x < bgr.cols; ++x)              // far from anything known: the average of the whole picture
                if (hole[x]) to[x][2 - k] = cv::saturate_cast<uchar>((double(sum[x]) + everywhere[2 - k] * .001) / (double(of[x]) + .001));
        }
    }
}

cv::Mat asBgr(const cv::Mat& image) {
    if (image.empty() || image.depth() != CV_8U) return {};
    cv::Mat out;
    if (image.channels() == 3) out = image;
    else if (image.channels() == 4) cv::cvtColor(image, out, cv::COLOR_BGRA2BGR);
    else if (image.channels() == 1) cv::cvtColor(image, out, cv::COLOR_GRAY2BGR);
    return out;
}

} // namespace

struct MapDetector::Impl {
    std::vector<int> index;                                  // for each map with a picture: its place in the data set
    std::vector<cv::Mat> pictures;                           // 8-bit BGR, kSide square
    std::vector<std::vector<std::array<double, 5>>> radii;
    std::vector<Plane> fine;                                 // texture at full size
    Grid g64, g128, g256;

    void build(const std::vector<MapReference>& maps) {
        std::vector<Plane> tones;
        for (size_t i = 0; i < maps.size(); ++i) {
            cv::Mat p = asBgr(maps[i].picture);
            if (p.empty() || maps[i].ringRadii.empty()) continue;
            if (p.cols != kSide || p.rows != kSide) {
                cv::Mat sized;
                cv::resize(p, sized, cv::Size(kSide, kSide), 0, 0, p.cols > kSide ? cv::INTER_AREA : cv::INTER_LINEAR);
                p = sized;
            }
            index.push_back(int(i));
            pictures.push_back(p.clone());
            radii.push_back(maps[i].ringRadii);
            tones.push_back(gray(p));
        }
        for (Grid* g : {&g64, &g128, &g256}) {
            g->G = g == &g64 ? 64 : g == &g128 ? 128 : 256;
            g->n = g == &g128 ? 256 : 512;
            for (const Plane& tone : tones) {
                const Plane f = texture(resized(tone, g->G, g->G));
                cv::Mat padded = cv::Mat::zeros(g->n, g->n, CV_32F), spectrum;
                f.copyTo(padded(cv::Rect(0, 0, g->G, g->G)));
                cv::dft(padded, spectrum, 0, g->G);
                g->spectrum.push_back(spectrum);
                g->sq.push_back(squares(f));
            }
        }
        for (const Plane& tone : tones) fine.push_back(texture(tone));
    }

    // The best placement of the screenshot on each map at one size
    void slide(const Plane& tone, double size, const Grid& T, std::vector<Fit>& found) const {
        const int G = T.G, n = T.n;
        const int w = roundInt(size * G), h = std::max(8, roundInt(size * G * tone.rows / tone.cols));
        if (w > n || h > n || w < 1) return;
        const Plane t = texture(resized(tone, w, h));
        const Squares ts = squares(t);
        cv::Mat padded = cv::Mat::zeros(n, n, CV_32F), spectrum, product, match;
        t.copyTo(padded(cv::Rect(0, 0, w, h)));
        cv::dft(padded, spectrum, 0, h);
        const double least = .5 * w * h, across = double(std::min(w, G)) * std::min(h, G);
        const double fits = across < least ? .8 * across : least;
        for (size_t k = 0; k < T.spectrum.size(); ++k) {
            cv::mulSpectrums(T.spectrum[k], spectrum, product, 0, true);
            cv::idft(product, match, cv::DFT_SCALE | cv::DFT_REAL_OUTPUT);
            Fit best;
            for (int y = 1 - h; y < G; ++y) {
                const int y0 = std::max(0, y), y1 = std::min(G, y + h);
                if ((y1 - y0) * std::min(w, G) < fits) continue;
                const float* row = match.ptr<float>((y + n) % n);
                for (int x = 1 - w; x < G; ++x) {
                    const int x0 = std::max(0, x), x1 = std::min(G, x + w), seen = (x1 - x0) * (y1 - y0);
                    if (seen < fits) continue;
                    const double c = row[(x + n) % n];
                    if (c <= 0) continue;
                    const double r = c / std::sqrt(T.sq[k].box(x0, y0, x1, y1) * ts.box(x0 - x, y0 - y, x1 - x, y1 - y) + 1), z = r * std::sqrt(double(seen));
                    if (best.map < 0 || z > best.z) { best.map = int(k); best.size = size; best.x = double(x) / G; best.y = double(y) / G; best.r = r; best.z = z; }
                }
            }
            if (best.map >= 0) found.push_back(best);
        }
    }

    // Settle one fit at full detail: nearby sizes and shifts, straight comparison on a sample of pixels
    Fit settle(const Plane& tone, const Fit& fit) const {
        const int S = kSide;
        const Plane& f = fine[size_t(fit.map)];
        std::map<int, Plane> grids;
        const auto score = [&](double size, double x, double y) {
            const int w = roundInt(size * S);
            auto it = grids.find(w);
            if (it == grids.end()) it = grids.emplace(w, texture(resized(tone, w, std::max(8, roundInt(double(w) * tone.rows / tone.cols))))).first;
            const Plane& g = it->second;
            double ab = 0, aa = 0, bb = 0;
            int count = 0;
            const int ox = roundInt(x * S), oy = roundInt(y * S), step = w * g.rows > 30000 ? 3 : 2;
            for (int j = std::max(0, -oy); j < std::min(g.rows, S - oy); j += step) {
                const float* pg = g.ptr<float>(j);
                const float* pf = f.ptr<float>(j + oy);
                for (int i = std::max(0, -ox); i < std::min(g.cols, S - ox); i += step) {
                    const double a = pg[i], b = pf[i + ox];
                    ab += a * b; aa += a * a; bb += b * b; ++count;
                }
            }
            return count ? ab / std::sqrt(aa * bb + 1) : -1.0;
        };
        Fit best = fit;
        best.r = -1;
        const double cx = fit.x + fit.size / 2, cy = fit.y + fit.size * tone.rows / tone.cols / 2;
        struct Round { double span, by; int shifts, unit; };
        for (const Round& q : {Round{.05, .01, 12, 2}, Round{.01, .0025, 2, 1}}) {
            const double midSize = best.size;
            const double midX = best.r < 0 ? cx : best.x + best.size / 2, midY = best.r < 0 ? cy : best.y + best.size * tone.rows / tone.cols / 2;
            for (double d = -q.span; d <= q.span + 1e-9; d += q.by) {
                const double size = midSize * (1 + d), x0 = midX - size / 2, y0 = midY - size * tone.rows / tone.cols / 2;
                for (int j = -q.shifts; j <= q.shifts; j += q.unit)
                    for (int i = -q.shifts; i <= q.shifts; i += q.unit) {
                        const double x = x0 + double(i) / S, y = y0 + double(j) / S, r = score(size, x, y);
                        if (r > best.r) { best = fit; best.size = size; best.x = x; best.y = y; best.r = r; }
                    }
            }
        }
        return best;
    }

    // Rough fits worth settling: the strongest, and others nearly as strong that are somewhere else
    static std::vector<Fit> strongest(std::vector<Fit> all, size_t most) {
        std::stable_sort(all.begin(), all.end(), [](const Fit& a, const Fit& b) { return a.z > b.z; });
        std::vector<Fit> picks;
        for (const Fit& a : all) {
            if (picks.size() >= most || !(a.z > all[0].z * .8)) continue;
            bool known = false;
            for (const Fit& b : picks)
                if (b.map == a.map && std::abs(std::log(a.size / b.size)) < .12 && std::hypot(a.x + a.size / 2 - b.x - b.size / 2, a.y - b.y) < .08) { known = true; break; }
            if (!known) picks.push_back(a);
        }
        return picks;
    }

    // Which map, how big, where: the best fits, surest first
    std::vector<Fit> locate(const Plane& tone) const {
        std::vector<double> sizes;
        for (double size = kMiddle; size < kTo; size *= kStep) sizes.push_back(size);
        const size_t wide = sizes.size();
        for (double size = kMiddle / kStep; size > kFrom; size /= kStep) sizes.push_back(size);   // zoomed-in screenshots take longer, so they come second
        std::vector<Fit> all;
        for (size_t i = 0; i < sizes.size(); ++i) {
            if (i == wide) {
                double top = 0;
                for (const Fit& a : all) top = std::max(top, a.z);
                if (top > kClear) break;
            }
            slide(tone, sizes[i], i < wide ? g128 : g256, all);
        }
        std::vector<Fit> out;
        for (const Fit& a : strongest(all, 4)) {
            Fit s = settle(tone, a);
            s.coarse = a.z;
            s.sure = s.r * std::sqrt(std::min(1.0, s.size));
            out.push_back(s);
        }
        std::stable_sort(out.begin(), out.end(), [](const Fit& a, const Fit& b) { return a.sure > b.sure; });
        return out;
    }

    // Where a map too small for locate() seems to be, strongest first
    std::vector<Fit> lookFar(const Plane& tone) const {
        std::vector<Fit> all;
        for (double size = kTo; size < kFarTo; size *= kStep) slide(tone, size, g64, all);
        return strongest(all, 2);
    }

    // How much picture a fit rests on: its agreement times the square root of the map pixels (at full size) under
    // the screenshot. V1 asks only for agreement, which a sliver of a picture reaches by chance. A whole map that
    // V1 accepts scores 87 and up; pictures without a map stay near 30.
    static double evidence(const Plane& tone, const Fit& fit) {
        const double w = fit.size * kSide, h = w * tone.rows / tone.cols, ox = fit.x * kSide, oy = fit.y * kSide;
        const double across = std::min(double(kSide), ox + w) - std::max(0.0, ox), down = std::min(double(kSide), oy + h) - std::max(0.0, oy);
        return across > 0 && down > 0 ? fit.r * std::sqrt(across * down) : 0;
    }

    // Share of the screenshot under the map that has real detail. A flat picture has none, whatever its texture
    // happens to line up with once it is evened out.
    static double detailShare(const Plane& tone, const Fit& fit) {
        Plane fineDetail, strength;
        detail(tone, fineDetail, strength);
        const double per = tone.cols / fit.size;
        const int x0 = std::max(0, int(std::ceil(-fit.x * per))), x1 = std::min(tone.cols, int(std::floor((1 - fit.x) * per)));
        const int y0 = std::max(0, int(std::ceil(-fit.y * per))), y1 = std::min(tone.rows, int(std::floor((1 - fit.y) * per)));
        if (x1 <= x0 || y1 <= y0) return 0;
        long with = 0;
        for (int y = y0; y < y1; ++y) {
            const float* e = strength.ptr<float>(y);
            for (int x = x0; x < x1; ++x) with += e[x] > kDetail;
        }
        return double(with) / (double(x1 - x0) * (y1 - y0));
    }

    // A map plane as the screenshot would show it; NaN off the map
    static Plane bend(const Plane& map, const Fit& fit, int w, int h) {
        Plane out(h, w, CV_32F);
        const double k = fit.size * map.cols / w, ox = fit.x * map.cols, oy = fit.y * map.rows;
        for (int j = 0; j < h; ++j) {
            float* to = out.ptr<float>(j);
            for (int i = 0; i < w; ++i) {
                const double x = ox + (i + .5) * k - .5, y = oy + (j + .5) * k - .5;
                const int a = int(std::floor(x)), b = int(std::floor(y));
                if (a < 0 || b < 0 || a >= map.cols - 1 || b >= map.rows - 1) { to[i] = std::numeric_limits<float>::quiet_NaN(); continue; }
                const double s = x - a, t = y - b;
                const float* r0 = map.ptr<float>(b);
                const float* r1 = map.ptr<float>(b + 1);
                to[i] = float((r0[a] * (1 - s) + r0[a + 1] * s) * (1 - t) + (r1[a] * (1 - s) + r1[a + 1] * s) * t);
            }
        }
        return out;
    }

    // The screenshot minus the map: three planes that hold only what the game painted on top; NaN where the
    // screenshot has a hole, and right next to one, where the smoothing mixes in what fills it
    void tints(const cv::Mat& shot, const cv::Mat& holes, const Fit& fit, Plane D[3]) const {
        const int w = shot.cols, h = shot.rows;
        cv::Mat unknown = cv::Mat::zeros(h, w, CV_8U);
        if (!holes.empty()) cv::dilate(holes, unknown, cv::Mat::ones(7, 7, CV_8U));
        const cv::Mat& pic = pictures[size_t(fit.map)];
        for (int k = 0; k < 3; ++k) {
            const Plane mine = blur(channel(shot, k), 1.6);
            Plane side = bend(blur(channel(pic, k), std::max(.4, 1.2 * fit.size * pic.cols / w)), fit, w, h);
            for (int j = 0; j < h; ++j) {
                float* v = side.ptr<float>(j);
                for (int i = 0; i < w; ++i) if (std::isnan(v[i])) v[i] = 45;
            }
            // how strongly the map shows through, from fine detail only
            const Plane a = blur(side, 5), b = blur(mine, 5);
            double ab = 0, aa = 1;
            for (int j = 0; j < h; ++j) {
                const float* ps = side.ptr<float>(j);
                const float* pa = a.ptr<float>(j);
                const float* pm = mine.ptr<float>(j);
                const float* pb = b.ptr<float>(j);
                const uchar* skip = unknown.ptr<uchar>(j);
                for (int i = 0; i < w; ++i) {
                    if (skip[i]) continue;
                    const double p = double(ps[i]) - double(pa[i]), q = double(pm[i]) - double(pb[i]);
                    if (std::abs(q) < 40) { ab += p * q; aa += p * p; }
                }
            }
            const double gain = std::max(.3, std::min(1.3, ab / aa));
            D[k].create(h, w, CV_32F);
            for (int j = 0; j < h; ++j) {
                const float* ps = side.ptr<float>(j);
                const float* pm = mine.ptr<float>(j);
                const uchar* skip = unknown.ptr<uchar>(j);
                float* to = D[k].ptr<float>(j);
                for (int i = 0; i < w; ++i) to[i] = skip[i] ? std::numeric_limits<float>::quiet_NaN() : float(double(pm[i]) - gain * double(ps[i]));
            }
        }
    }

    // The rings on a screenshot whose place on the map is known
    void readRings(const cv::Mat& shot, const cv::Mat& holes, const Fit& fit, ShotReading& out) const {
        const int w = shot.cols, h = shot.rows;
        const double per = w / fit.size;                    // pixels to one map width
        Plane D[3];
        tints(shot, holes, fit, D);
        const auto onMap = [&](const Circle& c) {               // the middle of a ring always is
            const double u = fit.x + (c.x + .5) / per, v = fit.y + (c.y + .5) / per;
            return u >= 0 && v >= 0 && u <= 1 && v <= 1;
        };
        const auto& sets = radii[size_t(fit.map)];
        std::vector<Circle> list[5];
        for (int n = 1; n <= 4; ++n) {
            std::vector<double> sizes;
            for (const auto& set : sets) {
                const double r = set[size_t(n - 1)] * per;
                if (r >= 9 && std::find(sizes.begin(), sizes.end(), r) == sizes.end()) sizes.push_back(r);
            }
            std::vector<Circle> seen;
            for (const double r : sizes)
                for (const cv::Point2d& c : centers(D, w, h, r, 14)) {
                    Circle b = polish(D, w, h, c, r, sizes.size() > 1 ? .045 : .07);
                    int old = -1;
                    for (size_t i = 0; i < seen.size(); ++i) if (std::hypot(seen[i].x - b.x, seen[i].y - b.y) < r * .12) { old = int(i); break; }
                    b.closed = b.tone[0] < -8 && b.tone[0] < std::min(b.tone[1], b.tone[2]) - 8;     // red only outside: the storm starts here
                    b.n = n;
                    b.r0 = r;
                    if (!(b.score > .5) || !onMap(b)) continue;
                    if (old < 0) seen.push_back(b);
                    else if (b.score > seen[size_t(old)].score) seen[size_t(old)] = b;
                }
            std::stable_sort(seen.begin(), seen.end(), [](const Circle& a, const Circle& b) { return a.score > b.score; });
            if (seen.size() > 6) seen.resize(6);
            if (!holes.empty()) for (Circle& c : seen) c.whole = allShows(D[0], c);
            list[n] = seen;
        }
        long red = 0, known = 0;
        for (int j = 0; j < h; ++j) {
            const float* r = D[0].ptr<float>(j);
            const float* g = D[1].ptr<float>(j);
            const float* b = D[2].ptr<float>(j);
            for (int i = 0; i < w; ++i) {
                if (std::isnan(r[i])) continue;
                ++known;
                red += double(r[i]) - (double(g[i]) + double(b[i])) / 2 > 22;
            }
        }
        out.stormShare = known ? double(red) / double(known) : 0;
        // circles are found in pixel numbers, and the middle of pixel 0 is at .5
        for (const Circle& b : choose(list, out.stormShare, !holes.empty())) {
            DetectedRing ring;
            ring.n = b.n;
            ring.u = fit.x + (b.x + .5) / per;
            ring.v = fit.y + (b.y + .5) / per;
            ring.x = b.x + .5;
            ring.y = b.y + .5;
            ring.r = b.r;
            ring.score = b.score;
            ring.stormEdge = b.closed;
            out.rings.push_back(ring);
        }
    }

    // readShot(), also handing back the brightness plane for a wider search. `holes`: see holesOf(); they have been
    // filled in `shot` already.
    ShotReading read(const cv::Mat& shot, const cv::Mat& holes, Fit* placed, Plane* toneOut) const {
        ShotReading out;
        if (index.empty() || shot.cols < 32 || shot.rows < 32) return out;
        const Plane tone = gray(shot);
        if (toneOut) *toneOut = tone;
        const std::vector<Fit> fits = locate(tone);
        if (fits.empty()) return out;
        const Fit& fit = fits.front();
        out.strength = fit.sure;
        out.size = fit.size; out.x = fit.x; out.y = fit.y; out.coarse = fit.coarse;
        if (fit.sure < kAccept || evidence(tone, fit) < kEvidence || detailShare(tone, fit) < kDetailShare) return out;
        out.map = index[size_t(fit.map)];
        if (placed) *placed = fit;
        readRings(shot, holes, fit, out);
        return out;
    }
};

std::vector<MapReference> mapReferences(const DataSet& data, const std::function<cv::Mat(const std::string&)>& load) {
    std::vector<MapReference> out;
    for (const MapInfo& m : data.maps) {
        MapReference r;
        if (!m.matchImage.empty() && m.sizeMeters > 0) {
            cv::Mat p = asBgr(load(m.matchImage));
            if (!p.empty()) {
                if (p.cols != kSide || p.rows != kSide) cv::resize(p, r.picture, cv::Size(kSide, kSide), 0, 0, p.cols > kSide ? cv::INTER_AREA : cv::INTER_LINEAR);
                else r.picture = p.clone();
            }
            const auto fractions = [&m](const std::array<double, 5>& radii) {
                std::array<double, 5> f{};
                for (size_t i = 0; i < 5; ++i) f[i] = radii[i] / m.sizeMeters;
                return f;
            };
            r.ringRadii.push_back(fractions(m.ringRadii));
            for (const auto& other : m.otherRingRadii) r.ringRadii.push_back(fractions(other));
        }
        out.push_back(std::move(r));
    }
    return out;
}

Confidence mapConfidence(double strength) { return strength >= 0.40 ? Confidence::High : strength >= 0.25 ? Confidence::Medium : Confidence::Low; }
Confidence ringConfidence(double score) { return score >= 3.2 ? Confidence::High : score >= 1.9 ? Confidence::Medium : Confidence::Low; }

MapDetector::MapDetector(std::vector<MapReference> maps) : d_(std::make_unique<Impl>()) { d_->build(maps); }
MapDetector::~MapDetector() = default;

ShotReading MapDetector::readShot(const cv::Mat& bgr) const {
    const cv::Mat shot = asBgr(bgr);
    if (shot.empty()) return {};
    return d_->read(shot, {}, nullptr, nullptr);
}

Detection MapDetector::detect(const cv::Mat& image) const {
    Detection out;
    const cv::Mat bgr = asBgr(image);
    if (bgr.empty() || d_->index.empty()) return out;
    const cv::Mat holes = holesOf(image);
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);

    // One part of the picture, read at the size V1 reads screenshots
    struct View { ShotReading reading; Fit fit; Plane tone; cv::Rect rect; double per = 1; int shotWidth = 0; };
    const auto look = [&](const cv::Rect& rect) {
        View v;
        v.rect = rect;
        const double k = std::min(1.0, double(kShot) / std::max(rect.width, rect.height));
        const int tw = std::max(1, roundInt(rect.width * k)), th = std::max(1, roundInt(rect.height * k));
        cv::Mat shot;
        if (tw == rect.width && th == rect.height) shot = bgr(rect);
        else cv::resize(bgr(rect), shot, cv::Size(tw, th), 0, 0, cv::INTER_AREA);
        cv::Mat hidden;
        if (!holes.empty()) {
            cv::resize(holes(rect), hidden, shot.size(), 0, 0, cv::INTER_AREA);
            hidden = hidden > 0;                           // a pixel that is a hole in part tells nothing either
            if (cv::countNonZero(hidden)) { shot = shot.clone(); fillHoles(shot, hidden); }
            else hidden.release();
        }
        v.per = double(rect.width) / tw;                   // pixels of the picture to one of the shot
        v.shotWidth = tw;
        v.reading = d_->read(shot, hidden, &v.fit, &v.tone);
        return v;
    };
    const auto finish = [&](const View& v) {
        out.mapIndex = v.reading.map;
        out.strength = v.reading.strength;
        out.stormShare = v.reading.stormShare;
        const double side = v.shotWidth / v.fit.size * v.per;                         // the map's width in pixels of the picture
        const double left = v.rect.x - v.fit.x * side, top = v.rect.y - v.fit.y * side;
        const cv::Rect square(cv::Point(int(std::lround(left)), int(std::lround(top))), cv::Point(int(std::lround(left + side)), int(std::lround(top + side))));
        out.panel = square & whole;
        if (!holes.empty() && out.panel.area()) out.hidden = double(cv::countNonZero(holes(out.panel))) / out.panel.area();
        for (DetectedRing r : v.reading.rings) {
            r.x = v.rect.x + r.x * v.per;
            r.y = v.rect.y + r.y * v.per;
            r.r *= v.per;
            out.rings.push_back(r);
        }
    };

    const View first = look(whole);
    if (first.reading.map >= 0) { finish(first); return out; }
    out.strength = first.reading.strength;
    if (first.tone.empty()) return out;
    // Not found at this size. A map that is small in the picture still leaves a rough fit: read a closer cut around it.
    for (const Fit& far : d_->lookFar(first.tone)) {
        if (far.z < kFarFloor) break;
        const double side = first.shotWidth / far.size * first.per;
        const double cx = -far.x * side + side / 2, cy = -far.y * side + side / 2, half = side * .75;
        const cv::Rect cut = cv::Rect(cv::Point(int(std::floor(cx - half)), int(std::floor(cy - half))), cv::Point(int(std::ceil(cx + half)), int(std::ceil(cy + half)))) & whole;
        if (cut.width < 64 || cut.height < 64) continue;
        const View closer = look(cut);
        if (closer.reading.map >= 0) { finish(closer); return out; }
    }
    return out;
}

} // namespace rp
