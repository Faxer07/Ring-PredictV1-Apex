#include "PredictionEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>
#include <unordered_map>

// The arithmetic below follows rings.js line for line, including where it stores 32-bit floats
// (Float32Array there, float here), so both give the same numbers. tests/tst_engine.cpp checks that.

namespace rp {

namespace {

const double kPi = 3.14159265358979323846;
const double WIDE = 100;                   // the wide blur
const int GAMES = 3000;                    // simulated games per table
const int BINS = 28, HALF = 48;            // tables: distances from the pull center, and half the grid width

const StageTuning kStage[3] = {
    {8, 30, 14, 25, 3, 15, 100, 150},      // Ring 2
    {4, 16, 10, 25, 3, 35, 50, 75},        // Ring 3
    {1.5, 13, 6, 25, 3, 10, 20, 30},       // Ring 4
};

// Low-discrepancy sequence, so a few thousand simulated games cover every case evenly
double halton(int i, int base) {
    double f = 1, r = 0;
    while (i > 0) { f /= base; r += f * (i % base); i /= base; }
    return r;
}

// Gaussian blur of a w*h grid, reflected at row 0 (the tables hold one half of a symmetric picture)
std::vector<float> blur(const std::vector<float>& src, int w, int h, double sigma) {
    const int n = int(std::ceil(sigma * 3));
    std::vector<float> k(size_t(n) + 1);
    double sum = 0;
    for (int i = 0; i <= n; i++) { k[i] = float(std::exp(-(double(i) * i) / (2 * sigma * sigma))); sum += i ? 2.0 * k[i] : double(k[i]); }
    for (int i = 0; i <= n; i++) k[i] = float(k[i] / sum);
    std::vector<float> mid(size_t(w) * h), out(size_t(w) * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const double v = src[size_t(y) * w + x];
        if (v != 0) for (int i = std::max(-n, -x); i <= std::min(n, w - 1 - x); i++) {
            float& cell = mid[size_t(y) * w + x + i];
            cell = float(cell + v * k[std::abs(i)]);
        }
    }
    for (int x = 0; x < w; x++) for (int y = 0; y < h; y++) {
        const double v = mid[size_t(y) * w + x];
        if (v != 0) for (int i = -n; i <= n; i++) {
            const int t = y + i < 0 ? -1 - y - i : y + i;
            if (t < h) { float& cell = out[size_t(t) * w + x]; cell = float(cell + v * k[std::abs(i)]); }
        }
    }
    return out;
}

// Since Season 24 the game favors paths whose Ring 3 lands far from the straight line between the ending and the
// pull center. This curve was measured on past games: u is how far off the line a path is, ranked from 0 to 1.
double favor(double u) { return .511 + 1.077 * std::pow(u, 2.065) + 3.504 * std::pow(u, 24.54); }

// One set of tables: how likely the bigger ring's center is to land (along, across) meters from the smaller one,
// measured toward the pull center, for BINS distances between the smaller ring and the pull center
struct Tables {
    std::vector<std::vector<float>> list;
    double near = 0, step = 1, cell = 1;
    int w = HALF * 2;
};

// A location that has a share in zoneStats.json but no recorded ending: its share sits around its point
struct Blob { double x, y, sigma, weight; };

struct RingPrior {
    std::vector<float> weight;             // per recorded game; empty means every game counts once
    std::vector<Blob> blobs;
    int sampleSize = 0;                    // games behind the zoneStats rows
    std::vector<std::pair<Point, double>> expected;   // per location: its point and (probability x sampleSize)
};

} // namespace

const StageTuning& stageTuning(int ring) { return kStage[std::clamp(ring, 2, 4) - 2]; }

struct PredictionEngine::Model {
    const MapInfo* map = nullptr;
    int n = 0;                             // recorded games
    std::array<double, 5> r{};             // ring radii
    double inner = 0, outer = 0, angle = 30, cx = 0, cy = 0;
    std::vector<float> ex, ey, o3x, o3y, o4x, o4y;
    std::array<RingPrior, 3> prior;        // for Rings 2, 3 and 4
    mutable std::mutex lock;
    mutable std::map<int, Tables> tables;

    double pull(double d, double R) const { return std::min(1.0, std::max(0.0, (d + R - inner) / (outer - inner))); }   // 0 = free, 1 = fully pulled

    // Play the game's ring rules backwards, thousands of times: from Ring `from` out to Ring `to`. The result only
    // depends on how far the start is from the pull center, so one table per distance is enough.
    Tables build(int from, int to) const {
        const StageTuning& S = kStage[to - 2];
        const double cell = S.cell, tap = S.tap;
        const int w = HALF * 2, h = HALF;
        const auto R = [this](int ring) { return r[size_t(ring) - 1]; };
        std::vector<int> steps;
        for (int ring = from - 1; ring >= std::min(to, from == 5 ? 3 : to); ring--) steps.push_back(ring);
        const int last = steps.back();
        Tables T;
        T.cell = cell; T.w = w;
        T.near = std::max(0.0, inner - R(last) - (R(last + 1) - R(from)));
        T.step = (outer - R(from - 1) - T.near) / (BINS - 1);

        static const std::vector<std::array<double, 6>> draws = [] {
            std::vector<std::array<double, 6>> d;
            const int bases[6] = {2, 3, 5, 7, 11, 13};
            for (int s = 1; s <= GAMES; s++) { std::array<double, 6> u{}; for (int b = 0; b < 6; b++) u[b] = halton(s + 20, bases[b]); d.push_back(u); }
            return d;
        }();

        struct Landing { double x, y, off; };
        for (int b = 0; b < BINS; b++) {
            double d0 = T.near + b * T.step;
            if (d0 == 0) d0 = 1e-3;
            std::vector<float> grid(size_t(w) * h);
            std::vector<Landing> at;
            at.reserve(draws.size());
            const double line = (R(3) - R(5)) * pull(d0, R(3));
            for (const auto& u : draws) {
                double x = 0, y = 0, prev = R(from), px = 0, py = 0, off = 0;        // start at the origin, pull center at (d0, 0)
                for (size_t k = 0; k < steps.size(); k++) {
                    const int ring = steps[k];
                    const double Rn = R(ring), dx = d0 - x, dy = -y;
                    double d = std::hypot(dx, dy);
                    if (d == 0) d = 1e-3;
                    const double e = pull(d, Rn);
                    const double turn = (2 * u[k * 2] - 1) * (180 + (angle - 180) * e) * kPi / 180;
                    const double shift = (Rn - prev) * std::sqrt(e + (1 - e) * u[k * 2 + 1]);
                    const double c = std::cos(turn) * shift / d, s = std::sin(turn) * shift / d;
                    x += dx * c - dy * s; y += dx * s + dy * c; prev = Rn;
                    if (ring == to) { px = x; py = y; }
                    if (ring == 3) off = std::hypot(x - line, y);
                }
                at.push_back({px, py, off});
            }
            if (from == 5) std::stable_sort(at.begin(), at.end(), [](const Landing& p, const Landing& q) { return p.off < q.off; });
            double sum = 0;
            for (size_t i = 0; i < at.size(); i++) {
                const double v = from == 5 ? favor((double(i) + .5) / GAMES) : 1.0;
                const double gx = at[i].x / cell + HALF - .5, gy = std::abs(at[i].y) / cell - .5;
                const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
                const double fx = gx - ix, fy = gy - iy;
                const int y0 = iy < 0 ? 0 : iy;
                sum += v;
                if (ix < 0 || ix >= w - 1 || iy >= h - 1) continue;
                const auto add = [&grid](size_t at2, double value) { grid[at2] = float(grid[at2] + value); };
                add(size_t(y0) * w + ix, v * (1 - fx) * (1 - fy)); add(size_t(y0) * w + ix + 1, v * fx * (1 - fy));
                add(size_t(iy + 1) * w + ix, v * (1 - fx) * fy); add(size_t(iy + 1) * w + ix + 1, v * fx * fy);
            }
            std::vector<float> t = blur(grid, w, h, tap / cell);
            for (float& value : t) value = float(value / (sum * cell * cell * 2));     // both halves are folded together
            T.list.push_back(std::move(t));
        }
        return T;
    }
    const Tables& table(int from, int to) const {
        std::lock_guard<std::mutex> guard(lock);
        const int key = from * 10 + to;
        auto it = tables.find(key);
        if (it == tables.end()) it = tables.emplace(key, build(from, to)).first;
        return it->second;
    }
    // Chance (per square meter) that the bigger ring is centered at (qx, qy) when the smaller one is at (px, py)
    double look(const Tables& T, double px, double py, double qx, double qy) const {
        double ux = cx - px, uy = cy - py, d = std::hypot(ux, uy);
        if (d == 0) d = 1;
        ux /= d; uy /= d; qx -= px; qy -= py;
        const int w = T.w;
        const double gx = (qx * ux + qy * uy) / T.cell + HALF - .5, gy = std::max(0.0, std::abs(qx * uy - qy * ux) / T.cell - .5);
        const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
        if (ix < 0 || ix >= w - 1 || iy >= HALF - 1) return 0;
        const double fx = gx - ix, fy = gy - iy;
        const size_t q = size_t(iy) * w + ix;
        const double b = std::min(BINS - 1.001, std::max(0.0, (d - T.near) / T.step));
        const int ib = int(std::floor(b));
        const double fb = b - ib;
        const auto at = [&](const std::vector<float>& t) {
            return (t[q] * (1 - fx) + t[q + 1] * fx) * (1 - fy) + (t[q + w] * (1 - fx) + t[q + w + 1] * fx) * fy;
        };
        return at(T.list[size_t(ib)]) * (1 - fb) + at(T.list[size_t(ib) + 1]) * fb;
    }
};

PredictionEngine::PredictionEngine(std::shared_ptr<const DataSet> data) : data_(std::move(data)) {
    for (const MapInfo& map : data_->maps) {
        auto m = std::make_unique<Model>();
        m->map = &map;
        m->r = map.ringRadii;
        m->inner = map.pullInner; m->outer = map.pullOuter; m->angle = map.pullAngle;
        m->cx = map.pullCenter.x; m->cy = map.pullCenter.y;
        std::vector<int> where;            // the location each recorded game ended on
        if (const GameSet* set = data_->gamesFor(map.name)) {
            m->n = int(set->games.size());
            for (const RecordedGame& g : set->games) {
                m->ex.push_back(float(g.endX)); m->ey.push_back(float(g.endY));
                m->o3x.push_back(float(g.ring3dX)); m->o3y.push_back(float(g.ring3dY));
                m->o4x.push_back(float(g.ring4dX)); m->o4y.push_back(float(g.ring4dY));
                where.push_back(assignPoi(map, g.endX, g.endY));
            }
        }
        std::vector<int> count(map.pois.size(), 0);
        for (int poi : where) if (poi >= 0) count[size_t(poi)]++;

        for (int ring = 2; ring <= 4; ring++) {
            RingPrior& prior = m->prior[size_t(ring) - 2];
            std::vector<double> target(map.pois.size(), 0);
            double total = 0;
            for (size_t i = 0; i < map.pois.size(); i++) {
                const ZoneStat* s = data_->stat(map.name, ring, map.pois[i].name);
                if (!s) continue;
                target[i] = s->probability;
                total += s->probability;
                prior.sampleSize = std::max(prior.sampleSize, s->sampleSize);
                if (!map.pois[i].isPlaceholder()) prior.expected.push_back({{map.pois[i].x, map.pois[i].y}, s->probability * s->sampleSize});
            }
            if (total <= 0) continue;      // no statistics for this ring: recorded games count once each
            const double mass = m->n > 0 ? m->n : (prior.sampleSize > 0 ? prior.sampleSize : 1000);
            std::vector<float> scale(map.pois.size(), 1.f);
            for (size_t i = 0; i < map.pois.size(); i++) {
                const double share = target[i] / total;
                if (count[i] > 0) scale[i] = float(share / (double(count[i]) / m->n));
                else if (share > 0 && !map.pois[i].isPlaceholder()) {
                    const Poi& p = map.pois[i];
                    const double sigma = p.outline.size() >= 3 ? std::clamp(std::sqrt(p.area() / kPi) / 2, 40.0, 150.0) : 55.0;
                    prior.blobs.push_back({p.x, p.y, sigma, share * mass});
                }
            }
            prior.weight.resize(size_t(m->n), 1.f);
            for (int g = 0; g < m->n; g++) if (where[size_t(g)] >= 0) prior.weight[size_t(g)] = scale[size_t(where[size_t(g)])];
        }
        models_.push_back(std::move(m));
    }
}

PredictionEngine::~PredictionEngine() = default;

// Odds for where the last ring is centered, given one placed ring. Only the newest ring counts: V1's tests
// showed that adding the older ones doesn't help.
Prediction PredictionEngine::predict(int mapIndex, int ring, double x, double y, int skip) const {
    Prediction res;
    if (mapIndex < 0 || mapIndex >= int(models_.size()) || ring < 2 || ring > 4 || !std::isfinite(x) || !std::isfinite(y)) return res;
    const Model& g = *models_[size_t(mapIndex)];
    const StageTuning& S = kStage[ring - 2];
    const double cell = S.cell, tap = S.tap, spread = S.spread, near = S.near, rules = S.rules, gaps = S.gaps, spot = S.spot, apart = S.apart;
    const RingPrior& prior = g.prior[size_t(ring) - 2];
    const bool scaled = useZoneStats_ && !prior.weight.empty();

    const double limit = g.r[size_t(ring) - 1] - g.r[4], reach = limit + tap * .8;
    const int half = int(std::ceil(reach / cell)) + 1, n = half * 2 + 1, every = 4, m = int(std::ceil(double(n - 1) / every)) + 1;
    res.ring = ring; res.x = x; res.y = y; res.cell = cell; res.n = n; res.half = half; res.limit = limit; res.reach = reach;
    res.gamesOnMap = g.n > 0 ? g.n : (useZoneStats_ ? prior.sampleSize : 0);
    if (g.outer <= g.inner) return res;

    const Tables& T = g.table(5, ring);
    const Tables* T32 = ring == 2 ? &g.table(3, 2) : nullptr;
    const size_t cells = size_t(n) * n;
    std::vector<float> fine(cells), wide(cells), past(cells), seen(cells), nodes(size_t(m) * m);
    const auto X = [&](int i) { return x + (i - half) * cell; };
    const auto Y = [&](int j) { return y + (j - half) * cell; };
    const std::vector<float>& ox = ring == 3 ? g.o3x : g.o4x;
    const std::vector<float>& oy = ring == 3 ? g.o3y : g.o4y;
    // values of a bell curve along one axis of the grid, for cells a0 to a1
    const auto bell = [&](std::vector<float>& out, int a0, int a1, double at, double s) {
        for (int a = a0; a <= a1; a++) { const double d = ((a - half) * cell - at) / s; out[size_t(a)] = float(std::exp(-d * d / 2)); }
    };
    const auto from = [&](double at, double s) { return std::max(0, int(std::ceil(at / cell + half - s / cell))); };
    const auto upto = [&](double at, double s) { return std::min(n - 1, int(std::floor(at / cell + half + s / cell))); };
    const size_t side = size_t(n);
    std::vector<float> kx(side), ky(side), lx(side), ly(side);
    // one ending's share of the wide blur, on the coarse grid
    const auto spreadWide = [&](double dx, double dy, double amount) {
        for (int a = 0; a < m; a++) {
            const double p = ((a * every - half) * cell - dx) / WIDE, q = ((a * every - half) * cell - dy) / WIDE;
            kx[size_t(a)] = float(std::exp(-p * p / 2)); ky[size_t(a)] = float(std::exp(-q * q / 2));
        }
        for (int b = 0; b < m; b++) for (int a = 0; a < m; a++) {
            float& node = nodes[size_t(b) * m + a];
            node = float(node + amount * (double(kx[size_t(a)]) * ky[size_t(b)]));
        }
    };
    const auto spreadFine = [&](double dx, double dy, double sigma, double amount) {
        const int a0 = from(dx, 3 * sigma), a1 = upto(dx, 3 * sigma), b0 = from(dy, 3 * sigma), b1 = upto(dy, 3 * sigma);
        bell(kx, a0, a1, dx, sigma); bell(ky, b0, b1, dy, sigma);
        for (int b = b0; b <= b1; b++) for (int a = a0; a <= a1; a++) {
            float& value = fine[size_t(b) * n + a];
            value = float(value + amount * (double(kx[size_t(a)]) * ky[size_t(b)] / (2 * kPi * sigma * sigma)));
        }
    };

    int around = 0;
    for (int i = 0; i < g.n; i++) {
        const double dx = g.ex[size_t(i)] - x, dy = g.ey[size_t(i)] - y, d = std::hypot(dx, dy);
        if (i == skip || d > reach + 2.5 * WIDE) continue;
        if (d <= limit + 1) res.games++;
        if (d <= reach + WIDE) around++;
        const double amount = scaled ? prior.weight[size_t(i)] : 1.0;
        spreadWide(dx, dy, amount);
        if (d > reach + 3 * near) continue;
        spreadFine(dx, dy, spread, amount);                      // endings around here
        // this game's ring path, moved to every point near its ending: how well does it lead to the ring that was placed?
        const int a0 = from(dx, 2.5 * near), a1 = upto(dx, 2.5 * near), b0 = from(dy, 2.5 * near), b1 = upto(dy, 2.5 * near);
        bell(kx, a0, a1, dx, near); bell(ky, b0, b1, dy, near);
        if (ring > 2) { bell(lx, a0, a1, -ox[size_t(i)], tap); bell(ly, b0, b1, -oy[size_t(i)], tap); }
        for (int b = b0; b <= b1; b++) for (int a = a0; a <= a1; a++) {
            const double k = double(kx[size_t(a)]) * ky[size_t(b)];
            const size_t q = size_t(b) * n + a;
            seen[q] = float(seen[q] + k);
            const double path = ring > 2 ? double(lx[size_t(a)]) * ly[size_t(b)] / (2 * kPi * tap * tap)
                                         : g.look(*T32, X(a) + g.o3x[size_t(i)], Y(b) + g.o3y[size_t(i)], x, y);
            past[q] = float(past[q] + k * path);
        }
    }
    if (useZoneStats_) {
        for (const Blob& blob : prior.blobs) {
            const double dx = blob.x - x, dy = blob.y - y, d = std::hypot(dx, dy);
            if (d > reach + 2.5 * WIDE) continue;
            if (d <= reach + WIDE) around++;
            spreadWide(dx, dy, blob.weight);
            spreadFine(dx, dy, blob.sigma, blob.weight);
        }
        if (g.n == 0) {                                          // no recorded games: count what the statistics expect in reach
            double expected = 0;
            for (const auto& [at, games] : prior.expected) if (std::hypot(at.x - x, at.y - y) <= limit + 1) expected += games;
            res.games = int(std::lround(expected));
        }
    }
    if (!around) return res;

    double sum = 0;
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        if (std::hypot(double(i - half), double(j - half)) * cell > reach) continue;
        const int a = std::min(m - 2, i / every), b = std::min(m - 2, j / every);
        const double fa = double(i) / every - a, fb = double(j) / every - b;
        const size_t q = size_t(b) * m + a;
        const double value = (nodes[q] * (1 - fa) + nodes[q + 1] * fa) * (1 - fb) + (nodes[q + m] * (1 - fa) + nodes[q + m + 1] * fa) * fb + 1e-9;
        wide[size_t(j) * n + i] = float(value);
        sum += value;
    }
    std::vector<float> heat(cells);
    double total = 0;
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        const size_t k = size_t(j) * n + i;
        if (wide[k] == 0) continue;
        const double value = (fine[k] + gaps * wide[k] / (sum * cell * cell)) * (rules * g.look(T, X(i), Y(j), x, y) + past[k]) / (rules + seen[k]);
        heat[k] = float(value);
        total += value;
    }
    if (!(total > 0)) return res;
    for (float& value : heat) value = float(value / total);
    res.weight = total * cell * cell * 1e4;

    // spots: the best circle, then the best of what is left, twice
    std::vector<float> left = heat;
    const double rc = spot / cell;
    const int ri = int(std::floor(rc));
    std::vector<int> span;
    for (int j = -ri; j <= ri; j++) span.push_back(int(std::floor(std::sqrt(rc * rc - double(j) * j))));
    std::vector<double> row(size_t(n + 1) * n);
    for (int s = 0; s < 3; s++) {
        for (int j = 0; j < n; j++) {
            row[size_t(j) * (n + 1)] = 0;
            for (int i = 0; i < n; i++) row[size_t(j) * (n + 1) + i + 1] = row[size_t(j) * (n + 1) + i] + left[size_t(j) * n + i];
        }
        double best = 0;
        int bi = 0, bj = 0;
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
            if (heat[size_t(j) * n + i] == 0) continue;
            bool taken = false;
            for (const Spot& p : res.spots) if (std::hypot(double(p.i - i), double(p.j - j)) * cell < apart) { taken = true; break; }
            if (taken) continue;
            double v = 0;
            for (int q = std::max(-ri, -j); q <= std::min(ri, n - 1 - j); q++) {
                const size_t at = size_t(j + q) * (n + 1);
                const int a = std::max(0, i - span[size_t(q + ri)]), b = std::min(n - 1, i + span[size_t(q + ri)]);
                v += row[at + b + 1] - row[at + a];
            }
            if (v > best) { best = v; bi = i; bj = j; }
        }
        if (!(best > 0)) break;
        res.spots.push_back({bi, bj, X(bi), Y(bj), best});
        for (int q = -ri; q <= ri; q++) for (int i = bi - span[size_t(q + ri)]; i <= bi + span[size_t(q + ri)]; i++)
            if (bj + q >= 0 && bj + q < n && i >= 0 && i < n) left[size_t(bj + q) * n + i] = 0;
    }
    // smallest areas holding half and 80% of the odds, and the share on the side away from the pull center
    std::vector<float> order;
    for (float v : heat) if (v > 0) order.push_back(v);
    std::sort(order.begin(), order.end(), [](float a, float b) { return a > b; });
    double run = 0;
    for (float v : order) {
        run += v;
        if (res.level50 == 0 && run >= .5) res.level50 = v;
        if (run >= .8) { res.level80 = v; break; }
    }
    const double vx = x - g.cx, vy = y - g.cy;
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) if ((i - half) * vx + (j - half) * vy > 0) res.out += heat[size_t(j) * n + i];
    res.heat = std::move(heat);
    return res;
}

std::vector<LocationShare> PredictionEngine::histogram(int mapIndex, const Prediction& p) const {
    std::vector<LocationShare> out;
    if (!p.hasOdds() || mapIndex < 0 || mapIndex >= int(data_->maps.size())) return out;
    const MapInfo& map = data_->maps[size_t(mapIndex)];
    std::vector<double> share(map.pois.size(), 0);
    double total = 0;
    for (int j = 0; j < p.n; j++) for (int i = 0; i < p.n; i++) {
        const double v = p.heat[size_t(j) * p.n + i];
        if (v <= 0) continue;
        const int poi = assignPoi(map, p.cellX(i), p.cellY(j));
        if (poi < 0) continue;
        share[size_t(poi)] += v;
        total += v;
    }
    if (!(total > 0)) return out;
    for (size_t i = 0; i < share.size(); i++) if (share[i] > 0) out.push_back({int(i), map.pois[i].name, share[i] / total});
    std::stable_sort(out.begin(), out.end(), [](const LocationShare& a, const LocationShare& b) { return a.share > b.share; });
    return out;
}

// Marching squares: each grid square whose corners straddle the level gets one or two line pieces, and the pieces
// are chained into loops. Edges are numbered so that a piece's end is the next piece's start.
std::vector<std::vector<Point>> PredictionEngine::contour(const Prediction& p, double level) {
    std::vector<std::vector<Point>> loops;
    if (!p.hasOdds() || !(level > 0)) return loops;
    static const std::vector<std::pair<int, int>> TURNS[16] = {
        {}, {{3, 0}}, {{0, 1}}, {{3, 1}}, {{1, 2}}, {{3, 0}, {1, 2}}, {{0, 2}}, {{3, 2}},
        {{2, 3}}, {{2, 0}}, {{0, 1}, {2, 3}}, {{2, 1}}, {{1, 3}}, {{1, 0}}, {{0, 3}}, {}};
    const int n = p.n, w = n + 3;
    const auto at = [&](int i, int j) { return i < 0 || j < 0 || i >= n || j >= n ? 0.0 : double(p.heat[size_t(j) * n + i]); };
    const auto cut = [&](double a, double b) { return (level - a) / (b - a); };
    struct Piece { int to; Point from; };
    std::unordered_map<int, Piece> next;
    std::vector<int> order;                                      // the pieces in the order they were found
    for (int j = -1; j < n; j++) for (int i = -1; i < n; i++) {
        const double a = at(i, j), b = at(i + 1, j), d = at(i + 1, j + 1), e = at(i, j + 1);
        const int code = (a >= level) + 2 * (b >= level) + 4 * (d >= level) + 8 * (e >= level);
        if (!code || code == 15) continue;
        const int id[4] = {2 * ((j + 1) * w + i + 1), 2 * ((j + 1) * w + i + 2) + 1, 2 * ((j + 2) * w + i + 1), 2 * ((j + 1) * w + i + 1) + 1};
        const auto xy = [&](int edge) -> Point {
            switch (edge) {
                case 0: return {i + cut(a, b), double(j)};
                case 1: return {i + 1.0, j + cut(b, d)};
                case 2: return {i + cut(e, d), j + 1.0};
                default: return {double(i), j + cut(a, e)};
            }
        };
        for (const auto& [fromEdge, toEdge] : TURNS[code]) {
            if (!next.count(id[fromEdge])) order.push_back(id[fromEdge]);
            next[id[fromEdge]] = {id[toEdge], xy(fromEdge)};
        }
    }
    for (int start : order) {
        std::vector<Point> loop;
        int key = start;
        for (auto it = next.find(key); it != next.end(); it = next.find(key)) {
            loop.push_back({p.x + (it->second.from.x - p.half) * p.cell, p.y + (it->second.from.y - p.half) * p.cell});
            key = it->second.to;
            next.erase(it);
        }
        if (loop.size() >= 6) loops.push_back(std::move(loop));
    }
    return loops;
}

} // namespace rp
