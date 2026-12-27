// Reads the rings off a map that has been laid flat (MapSheet.h).
//
// The game paints up to three circles over the map, and they stand for different things:
//   - outside the ring the storm has reached, everything is tinted red;
//   - the ring the storm goes to next is a pale disc, brightest at its rim;
//   - the ring after that one is a green disc, once a Ring Console has shown it to the squad.
// With the map's own picture taken away each of them is a step in one plane of what is left, and the sizes of the rings
// are known. So a ring is a circle of a known size across which its plane steps down evenly all the way round.
#pragma once

#include <array>
#include <vector>

#include "MapSheet.h"

namespace rp {

enum class RingKind {
    Closed,                            // the storm stands at this circle
    Next,                              // the pale disc: where the storm goes next
    Revealed                           // the green disc: known ahead of time from a scan
};

struct DetectedRing {
    RingKind kind = RingKind::Next;
    int n = 0;                         // ring number, 1 to 4
    double u = 0, v = 0, r = 0;        // its middle and radius on the map, where the whole map is 1 wide and 1 high
    double score = 0;                  // how evenly the paint steps across the circle: 1 is the least that is accepted
};

// The rings on the sheet, smallest number first: the last one is the newest. `sizes`: the radii of Rings 1 to 5 on this
// map as shares of its width, today's first and then older ones.
// A closed ring with a part that is hidden is only given together with a ring inside it: by itself it may be an older
// ring than the one behind the hole.
std::vector<DetectedRing> readRings(const MapSheet& sheet, const std::vector<std::array<double, 5>>& sizes);

} // namespace rp
