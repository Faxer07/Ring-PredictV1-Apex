// Where the last ring is likely to close, given one ring the player placed.
//
// This is Ring Predictor V1's math (rings.js) in C++. Apex builds its rings backward: it picks the ending first,
// then wraps each bigger ring around the smaller one, pushed toward a fixed "pull center" when the ring would
// reach too far from it. So every point the placed ring can still close on scores
//     (how often games end around there)  x  (how likely an ending there leads to the ring that was placed).
// The first part comes from the recorded endings, scaled per location by zoneStats.json. The second comes from
// playing the ring rules backward thousands of times, and from the ring paths of recorded games that ended nearby.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "DataModels.h"

namespace rp {

// One of the numbered spots: the circle that holds the most odds, then the best of what is left
struct Spot {
    int i = 0, j = 0;                  // cell of the heat grid
    double x = 0, y = 0;               // meters on the map
    double p = 0;                      // share of the odds inside the circle
};

struct Prediction {
    int ring = 0;                      // the ring that was placed (2, 3 or 4)
    double x = 0, y = 0;               // its center
    double cell = 0;                   // heat is an n by n grid of `cell` meters, centered on (x, y)
    int n = 0, half = 0;
    double limit = 0;                  // farthest the last ring's center can be from this ring's center
    double reach = 0;                  // limit plus an allowance for a slightly misplaced ring: the disc that holds odds
    int games = 0;                     // recorded games that ended where this ring can still close
    int gamesOnMap = 0;                // recorded games on this map
    double weight = 0;                 // how much evidence is behind the odds; very low means the ring is somewhere rings rarely are
    std::vector<float> heat;           // odds per cell, summing to 1; empty when there are none to give
    std::vector<Spot> spots;           // up to three, best first
    double level50 = 0, level80 = 0;   // heat levels whose areas hold half and 80% of the odds
    double out = 0;                    // share of the odds on the half of the ring facing away from the pull center

    bool hasOdds() const { return !heat.empty(); }
    double cellX(int i) const { return x + (i - half) * cell; }
    double cellY(int j) const { return y + (j - half) * cell; }
};

// A named location's share of the odds
struct LocationShare {
    int poi = -1;
    std::string name;
    double share = 0;
};

// Per ring: how fine the grid is, how forgiving of a misplaced ring, and how big a numbered spot is
struct StageTuning {
    double cell;                       // grid size
    double tap;                        // blur that forgives a slightly misplaced ring
    double spread;                     // blur around a recorded ending
    double near;                       // how close an ending must be for its ring path to count
    double rules;                      // how many past games the plain rules weigh
    double gaps;                       // the same for the wide blur that fills empty areas
    double spot;                       // radius of a numbered spot
    double apart;                      // least distance between two spots
};
const StageTuning& stageTuning(int ring);

class PredictionEngine {
public:
    explicit PredictionEngine(std::shared_ptr<const DataSet> data);
    ~PredictionEngine();
    PredictionEngine(const PredictionEngine&) = delete;
    PredictionEngine& operator=(const PredictionEngine&) = delete;

    // Off: recorded games count equally, as in V1. On (the default): each location's endings are scaled so its
    // share matches zoneStats.json, and locations with a share but no recorded endings get theirs around their point.
    void setUseZoneStats(bool on) { useZoneStats_ = on; }

    // skipGame leaves one recorded game out, for testing the predictor on games it has not seen
    Prediction predict(int mapIndex, int ring, double x, double y, int skipGame = -1) const;
    // The odds summed per named location, biggest first
    std::vector<LocationShare> histogram(int mapIndex, const Prediction& prediction) const;
    // Outlines of the cells at or above a level, in meters. Each loop is closed.
    static std::vector<std::vector<Point>> contour(const Prediction& prediction, double level);

    const DataSet& data() const { return *data_; }

private:
    struct Model;
    std::shared_ptr<const DataSet> data_;
    std::vector<std::unique_ptr<Model>> models_;
    bool useZoneStats_ = true;
};

} // namespace rp
