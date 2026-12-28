// Finds the in-game map on a screenshot, or on a photo of the screen, and reads the rings off it. Pixels are all it
// looks at.
//
//   1. MapFinder: which map is it, and where does it lie? Width and height apart, so a stretched game is no trouble.
//   2. MapSheet: the map is cut out, laid flat and compared with the map's own picture in every detail.
//   3. RingReader: what the game has painted over the map is parted into the storm and the rings.
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "DataModels.h"
#include "MapFinder.h"
#include "RingReader.h"

namespace rp {

// One map the detector can recognize
struct MapReference {
    std::vector<cv::Mat> pictures;                   // the map as the game draws it, 8-bit BGR, 512 by 512; more than one when it was redrawn
    std::vector<std::array<double, 5>> ringRadii;    // Rings 1 to 5 as fractions of the picture's width: today's sizes, then older ones
};

// The references for a data set's maps, in the same order. `load` gives the picture for a file name (BGR, any size),
// or an empty Mat when it cannot be read: such a picture is left out.
std::vector<MapReference> mapReferences(const DataSet& data, const std::function<cv::Mat(const std::string& file)>& load);

struct Detection {
    int mapIndex = -1;                 // -1: no map
    double strength = 0;               // how much of the detail agrees with the map's own picture, 0 to 1
    cv::Rect2d map;                    // where the whole map lies, in pixels of the picture that was read: wider than tall when the game is stretched, and larger than the panel when the map is zoomed in
    cv::Rect panel;                    // the part of the picture that shows the map
    double hidden = 0;                 // share of the panel of which nothing is known: transparent in a screenshot, burnt out by light in a photo
    std::vector<DetectedRing> rings;   // smallest number first; the last one is the newest ring
    cv::Mat flat;                      // the part of the map that shows, laid flat (8-bit BGR)
    cv::Rect2d shown;                  // which part of the map that is, 0 to 1 across the map
    std::array<cv::Point2d, 4> corners{};   // of the whole map in the picture: top left, top right, bottom right, bottom left
    bool photo = false;                // read as a photo of a screen
    bool found() const { return mapIndex >= 0; }
};

enum class Confidence { Low, Medium, High };
// How far to trust a map match of this strength. Low is anything accepted at all (MapDetector::kAccept), Medium from
// 0.25, High from 0.40. Screenshots of the game score 0.4 to 0.85.
Confidence mapConfidence(double strength);
// How far to trust a ring with this score. High from 2.2, Medium from 1.4. Rings on screenshots of the game score 1.4
// to 4.6; what is no ring stays under 0.6.
Confidence ringConfidence(double score);

class MapDetector {
public:
    static constexpr double kAccept = 0.17;          // a weaker match is "no map"

    explicit MapDetector(std::vector<MapReference> maps);
    ~MapDetector();
    MapDetector(const MapDetector&) = delete;
    MapDetector& operator=(const MapDetector&) = delete;

    // A screenshot of any size and shape: 8-bit BGR, BGRA or gray. Safe to call from several threads at once.
    // Fully transparent pixels (alpha 0) are holes: nothing is known there, so they are neither map nor ring.
    Detection detect(const cv::Mat& image) const;
    // A photo of a screen, taken with a phone from any angle. Same kinds of picture; there are no holes.
    Detection detectInPhoto(const cv::Mat& photo, PhotoLook how = PhotoLook::Whole) const;
    // A picture that may be either, as they lie side by side in a phone's library
    Detection detectInEither(const cv::Mat& picture) const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

} // namespace rp
