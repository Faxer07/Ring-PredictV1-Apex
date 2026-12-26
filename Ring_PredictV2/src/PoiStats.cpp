#include "PoiStats.h"

#include <algorithm>
#include <cmath>

namespace rp {

namespace {

const double kPi = 3.14159265358979323846;
const char* const kSides[8] = {"EAST", "SOUTH-EAST", "SOUTH", "SOUTH-WEST", "WEST", "NORTH-WEST", "NORTH", "NORTH-EAST"};
const size_t kDestinations = 4;

// One recorded game, as the three places its rings were centered
struct Path {
    Point ring3, ring4, end;
    int on3 = -1, on4 = -1, onEnd = -1;            // the location under each
};

// Of the games in which a ring was centered on one location, where the next ring went
PoiReport::Transition transition(const MapInfo& map, int poiIndex, int fromRing, const std::vector<Path>& paths) {
    PoiReport::Transition t;
    t.fromRing = fromRing;
    std::vector<int> count(map.pois.size(), 0);
    double moved = 0;
    for (const Path& p : paths) {
        if ((fromRing == 3 ? p.on3 : p.on4) != poiIndex) continue;
        const Point& from = fromRing == 3 ? p.ring3 : p.ring4;
        const Point& to = fromRing == 3 ? p.ring4 : p.end;
        const int next = fromRing == 3 ? p.on4 : p.onEnd;
        t.games++;
        moved += std::hypot(to.x - from.x, to.y - from.y);
        if (next >= 0) count[size_t(next)]++;
    }
    if (!t.games) return t;
    t.averageMove = moved / t.games;
    t.stayed = double(count[size_t(poiIndex)]) / t.games;

    std::vector<int> order;
    for (int i = 0; i < int(count.size()); i++) if (count[size_t(i)]) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return count[size_t(a)] > count[size_t(b)]; });
    int listed = 0;
    for (size_t k = 0; k < order.size() && k < kDestinations; k++) {
        const int n = count[size_t(order[k])];
        t.to.push_back({map.pois[size_t(order[k])].name, double(n) / t.games, n});
        listed += n;
    }
    if (listed < t.games) t.to.push_back({"Elsewhere", double(t.games - listed) / t.games, t.games - listed});
    return t;
}

} // namespace

std::string compassSide(double fromX, double fromY, double toX, double toY) {
    const int turn = int(std::lround(std::atan2(toY - fromY, toX - fromX) / (kPi / 4)));
    return kSides[(turn + 8) % 8];
}

const ZoneStat* measuredStat(const DataSet& data, const MapInfo& map, const Poi& poi) {
    for (int ring : {2, 3, 4}) {
        const ZoneStat* s = data.stat(map.name, ring, poi.name);
        if (s && !s->isPlaceholder()) return s;
    }
    return nullptr;
}

PoiReport poiReport(const DataSet& data, int mapIndex, int poiIndex) {
    PoiReport r;
    if (mapIndex < 0 || mapIndex >= int(data.maps.size())) return r;
    const MapInfo& map = data.maps[size_t(mapIndex)];
    if (poiIndex < 0 || poiIndex >= int(map.pois.size())) return r;
    const Poi& poi = map.pois[size_t(poiIndex)];
    const GameSet* set = data.gamesFor(map.name);
    r.map = map.name;
    r.poi = poi.name;
    r.known = !poi.isPlaceholder();
    r.gamesOnMap = set ? int(set->games.size()) : 0;

    if (const ZoneStat* mine = measuredStat(data, map, poi)) {
        r.hasFrequency = true;
        r.frequency = mine->probability;
        r.sampleSize = mine->sampleSize;
        r.rank = 1;
        for (const Poi& other : map.pois) {
            const ZoneStat* theirs = measuredStat(data, map, other);
            if (!theirs) continue;
            r.ranked++;
            if (theirs->probability > mine->probability) r.rank++;
        }
        r.evenShare = 1.0 / r.ranked;
    }
    if (!r.known) return r;                                       // no point on the map: nothing to measure from

    const Point pull = map.pullCenter;
    const auto fromPull = [&](const Point& p) { return std::hypot(p.x - pull.x, p.y - pull.y); };
    r.hasPull = true;
    r.distance = fromPull({poi.x, poi.y});
    r.side = compassSide(pull.x, pull.y, poi.x, poi.y);
    // the engine's rule: the pull on a ring grows with how far the ring would reach from the pull center
    if (map.pullOuter > map.pullInner)
        r.pullOnRing2 = std::clamp((r.distance + map.ringRadii[1] - map.pullInner) / (map.pullOuter - map.pullInner), 0.0, 1.0);

    std::vector<Path> paths;
    if (set) {
        paths.reserve(set->games.size());
        for (const RecordedGame& g : set->games) {
            Path p;
            p.end = {g.endX, g.endY};
            p.ring3 = {g.endX + g.ring3dX, g.endY + g.ring3dY};
            p.ring4 = {g.endX + g.ring4dX, g.endY + g.ring4dY};
            p.onEnd = assignPoi(map, p.end.x, p.end.y);
            p.on3 = assignPoi(map, p.ring3.x, p.ring3.y);
            p.on4 = assignPoi(map, p.ring4.x, p.ring4.y);
            paths.push_back(p);
        }
    }
    double far = 0, closer = 0;
    for (const Path& p : paths) {
        if (p.onEnd != poiIndex) continue;
        r.endings++;
        far += fromPull(p.end);
        closer += fromPull(p.end) - fromPull(p.ring3);
    }
    if (r.endings) { r.averageDistance = far / r.endings; r.ring3Closer = closer / r.endings; }
    r.transitions = {transition(map, poiIndex, 3, paths), transition(map, poiIndex, 4, paths)};
    return r;
}

} // namespace rp
