// The words and figures on the Maps page and on a location's own page. Standard C++ only: the Windows program shows them
// in its windows (MapsPage.h, PoiCopy.h), the phone version in the browser (web/).
#pragma once

#include <string>
#include <vector>

#include "PoiStats.h"
#include "Session.h"

namespace rp {

// What stands where a number has not been measured yet
inline constexpr const char* kNoFigure = "N/A (PLACEHOLDER)";

struct PoiPage {
    std::string title;                 // "Energy Bank (on E-DISTRICT)"
    bool exists = false;               // false: there is no such location

    // One big figure with what it means under it
    struct Figure {
        std::string figure;            // "16.7%", "210 m", or kNoFigure
        std::string caption;
        std::vector<std::string> lines;            // further sentences, in order
        bool placeholder = false;
    };

    // COMMON ENDING ZONES: the page runs the predictor for a Ring 2 centered on the location and shows its answer
    std::string zonesLead;             // "Where the last ring closes when Ring 2 is centered on Energy Bank:"
    std::string zonesMissing;          // set instead when the location has no point on the map

    Figure frequency;                  // APPEARANCE FREQUENCY
    std::vector<Session::Bar> frequencyBars;       // this location, then an even split to compare with; empty for a placeholder

    Figure pull;                       // PULL CENTER RELATION

    // RING TRANSITIONS
    struct Step {
        std::string heading;           // "From Ring 3 to Ring 4"
        std::string lead;              // "In the 312 recorded games with Ring 3 centered on Vibe Isle, Ring 4 was centered on:"
        std::vector<Session::Bar> bars;            // empty when no recorded game had that ring here
        std::string note;              // "Ring 4 stayed on Vibe Isle in 68% of them. The center moved 80 m on average."
    };
    std::vector<Step> steps;
    std::string transitionsMissing;    // set instead of steps when there is nothing to count from
};

// How to change the data files, said after a file's name where a number is missing
inline constexpr const char* kInTheFolder = " in the data folder; data/README.md says how.";

PoiPage poiPage(const DataSet& data, int mapIndex, int poiIndex, const std::string& howToEdit = kInTheFolder);

// A map on the Maps page
struct MapPage {
    std::string name;
    std::string summary;               // "20 locations, 4,022 recorded games"
    struct Line {
        int poi = -1;
        std::string name, figure;      // "Energy Bank", "16.7%" or kNoFigure
        double fill = -1;              // length of its bar, 0 to 1, against the map's most frequent location; -1: not measured
    };
    std::vector<Line> lines;           // its locations, in the order of the alphabet
};
MapPage mapPage(const DataSet& data, int mapIndex);

// 0.167 -> "16.7%"
std::string shareInWords(double share);
// A distance in round meters: to the nearest 10, or 5 under 100 m
std::string metersInWords(double meters);

} // namespace rp
