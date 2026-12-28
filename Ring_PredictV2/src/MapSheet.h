// The map cut out of a picture and laid flat: 512 by 512, the whole map from edge to edge, whatever its size, shape
// and zoom in the picture. With the map's own picture taken away, what the game has painted on top is left: the storm,
// the rings, names and marks.
//
// A photo of a screen is laid flat the same way, from the view the finder gives (MapFinder.h). What a flat view cannot
// know is measured on the map's detail and taken out as well: a curved monitor, the bend of the phone's lens, and the
// colors, which every phone sets as it sees fit. Where light on the screen has burnt out the photo, the map counts as
// hidden.
#pragma once

#include <opencv2/core.hpp>

namespace rp {

const int kSheetSide = 512;

// One of a map's own pictures, ready to be compared with
struct MapDrawing {
    MapDrawing() = default;
    explicit MapDrawing(const cv::Mat& bgr);         // 8-bit BGR, kSheetSide by kSheetSide
    cv::Mat colors;
    cv::Mat texture;                                 // its fine detail, evened out: about -2 to 2
};

struct MapSheet {
    cv::Rect2d square;                               // where the whole map lies in the picture, measured on all of its detail
    cv::Rect2d shown;                                // the part of the map the picture shows, 0 to 1 across the map
    double strength = 0;                             // how much of the detail there agrees with the map's: 0 to 1
    cv::Mat covered;                                 // not 0 where a hole lies over the part shown (CV_8U)
    double hidden = 0;                               // that, as a share of the part shown
    cv::Mat colors, map;                             // the picture and the map's own, both a little smoothed: blue, green, red (CV_32FC3)
    cv::Mat known;                                   // 1 where the picture shows the map, 0 elsewhere (CV_32F)
    cv::Mat flat;                                    // the map as the picture shows it, laid flat (CV_8UC3)
    bool photo = false;                              // out of a photo of a screen: light may lie over it
};

// `square`: where the map was found. `holes`: where it is not 0 nothing is known of the picture; may be empty.
MapSheet layFlat(const cv::Mat& bgr, const cv::Mat& holes, const cv::Rect2d& square, const MapDrawing& drawing);

// The same for a photo. `onto`: from a place on the map (0 to 1 each way) to pixels of the photo. The sheet's `square` is
// the upright rectangle around the map in the photo.
MapSheet layFlat(const cv::Mat& photo, const cv::Matx33d& onto, const MapDrawing& drawing);

// What the game has painted over the map: the picture minus the map, blue, green, red (CV_32FC3), NaN where nothing is
// known. How strongly the map shows through is measured where `where` is not 0 (CV_8U); empty means everywhere.
cv::Mat paintOver(const MapSheet& sheet, const cv::Mat& where = {});

} // namespace rp
