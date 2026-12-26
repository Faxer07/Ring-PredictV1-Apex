// Paints a made-up screenshot of the in-game map: a map picture placed in a frame, the storm outside one ring and the
// next ring inside it. tools/synthetic_shot.js paints the same picture in JavaScript, pixel for pixel, so everything
// here is whole-number arithmetic. Positions and sizes are in half pixels where the name ends in 2.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include <opencv2/core.hpp>

namespace synthetic {

struct Ring {
    bool on = false;
    int n = 0, cx2 = 0, cy2 = 0, r2 = 0;
    std::string style = "both";        // next ring only: "dim", "line" or "both"
};

struct Shot {
    int W = 640, H = 360;
    int x0 = 0, y0 = 0, side = 0;      // the map square on the screen, in pixels; it may reach past the frame
    Ring storm, next;
    bool furniture = false;
    int clutter = 0;                   // 0, or a seed for names, icons and grain
};

class Lcg {
public:
    explicit Lcg(uint32_t seed) : s_(seed) {}
    int operator()(int n) {
        s_ = (s_ * 1103515245u + 12345u) & 0x7fffffffu;
        return int((s_ >> 8) % uint32_t(n));
    }
private:
    uint32_t s_;
};

namespace detail {
inline void box(cv::Mat& out, int x, int y, int w, int h, const int col[3], int share) {
    for (int j = std::max(0, y); j < std::min(out.rows, y + h); ++j)
        for (int i = std::max(0, x); i < std::min(out.cols, x + w); ++i) {
            cv::Vec3b& p = out.at<cv::Vec3b>(j, i);                 // stored blue, green, red
            for (int k = 0; k < 3; ++k) p[2 - k] = uchar((p[2 - k] * (256 - share) + col[k] * share) >> 8);
        }
}
} // namespace detail

// tile: the map picture, 8-bit BGR. Gives an 8-bit BGR picture of c.W by c.H.
inline cv::Mat paint(const Shot& c, const cv::Mat& tile) {
    const int BG[3] = {10, 12, 18}, STORM[3] = {255, 96, 24};
    const int STORM_SHARE = 90, DIM = 64, LINE2 = 2;
    cv::Mat out(c.H, c.W, CV_8UC3, cv::Scalar(BG[2], BG[1], BG[0]));
    using detail::box;
    if (c.furniture) {
        const int edge[3] = {70, 72, 80}, panel[3] = {24, 26, 34}, text[3] = {200, 200, 205}, legend[3] = {30, 32, 40}, small[3] = {180, 180, 186};
        box(out, 8, 40, 112, 150, edge, 256);
        box(out, 9, 41, 110, 148, panel, 256);
        for (int n = 0; n < 5; ++n) box(out, 18, 54 + n * 26, 60 + (n * 13) % 30, 5, text, 256);
        box(out, c.W - 118, c.H - 70, 104, 54, legend, 256);
        for (int n = 0; n < 3; ++n) box(out, c.W - 108, c.H - 60 + n * 14, 70 - n * 12, 4, small, 256);
    }
    const int tw = tile.cols, th = tile.rows;
    const int64_t scaleX = int64_t(tw) * 128, scaleY = int64_t(th) * 128;
    for (int j = 0; j < c.H; ++j)
        for (int i = 0; i < c.W; ++i) {
            const int X = 2 * i + 1 - 2 * c.x0, Y = 2 * j + 1 - 2 * c.y0;
            if (X < 0 || Y < 0 || X >= 2 * c.side || Y >= 2 * c.side) continue;
            const int tx = int(X * scaleX / c.side) - 128, ty = int(Y * scaleY / c.side) - 128;
            const int ax = tx >> 8, ay = ty >> 8, fx = tx & 255, fy = ty & 255;
            const int a0 = std::max(ax, 0), a1 = std::min(ax + 1, tw - 1), b0 = std::max(ay, 0), b1 = std::min(ay + 1, th - 1);
            bool far = false, burning = false, line = false;
            if (c.next.on) {
                const int64_t dx = 2 * i + 1 - c.next.cx2, dy = 2 * j + 1 - c.next.cy2, d = dx * dx + dy * dy;
                const int64_t lo = std::max(0, c.next.r2 - LINE2), hi = c.next.r2 + LINE2;
                far = d >= int64_t(c.next.r2) * c.next.r2;
                line = c.next.style != "dim" && d >= lo * lo && d < hi * hi;
                if (c.next.style == "line") far = false;
            }
            if (c.storm.on) {
                const int64_t dx = 2 * i + 1 - c.storm.cx2, dy = 2 * j + 1 - c.storm.cy2;
                burning = dx * dx + dy * dy >= int64_t(c.storm.r2) * c.storm.r2;
            }
            cv::Vec3b& p = out.at<cv::Vec3b>(j, i);
            for (int k = 0; k < 3; ++k) {                           // k: red, green, blue
                const int ch = 2 - k;
                const int top = tile.at<cv::Vec3b>(b0, a0)[ch] * (256 - fx) + tile.at<cv::Vec3b>(b0, a1)[ch] * fx;
                const int low = tile.at<cv::Vec3b>(b1, a0)[ch] * (256 - fx) + tile.at<cv::Vec3b>(b1, a1)[ch] * fx;
                int v = (top * (256 - fy) + low * fy + 32768) >> 16;
                if (far) v = (v * (256 - DIM)) >> 8;
                if (burning) v = (v * (256 - STORM_SHARE) + STORM[k] * STORM_SHARE) >> 8;
                if (line) v = (v * 51 + 255 * 205) >> 8;
                p[ch] = uchar(v);
            }
        }
    if (c.clutter) {
        Lcg rnd{uint32_t(c.clutter)};
        const int name[3] = {232, 232, 232}, icon[3] = {250, 210, 80};
        for (int n = 0; n < 34; ++n) {
            const int w = 8 + rnd(21);
            const int x = c.x0 + rnd(std::max(1, c.side - w));
            const int y = c.y0 + rnd(std::max(1, c.side - 4));
            const int h = 3 + rnd(2);
            box(out, x, y, w, h, name, 200);
        }
        for (int n = 0; n < 12; ++n) {
            const int x = c.x0 + rnd(std::max(1, c.side - 5));
            const int y = c.y0 + rnd(std::max(1, c.side - 5));
            box(out, x, y, 5, 5, icon, 256);
        }
        for (int j = 0; j < c.H; ++j)
            for (int i = 0; i < c.W; ++i) {
                cv::Vec3b& p = out.at<cv::Vec3b>(j, i);
                for (int k = 0; k < 3; ++k) p[2 - k] = uchar(std::clamp(int(p[2 - k]) + rnd(7) - 3, 0, 255));
            }
    }
    return out;
}

// Pictures with no map in them. kind: "noise", "gradient" or "desktop"
inline cv::Mat paintOther(const std::string& kind, int W, int H, int seed) {
    cv::Mat out(H, W, CV_8UC3);
    Lcg rnd{uint32_t(seed)};
    if (kind == "noise") {
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                cv::Vec3b& p = out.at<cv::Vec3b>(j, i);
                for (int k = 0; k < 3; ++k) p[2 - k] = uchar(rnd(256));
            }
        return out;
    }
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) out.at<cv::Vec3b>(j, i) = cv::Vec3b(90, uchar(30 + j * 160 / H), uchar(20 + i * 200 / W));
    if (kind == "gradient") return out;
    using detail::box;
    for (int n = 0; n < 6; ++n) {
        const int w = 120 + rnd(220);
        const int h = 80 + rnd(160);
        const int x = rnd(W - 60) - 30;
        const int y = rnd(H - 40) - 20;
        const int shade = 215 + rnd(36);
        const int window[3] = {shade, shade, shade};
        box(out, x, y, w, h, window, 256);
        const int r = 40 + rnd(60);
        const int g = 60 + rnd(80);
        const int b = 120 + rnd(100);
        const int bar[3] = {r, g, b};
        box(out, x, y, w, 12, bar, 256);
        const int text[3] = {60, 60, 66};
        for (int line = 0; line * 9 + 22 < h - 6; ++line) {
            const int length = 20 + rnd(std::max(1, w - 40));
            box(out, x + 8, y + 20 + line * 9, length, 3, text, 256);
        }
    }
    for (int n = 0; n < 40; ++n) {
        const int x = rnd(W);
        const int r = rnd(256);
        const int g = rnd(256);
        const int b = rnd(256);
        const int icon[3] = {r, g, b};
        box(out, x, H - 22, 14, 14, icon, 256);
    }
    return out;
}

// The picture turned upside down: looks like a map, but is none the detector knows
inline cv::Mat upsideDown(const cv::Mat& tile) {
    cv::Mat out;
    cv::flip(tile, out, -1);
    return out;
}

} // namespace synthetic
