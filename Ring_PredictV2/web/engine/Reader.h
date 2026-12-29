// The map reader for the browser. Pictures come in as raw pixels, because the browser decodes them itself, and answers go
// out as JSON. site/js/reader-worker.js is the other side.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "DataModels.h"
#include "MapDetector.h"

namespace rp::web {

class Reader {
public:
    // How the picture came about
    enum class Look {
        Screen = 0,                    // the screen itself: the map lies straight
        Photo = 1,                     // a photo of a screen
        Glance = 2,                    // one frame of the running camera: quicker, and it may miss a hard one
        Either = 3                     // a picture from the library: a screenshot or a photo
    };

    // The maps to tell apart, given as the text of maps.json. Answers with the files of the pictures they are told by, as
    // a JSON list. Throws DataError when the text is no use.
    std::string setMaps(const std::string& mapsJson);
    // Room for a picture of this size, four bytes a pixel (red, green, blue, alpha), to be filled by the caller
    unsigned char* room(int width, int height);
    void keepAs(const std::string& file);                // the picture in the room is this file
    void learn();                                        // that was the last file: get ready to compare
    bool isReady() const { return detector_ != nullptr; }

    // Reads the picture in the room. onlyMap: compare it with that map alone; -1: with all of them.
    std::string read(Look look, int onlyMap);
    const cv::Mat& flat() const { return flat_; }        // the part of the map that shows, laid flat (RGBA)

private:
    std::unique_ptr<DataSet> data_;
    std::map<std::string, cv::Mat> files_;
    std::vector<MapReference> references_;
    std::unique_ptr<MapDetector> detector_;
    std::map<int, std::unique_ptr<MapDetector>> alone_;  // detectors that know one map, made when asked for
    cv::Mat room_, flat_;
};

} // namespace rp::web
