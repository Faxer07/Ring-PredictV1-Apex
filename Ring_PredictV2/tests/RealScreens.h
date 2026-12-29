// The real screenshots in fixtures/screens and what is to be found on them. They are from Season 31, December 2026. The
// picture is stretched, so that the map on it is a third wider than it is tall, as when a game that renders 4 to 3 fills
// a 16 to 9 screen. The positions were measured by hand. The plate with the player's name is painted over.
#pragma once

#include <vector>

#include <opencv2/core.hpp>

#include "MapDetector.h"

namespace realscreens {

struct Circle { int n; rp::RingKind kind; double u, v; };  // the middle on the map, 0 to 1
struct Screen {
    const char* file;
    const char* map;
    cv::Rect2d square;                                     // the whole map as it lies on the screen, in pixels
    std::vector<Circle> rings;
};
// The panel is 712 by 534 pixels on all of them and starts at x = 364. On the last two the map is zoomed in: the panel
// shows two thirds of it each way.
inline const std::vector<Screen> kScreens{
    {"storm-point-1", "STORM POINT", {363.6, 53.7, 712.5, 534.3}, {{1, rp::RingKind::Next, .6181, .5405}}},
    {"storm-point-1-scanned", "STORM POINT", {363.6, 54.7, 712.5, 534.3}, {{1, rp::RingKind::Next, .6180, .5405}, {2, rp::RingKind::Revealed, .5720, .4560}}},
    {"worlds-edge", "WORLD'S EDGE", {363.9, 51.0, 712.3, 534.2}, {{1, rp::RingKind::Next, .4155, .4356}}},
    {"storm-point-2", "STORM POINT", {363.6, 50.7, 712.5, 534.3}, {{1, rp::RingKind::Next, .5252, .3546}}},
    {"storm-point-2-closing", "STORM POINT", {363.6, 50.7, 712.4, 534.3}, {{1, rp::RingKind::Next, .5251, .3547}, {2, rp::RingKind::Revealed, .5811, .2091}}},
    {"storm-point-2-zoomed", "STORM POINT", {229.8, 16.7, 1068.4, 801.4}, {{1, rp::RingKind::Next, .5242, .3552}, {2, rp::RingKind::Revealed, .5811, .2089}}},
    {"storm-point-2-zoomed-left", "STORM POINT", {40.8, 50.7, 1068.6, 801.3}, {{1, rp::RingKind::Next, .5242, .3552}, {2, rp::RingKind::Revealed, .5811, .2089}}},
};

} // namespace realscreens
