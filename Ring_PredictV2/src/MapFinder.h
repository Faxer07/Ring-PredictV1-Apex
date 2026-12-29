// Which map a picture shows, and where in the picture it lies.
//
// Points that stand out (corners of buildings, ends of roads, bends of the coast) are looked up in the picture and in
// each map's own pictures, and compared by what surrounds them (SIFT). A map that is there puts its points in the same
// arrangement, so the largest group of pairs that agree on one place says which map it is and where. Width and height
// are measured apart: a game that runs at 4 to 3 and is stretched to the whole screen shows a map a third wider than tall.
//
// A photo of the screen shows the map at an angle and turned a little. There the pairs have to agree on a view of a flat
// map from anywhere in front of it, which four corners describe.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <opencv2/core.hpp>

namespace rp {

// Where the whole map lies in a picture. In a zoomed-in map this reaches past the part that shows, and past the picture.
struct MapPlace {
    int map = -1;                      // which one; -1: none
    int drawing = 0;                   // which of that map's pictures fits
    cv::Rect2d square;                 // in pixels of the picture
    int agreeing = 0;                  // points that say so
    bool found() const { return map >= 0; }
};

// Where the whole map lies in a photo of a screen
struct MapView {
    int map = -1;                      // which one; -1: none
    int drawing = 0;                   // which of that map's pictures fits
    cv::Matx33d onto;                  // from a place on the map (0 to 1 each way) to pixels of the photo
    int agreeing = 0;                  // points that say so
    bool found() const { return map >= 0; }
    cv::Point2d at(double x, double y) const;
};

// How long to look for the map in a photo
enum class PhotoLook {
    Whole,                             // a photo: again and closer when nothing is found, and also turned on its side
    Glance                             // a frame of a running camera: once, and only about upright. The next frame comes soon.
};

// Points of a picture, and a description of what each of them looks like. Two descriptions are the more alike, the larger
// the sum of the products of their numbers is.
struct PicturePoints {
    using Look = std::array<std::int16_t, 128>;
    std::vector<cv::Point2d> at;
    std::vector<Look> looks;
};

class MapFinder {
public:
    // For each map its pictures: 8-bit BGR, square, all of one map covering the same ground. A map may have none.
    explicit MapFinder(const std::vector<std::vector<cv::Mat>>& maps);

    // `picture`: 8-bit BGR. `holes`: where it is not 0 nothing is known of the picture; may be empty.
    MapPlace find(const cv::Mat& picture, const cv::Mat& holes = {}) const;
    // The same for a photo of a screen: 8-bit BGR, from any angle a player would hold a phone at
    MapView findInPhoto(const cv::Mat& photo, PhotoLook how = PhotoLook::Whole) const;

private:
    using Points = PicturePoints;
    struct Drawing {
        int map = 0, number = 0;
        Points points;                 // places from 0 to 1 across the map; those that stand out most come first
    };
    static cv::Mat evenGray(const cv::Mat& bgr);
    // Points that stand out in an even gray picture, and what they look like. A point's `angle` says how far the picture is
    // turned, in degrees; it is described as if it were turned back.
    static std::vector<cv::KeyPoint> standOut(const cv::Mat& gray, const cv::Mat& usable);
    static void strongestFirst(std::vector<cv::KeyPoint>& points, size_t most);
    static Points describe(const cv::Mat& gray, std::vector<cv::KeyPoint> points);
    MapPlace look(const cv::Mat& bgr, const cv::Mat& usable) const;
    // `hope`: how much there was to go on, also when nothing is found
    MapView lookInPhoto(const Points& mine, double turn, const cv::Size& size, int& hope) const;

    std::vector<Drawing> drawings_;
};

} // namespace rp
