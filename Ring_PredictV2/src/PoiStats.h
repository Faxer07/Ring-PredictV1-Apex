// What the recorded games say about one location, for its detail page: how often games end there, how it lies
// to the pull center, and where the rings went next when one was centered on it.
#pragma once

#include <string>
#include <vector>

#include "DataModels.h"

namespace rp {

struct PoiShare {
    std::string name;                  // a location, or "Elsewhere"
    double share = 0;                  // 0 to 1
    int games = 0;                     // recorded games behind the share
};

struct PoiReport {
    std::string map, poi;              // both empty when there is no such location
    bool known = false;                // false: the location's point is the placeholder (0, 0), so nothing can be measured from it
    int gamesOnMap = 0;                // recorded games on this map (recordedGames.json)

    // APPEARANCE FREQUENCY: the share of recorded games whose last ring closed here (zoneStats.json)
    bool hasFrequency = false;         // false: the statistics row is a placeholder, or there is none
    double frequency = 0;
    int sampleSize = 0;
    int rank = 0, ranked = 0;          // 1 is the most frequent of the `ranked` locations with a measured share
    double evenShare = 0;              // what each of those would have if endings were spread evenly

    // PULL CENTER RELATION
    bool hasPull = false;
    double distance = 0;               // from the location's point to the map's pull center
    std::string side;                  // where the location lies from the pull center: "NORTH-EAST"
    double pullOnRing2 = 0;            // 0 to 1: how hard Ring 2 is pushed toward the pull center when Ring 3 is centered here
    int endings = 0;                   // recorded games whose last ring closed on this location
    double averageDistance = 0;        // their average distance from the pull center
    double ring3Closer = 0;            // in those games, how much closer to the pull center Ring 3's center was than the
                                       // ending, on average (negative: farther)

    // RING TRANSITIONS: when a ring was centered on this location, where the next one went
    struct Transition {
        int fromRing = 0;              // 3: Ring 3 here, then where Ring 4 was centered. 4: Ring 4 here, then where the last ring closed.
        int games = 0;                 // recorded games in which that ring was centered here
        std::vector<PoiShare> to;      // biggest first, at most four, then "Elsewhere"
        double stayed = 0;             // share of them in which the next ring was on this location too
        double averageMove = 0;        // average distance between the two centers
    };
    std::vector<Transition> transitions;       // from Ring 3, then from Ring 4; empty when the location has no point
};

PoiReport poiReport(const DataSet& data, int mapIndex, int poiIndex);

// The row of zoneStats.json that says how often games end on a location: the first of Rings 2, 3 and 4 that has
// been measured. Null when every row is a placeholder or there is none.
const ZoneStat* measuredStat(const DataSet& data, const MapInfo& map, const Poi& poi);

// The compass point from one place toward another, "NORTH-EAST" (y grows downward on the map)
std::string compassSide(double fromX, double fromY, double toX, double toY);

} // namespace rp
