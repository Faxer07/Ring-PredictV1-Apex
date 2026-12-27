// Paints a made-up screen of the game with the map open. How the game draws it was measured on screenshots of
// Season 31: where the map panel lies for each shape of screen, how strongly the storm, the pale next ring and the green
// revealed ring tint the map, and what else is on the screen. The scene around the panel is only there to be in the way.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

namespace gamescreen {

struct Ring {                          // on the map, which is 1 wide and 1 high
    double u = 0, v = 0, r = 0;
    bool on() const { return r > 0; }
};

struct Scene {
    int W = 1920, H = 1080;            // the whole picture
    cv::Rect window;                   // the game in a window on a desktop of that size; empty: it fills the picture
    double shape = 0;                  // width to height the game renders at when that is stretched to its window; 0: not stretched
    double zoom = 1;
    cv::Point2d middle{.5, .5};        // the spot of the map in the middle of the panel
    Ring storm;                        // red outside of this circle
    bool closing = false;              // the storm is moving: its red is deeper
    Ring next, revealed;               // the pale disc and the green disc
    double glow = 1;                   // strength of the pale disc: it pulses while the player is outside of it
    cv::Point2d player{.5, .5};
    int seed = 1;
};

struct Painted {
    cv::Mat picture;                   // 8-bit BGR
    cv::Rect2d map;                    // where the whole map lies in it; larger than the panel when zoomed in
    cv::Rect2d panel;                  // where it shows
};

namespace detail {

// How opaque a disc is at this share of its radius: faint in the middle, brightest at the rim
inline double discAt(double d) {
    static const std::pair<double, double> curve[] = {{0, .09}, {.125, .09}, {.33, .12}, {.6, .12}, {.655, .14}, {.715, .185}, {.745, .235}, {.775, .28},
                                                      {.835, .355}, {.895, .42}, {.923, .46}, {.941, .49}, {.966, .51}, {.98, .51}, {.984, .57}, {1, .57}};
    for (size_t i = 1; i < std::size(curve); ++i)
        if (d <= curve[i].first) {
            const auto [a, from] = curve[i - 1];
            const auto [b, to] = curve[i];
            return from + (to - from) * (d - a) / (b - a);
        }
    return 0;
}

inline void write(cv::Mat& out, const std::string& text, cv::Point at, double scale, const cv::Scalar& color = {255, 255, 255}) {
    const int width = std::max(1, cvRound(scale * 2));
    cv::putText(out, text, at, cv::FONT_HERSHEY_SIMPLEX, scale, {0, 0, 0}, width + 2, cv::LINE_AA);
    cv::putText(out, text, at, cv::FONT_HERSHEY_SIMPLEX, scale, color, width, cv::LINE_AA);
}

inline void shade(cv::Mat& out, cv::Rect box, const cv::Scalar& color, double share) {
    box &= cv::Rect(0, 0, out.cols, out.rows);
    if (box.empty()) return;
    cv::Mat part = out(box);
    cv::addWeighted(part, 1 - share, cv::Mat(part.size(), part.type(), color), share, 0, part);
}

} // namespace detail

// Pictures with no map in them. kind: "noise", "gradient", "desktop" or "game" (a view of the world, no map open)
inline cv::Mat paintOther(const std::string& kind, int W, int H, int seed) {
    cv::RNG dice{uint64_t(seed) + 77};
    cv::Mat out(H, W, CV_8UC3);
    if (kind == "noise") {
        dice.fill(out, cv::RNG::UNIFORM, 0, 256);
        return out;
    }
    for (int y = 0; y < H; ++y) out.row(y).setTo(cv::Scalar(190 - 110.0 * y / H, 150 - 90.0 * y / H, 120 - 70.0 * y / H));
    if (kind == "gradient") return out;
    if (kind == "game") {
        for (int n = 0; n < 14; ++n) {                                              // hills, walls and boxes
            const int x = dice.uniform(-W / 8, W), top = dice.uniform(H / 3, H), w = dice.uniform(W / 20, W / 3), tone = dice.uniform(30, 190);
            const std::vector<cv::Point> shape{{x, H}, {x + w / 5, top}, {x + w, top + dice.uniform(-H / 10, H / 10)}, {x + w + w / 6, H}};
            cv::fillConvexPoly(out, shape, cv::Scalar(tone, tone * .95, tone * dice.uniform(.8, 1.1)), cv::LINE_AA);
        }
        for (int n = 0; n < 300; ++n) {                                             // and the grain of their surfaces
            const cv::Point at(dice.uniform(0, W), dice.uniform(H / 3, H));
            cv::line(out, at, at + cv::Point(dice.uniform(-40, 40), dice.uniform(-12, 12)), cv::Scalar::all(dice.uniform(20, 210)), 1 + n % 3, cv::LINE_AA);
        }
        return out;
    }
    for (int n = 0; n < 6; ++n) {                                                   // windows with text in them
        const cv::Rect box(dice.uniform(-30, W - 60), dice.uniform(-20, H - 40), W / 6 + dice.uniform(0, W / 4), H / 6 + dice.uniform(0, H / 3));
        cv::rectangle(out, box, cv::Scalar::all(dice.uniform(20, 250)), cv::FILLED);
        cv::rectangle(out, cv::Rect(box.x, box.y, box.width, 28), cv::Scalar(dice.uniform(60, 220), dice.uniform(60, 140), dice.uniform(30, 110)), cv::FILLED);
        for (int y = box.y + 52; y < box.br().y - 10; y += 21)
            cv::putText(out, std::string("The quick brown fox jumps over the lazy dog 0123456789").substr(size_t(dice.uniform(0, 20)), size_t(box.width / 14)),
                        {box.x + 12, y}, cv::FONT_HERSHEY_SIMPLEX, .5, cv::Scalar::all(dice.uniform(70, 170)), 1, cv::LINE_AA);
    }
    for (int x = 20; x + 34 < W; x += 52)                                           // the task bar
        cv::rectangle(out, cv::Rect(x, H - 42, 34, 34), cv::Scalar(dice.uniform(0, 255), dice.uniform(0, 255), dice.uniform(0, 255)), cv::FILLED);
    return out;
}

// `tile`: the map's picture, 8-bit BGR, square
inline Painted paint(const Scene& s, const cv::Mat& tile) {
    using detail::shade;
    using detail::write;
    Painted out;
    out.picture = paintOther(s.window.empty() ? "game" : "desktop", s.W, s.H, s.seed);
    const cv::Rect window = s.window.empty() ? cv::Rect(0, 0, s.W, s.H) : s.window;
    cv::Mat game = out.picture(window);
    if (!s.window.empty()) paintOther("game", window.width, window.height, s.seed).copyTo(game);
    const double W = window.width, H = window.height, shape = s.shape > 0 ? s.shape : W / H;

    // The panel is square on the game's own picture. Screens narrower than 1.6 to 1 get bars above and below.
    const bool wide = shape >= 1.7;
    const double areaH = wide ? H : H * std::min(1.0, shape / 1.6), areaY = (H - areaH) / 2;
    const double panelH = areaH * (wide ? .94 : .79), panelW = panelH * (W / H) / shape;
    const cv::Rect panel(cvRound(W / 2 - panelW / 2), cvRound(areaY + .47 * areaH - panelH / 2), cvRound(panelW), cvRound(panelH));
    const cv::Size2d size(panelW * s.zoom, panelH * s.zoom);
    const cv::Rect2d map(W / 2 - s.middle.x * size.width, areaY + .47 * areaH - s.middle.y * size.height, size.width, size.height);
    out.panel = cv::Rect2d(panel) + cv::Point2d(window.tl());
    out.map = map + cv::Point2d(window.tl());

    // What lies around it
    const double px = H / 1080;
    const auto at = [&](double x, double y) { return cv::Point(cvRound(x), cvRound(y)); };
    shade(game, {0, 0, cvRound(.22 * W), cvRound(.33 * H)}, {150, 150, 150}, .6);
    write(game, "DAILY CHALLENGES", at(.05 * W, .06 * H), .7 * px);
    for (int n = 0; n < 5; ++n) write(game, "Survive " + std::to_string(n + 2) + " ring closings  0/" + std::to_string(3 * n + 4), at(.03 * W, (.12 + .045 * n) * H), .55 * px, {200, 200, 200});
    write(game, "18 SQUADS LEFT", at(.86 * W, .06 * H), .7 * px);
    shade(game, {cvRound(.795 * W), cvRound(.44 * H), cvRound(.2 * W), cvRound(.48 * H)}, {25, 22, 20}, .85);
    write(game, "MAP FEATURES", at(.81 * W, .48 * H), .8 * px);
    for (int n = 0; n < 5; ++n) {
        cv::circle(game, at(.825 * W, (.535 + .08 * n) * H), cvRound(22 * px), cv::Scalar(60 * n, 200 - 30 * n, 90 + 35 * n), cv::FILLED, cv::LINE_AA);
        write(game, "Respawn Beacon", at(.85 * W, (.53 + .08 * n) * H), .6 * px);
    }
    game(cv::Rect(0, cvRound(areaY + .945 * areaH), cvRound(W), cvRound(H) - cvRound(areaY + .945 * areaH))).setTo(cv::Scalar(5, 5, 5));
    for (int n = 0; n < 6; ++n) write(game, n % 2 ? "SET WAYPOINT" : "Close Map", at((.04 + .16 * n) * W, areaY + .98 * areaH), .6 * px);

    // The map, a little flatter in contrast than its picture, and what the game paints over it
    cv::Mat drawn = tile, colors;
    if (size.width < tile.cols || size.height < tile.rows)
        cv::resize(tile, drawn, cv::Size(std::min(tile.cols, cvRound(size.width)), std::min(tile.rows, cvRound(size.height))), 0, 0, cv::INTER_AREA);
    const double kx = drawn.cols / size.width, ky = drawn.rows / size.height;
    cv::warpAffine(drawn, colors, cv::Matx23d(kx, 0, (panel.x + .5 - map.x) * kx - .5, 0, ky, (panel.y + .5 - map.y) * ky - .5), panel.size(), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    colors.convertTo(colors, CV_32FC3, .88, -1);
    const double sharp = size.height;                                               // pixels to one map height: edges are one pixel soft
    const cv::Vec3f stormKeeps = s.closing ? cv::Vec3f(.55f, .33f, .02f) : cv::Vec3f(.77f, .56f, .24f), stormAdds = s.closing ? cv::Vec3f(4, 32, 104) : cv::Vec3f(-5, 26, 100);
    const cv::Vec3f lineKeeps(.42f, .33f, .15f), lineAdds(-6, 8, 50), pale(118, 122, 127);
    const auto share = [&](double distance, double radius) { return std::clamp((radius - distance) * sharp + .5, 0.0, 1.0); };    // 1 inside, 0 outside
    for (int y = 0; y < panel.height; ++y) {
        cv::Vec3f* row = colors.ptr<cv::Vec3f>(y);
        const double v = (panel.y + y + .5 - map.y) / map.height;
        for (int x = 0; x < panel.width; ++x) {
            const double u = (panel.x + x + .5 - map.x) / map.width;
            cv::Vec3f& p = row[x];
            if (s.storm.on()) {
                const double d = std::hypot(u - s.storm.u, v - s.storm.v);
                const float in = float(share(d, s.storm.r)), line = float(share(d, s.storm.r * 1.018)) - in, out = 1 - in - line;
                p = p * in + (p.mul(lineKeeps) + lineAdds) * line + (p.mul(stormKeeps) + stormAdds) * out;
            }
            if (s.next.on()) {
                const double d = std::hypot(u - s.next.u, v - s.next.v);
                const float a = float(detail::discAt(std::min(1.0, d / s.next.r)) * s.glow * share(d, s.next.r));
                p = p * (1 - a) + pale * a;
            }
            if (s.revealed.on()) {
                const double d = std::hypot(u - s.revealed.u, v - s.revealed.v);
                const float a = float(detail::discAt(std::min(1.0, d / s.revealed.r)) * .8 * share(d, s.revealed.r));
                p[1] = p[1] * (1 - a) + 140 * a;
            }
        }
    }
    cv::Mat shown = game(panel);
    colors.convertTo(shown, CV_8UC3);

    // Names, icons, the cursor's lines and the player
    cv::RNG dice{uint64_t(s.seed) + 5};
    const auto onPanel = [&](double u, double v) { return at(map.x + u * map.width - panel.x, map.y + v * map.height - panel.y); };
    for (int n = 0; n < 60; ++n) {
        const cv::Point p = onPanel(dice.uniform(.05, .95), dice.uniform(.05, .95));
        const cv::Scalar color = n % 3 == 0 ? cv::Scalar(40, 235, 235) : n % 3 == 1 ? cv::Scalar(230, 160, 40) : cv::Scalar(60, 60, 220);
        cv::circle(shown, p, std::max(1, cvRound(2.4 * px)), color, cv::FILLED, cv::LINE_AA);
    }
    for (int n = 0; n < 14; ++n) {
        const cv::Point p = onPanel(dice.uniform(.06, .94), dice.uniform(.06, .94));
        const int r = std::max(3, cvRound(12 * px));
        const std::vector<cv::Point> diamond{p + cv::Point(0, -r), p + cv::Point(r, 0), p + cv::Point(0, r), p + cv::Point(-r, 0)};
        cv::fillConvexPoly(shown, diamond, {15, 15, 15}, cv::LINE_AA);
        cv::polylines(shown, diamond, true, {240, 240, 240}, std::max(1, cvRound(1.5 * px)), cv::LINE_AA);
    }
    const char* names[] = {"SKULLTOWN", "THE PYLON", "ECHO HQ", "RESORT", "LANDSLIDE", "CASCADE FALLS", "TOWN SQUARE", "BAROMETER", "GARDENS", "THE CORE", "DOCKS", "HEIGHTS", "NORTH PAD", "THE MILL"};
    for (const char* name : names) write(shown, name, onPanel(dice.uniform(.04, .82), dice.uniform(.06, .96)), .5 * px);
    const cv::Point cross(dice.uniform(0, panel.width), dice.uniform(0, panel.height)), me = onPanel(s.player.x, s.player.y);
    shade(shown, {cross.x, 0, std::max(1, cvRound(2 * px)), panel.height}, {235, 235, 235}, .7);
    shade(shown, {0, cross.y, panel.width, std::max(1, cvRound(2 * px))}, {235, 235, 235}, .7);
    if (s.next.on() && std::hypot(s.player.x - s.next.u, s.player.y - s.next.v) > s.next.r)
        cv::line(shown, me, onPanel(s.next.u, s.next.v), {40, 110, 235}, std::max(1, cvRound(3 * px)), cv::LINE_AA);
    const int arrow = std::max(4, cvRound(11 * px));
    cv::fillConvexPoly(shown, std::vector<cv::Point>{me + cv::Point(0, -arrow), me + cv::Point(arrow * 2 / 3, arrow), me + cv::Point(-arrow * 2 / 3, arrow)}, {20, 230, 250}, cv::LINE_AA);

    cv::Mat grain(out.picture.size(), CV_16SC3), noisy;
    dice.fill(grain, cv::RNG::NORMAL, 0, 2);
    cv::add(out.picture, grain, noisy, cv::noArray(), CV_8U);
    out.picture = noisy;
    return out;
}

} // namespace gamescreen
