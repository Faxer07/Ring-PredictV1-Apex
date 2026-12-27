// Which map a picture shows, and where in the picture it lies.
//
// Points that stand out (corners of buildings, ends of roads, bends of the coast) are looked up in the picture and in
// each map's own pictures, and compared by what surrounds them (SIFT). A map that is there puts its points in the same
// arrangement, so the largest group of pairs that agree on one place says which map it is and where. Width and height
// are measured apart: a game that runs at 4 to 3 and is stretched to the whole screen shows a map a third wider than tall.
#pragma once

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

class MapFinder {
public:
    // For each map its pictures: 8-bit BGR, square, all of one map covering the same ground. A map may have none.
    explicit MapFinder(const std::vector<std::vector<cv::Mat>>& maps);

    // `picture`: 8-bit BGR. `holes`: where it is not 0 nothing is known of the picture; may be empty.
    MapPlace find(const cv::Mat& picture, const cv::Mat& holes = {}) const;

private:
    // Points of a picture, and a description of what each of them looks like: one row of numbers per point
    struct Points {
        std::vector<cv::Point2d> at;
        cv::Mat looks;
    };
    struct Drawing {
        int map = 0, number = 0;
        Points points;                 // places from 0 to 1 across the map
    };
    static Points pointsOf(const cv::Mat& bgr, const cv::Mat& usable);
    MapPlace look(const cv::Mat& bgr, const cv::Mat& usable) const;

    std::vector<Drawing> drawings_;
};

} // namespace rp
