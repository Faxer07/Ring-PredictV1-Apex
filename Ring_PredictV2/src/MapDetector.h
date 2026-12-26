// Finds the in-game map on a screenshot and reads the rings off it. Screen pixels are all it looks at.
//
// The method is Ring Predictor V1's (photo.js), carried over step by step onto OpenCV:
//   1. Which map, how big, where: the screenshot's fine texture is compared with each map picture's at many sizes
//      (cross-correlation by Fourier transform), and the best fit is settled at full detail.
//   2. The rings: the map picture is taken away from the screenshot, which leaves what the game painted on top.
//      The ring the storm has reached and the next ring are circles where that tint steps.
// On top of V1, a map that is small in the picture (a windowed game, an ultrawide or two-screen capture) is found
// by a wider search and then read again from a closer cut, a picture with no real detail is never taken for a map,
// the middle of a ring has to lie on the map, and parts of a picture can be marked as hidden.
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "DataModels.h"

namespace rp {

// One map the detector can recognize
struct MapReference {
    cv::Mat picture;                                 // the map as the game draws it, 8-bit BGR, 512 by 512; empty when there is none
    std::vector<std::array<double, 5>> ringRadii;    // Rings 1 to 5 as fractions of the picture's width: today's sizes, then older ones
};

// The references for a data set's maps, in the same order. `load` gives the picture for a file name (BGR, any size),
// or an empty Mat when it cannot be read.
std::vector<MapReference> mapReferences(const DataSet& data, const std::function<cv::Mat(const std::string& file)>& load);

struct DetectedRing {
    int n = 0;                         // ring number, 1 to 4
    double u = 0, v = 0;               // its middle on the map, 0 to 1 across the map picture
    double x = 0, y = 0, r = 0;        // its middle and radius in pixels of the picture that was read
    double score = 0;                  // how cleanly the tint steps across the circle: under 1 is faint, 3 and up is clear
    bool stormEdge = false;            // the storm starts at this circle, so this ring has closed
};

// What V1's reader makes of one picture no more than 640 pixels wide or tall
struct ShotReading {
    int map = -1;                      // -1: no map
    double strength = 0;               // 0 to 1: how much of the picture's detail agrees with the map's (1 is the picture itself)
    double size = 0, x = 0, y = 0;     // the picture's width in map widths, and where its top-left corner is on the map
    double coarse = 0;                 // strength of the first, rough fit
    double stormShare = 0;             // share of the picture that lies in the storm
    std::vector<DetectedRing> rings;   // smallest number first; the last one is the newest ring
};

struct Detection {
    int mapIndex = -1;                 // -1: no map
    double strength = 0;
    cv::Rect panel;                    // the part of the picture that shows the map
    double stormShare = 0;
    double hidden = 0;                 // share of the panel that is transparent in the picture, so nothing is known of it
    std::vector<DetectedRing> rings;   // smallest number first; the last one is the newest ring
    bool found() const { return mapIndex >= 0; }
};

enum class Confidence { Low, Medium, High };
// How far to trust a map match of this strength. Low is anything accepted at all (MapDetector::kAccept), Medium from
// 0.25, High from 0.40. Clean pictures of the right map score 0.6 to 0.95, pictures without a map under 0.15.
Confidence mapConfidence(double strength);
// How far to trust a ring with this score. High from 3.2, where V1 accepts a ring on its own; Medium from 1.9.
Confidence ringConfidence(double score);

class MapDetector {
public:
    static constexpr double kAccept = 0.17;          // V1's bar: a weaker match is "no map"

    explicit MapDetector(std::vector<MapReference> maps);
    ~MapDetector();
    MapDetector(const MapDetector&) = delete;
    MapDetector& operator=(const MapDetector&) = delete;

    // A screenshot of any size: 8-bit BGR, BGRA or gray. Safe to call from several threads at once.
    // Fully transparent pixels (alpha 0) are holes: nothing is known there, so they are neither map nor ring. When a
    // hole hides something of a ring, the ring is only given together with the one around it or inside it.
    Detection detect(const cv::Mat& image) const;
    // The V1 reading of a picture that is already small (8-bit BGR, at most 640 pixels wide or tall)
    ShotReading readShot(const cv::Mat& bgr) const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

} // namespace rp
