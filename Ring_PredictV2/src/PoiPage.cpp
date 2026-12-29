#include "PoiPage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Words.h"

namespace rp {

using words::lower;
using words::number;
using words::percent;
using words::say;

namespace {

std::vector<Session::Bar> barsOf(const std::vector<PoiShare>& shares) {
    std::vector<Session::Bar> bars;
    for (const PoiShare& s : shares) bars.push_back({s.share, s.share < .005 ? "<1%" : percent(s.share), s.name});
    return bars;
}

PoiPage::Step stepOf(const PoiReport::Transition& t, const std::string& name) {
    const bool toRing4 = t.fromRing == 3;
    PoiPage::Step step;
    step.heading = toRing4 ? "From Ring 3 to Ring 4" : "From Ring 4 to the last ring";
    if (!t.games) {
        step.lead = say("No recorded game had Ring %1 centered on %2.", t.fromRing, name);
        return step;
    }
    const std::string next = toRing4 ? "Ring 4 was centered on:" : "the last ring closed on:";
    step.lead = t.games == 1 ? say("In the one recorded game with Ring %1 centered on %2, %3", t.fromRing, name, next)
                             : say("In the %1 recorded games with Ring %2 centered on %3, %4", number(t.games), t.fromRing, name, next);
    step.bars = barsOf(t.to);
    if (t.games == 1) step.note = say("The center moved %1.", metersInWords(t.averageMove));
    else step.note = say("%1 %2 in %3 of them. The center moved %4 on average.", toRing4 ? "Ring 4 stayed on" : "The last ring closed on", name, percent(t.stayed), metersInWords(t.averageMove));
    return step;
}

} // namespace

std::string shareInWords(double share) {
    char figure[32];
    std::snprintf(figure, sizeof figure, "%.1f%%", share * 100);
    return figure;
}

std::string metersInWords(double meters) {
    const int by = meters < 100 ? 5 : 10;
    return number(int(std::lround(meters / by)) * by) + " m";
}

PoiPage poiPage(const DataSet& data, int mapIndex, int poiIndex, const std::string& howToEdit) {
    PoiPage c;
    const PoiReport r = poiReport(data, mapIndex, poiIndex);
    if (r.poi.empty()) return c;
    c.exists = true;
    const std::string name = r.poi, map = Session::mapInWords(r.map);
    c.title = say("%1 (on %2)", name, r.map);
    const std::string noPoint = say("%1 has no point on the map yet", name);
    const std::string givePoint = "Give it an x and a y in maps.json" + howToEdit;

    // APPEARANCE FREQUENCY
    if (r.hasFrequency) {
        c.frequency.figure = shareInWords(r.frequency);
        c.frequency.caption = say("of the %1 recorded games on %2 ended on %3.", number(r.sampleSize), map, name);
        c.frequency.lines.push_back(r.ranked > 1 ? say("Rank %1 of %2 locations on %3. An even split would give each %4.", r.rank, r.ranked, map, shareInWords(r.evenShare))
                                                 : say("The only location on %1 with a measured share.", map));
        c.frequencyBars = {{r.frequency, shareInWords(r.frequency), name}};
        if (r.ranked > 1) c.frequencyBars.push_back({r.evenShare, shareInWords(r.evenShare), "Even split"});
    } else {
        c.frequency.placeholder = true;
        c.frequency.figure = kNoFigure;
        c.frequency.caption = say("No share has been measured for %1.", name);
        c.frequency.lines.push_back("Add its probability and sample size to zoneStats.json" + howToEdit);
    }

    // COMMON ENDING ZONES
    if (r.known) c.zonesLead = say("Where the last ring closes when Ring 2 is centered on %1:", name);
    else c.zonesMissing = noPoint + ", so no ring can be centered on it. " + givePoint;

    // PULL CENTER RELATION
    if (!r.hasPull) {
        c.pull.placeholder = true;
        c.pull.figure = kNoFigure;
        c.pull.caption = noPoint + ", so its distance to the pull center is not known.";
        c.pull.lines.push_back(givePoint);
    } else {
        const std::string side = lower(r.side);
        const bool onIt = r.distance < 5;
        if (r.endings) {
            c.pull.figure = metersInWords(r.averageDistance);
            c.pull.caption = r.endings == 1 ? say("Distance from the pull center to the one recorded ending on %1.", name)
                                            : say("Average distance from the pull center to the %1 recorded endings on %2.", number(r.endings), name);
            c.pull.lines.push_back(onIt ? say("%1 sits on the pull center (the cross), measured from its name on the map.", name)
                                        : say("%1 is %2 %3 of the pull center (the cross), measured from its name on the map.", name, metersInWords(r.distance), side));
        } else {
            c.pull.figure = metersInWords(r.distance);
            c.pull.caption = (onIt ? say("%1 sits on the pull center (the cross), measured from its name on the map.", name)
                                   : say("From the pull center (the cross) %1 to %2, measured to its name on the map.", side, name))
                             + say(" No recorded game ended on %1, so there is no average over endings.", name);
        }
        if (r.pullOnRing2 <= 0)
            c.pull.lines.push_back("This close to the pull center, rings are not pushed: Ring 2 can sit anywhere around a Ring 3 centered here.");
        else if (r.pullOnRing2 >= 1)
            c.pull.lines.push_back("This far out the pull is total: Ring 2 is pushed as far toward the pull center as it goes, so a Ring 3 centered here sits at Ring 2's far edge.");
        else
            c.pull.lines.push_back(say("The pull is at %1 here: Ring 2 leans toward the pull center around a Ring 3 centered here.", percent(r.pullOnRing2)));
        if (r.endings) {
            const std::string those = r.endings == 1 ? "In that game" : "In those games", average = r.endings == 1 ? "" : ", on average";
            if (std::abs(r.ring3Closer) < 2.5)
                c.pull.lines.push_back(say("%1 Ring 3 was centered as far from the pull center as the ending%2.", those, average));
            else
                c.pull.lines.push_back(say("%1 Ring 3 was centered %2 %3 the pull center than the ending%4.", those, metersInWords(std::abs(r.ring3Closer)),
                                           r.ring3Closer > 0 ? "closer to" : "farther from", average));
        }
    }

    // RING TRANSITIONS
    if (!r.known) c.transitionsMissing = noPoint + ", so no ring can be counted as centered on it. " + givePoint;
    else if (!r.gamesOnMap) c.transitionsMissing = say("There are no recorded games for %1. Add them to recordedGames.json", map) + howToEdit;
    else for (const PoiReport::Transition& t : r.transitions) c.steps.push_back(stepOf(t, name));
    return c;
}

MapPage mapPage(const DataSet& data, int mapIndex) {
    MapPage page;
    if (mapIndex < 0 || mapIndex >= int(data.maps.size())) return page;
    const MapInfo& map = data.maps[size_t(mapIndex)];
    page.name = map.name;
    const GameSet* games = data.gamesFor(map.name);
    const int recorded = games ? int(games->games.size()) : 0, locations = int(map.pois.size());
    page.summary = say("%1 %2, ", locations, locations == 1 ? "location" : "locations")
                 + (recorded ? say("%1 recorded %2", number(recorded), recorded == 1 ? "game" : "games") : "no recorded games");
    if (map.geometryPlaceholder) page.summary += ", placeholder geometry";

    double most = 0;                                             // each bar is measured against the map's most frequent location
    std::vector<const ZoneStat*> stats;
    for (const Poi& poi : map.pois) {
        stats.push_back(measuredStat(data, map, poi));
        if (stats.back()) most = std::max(most, stats.back()->probability);
    }
    for (int i = 0; i < locations; i++) {
        const ZoneStat* stat = stats[size_t(i)];
        page.lines.push_back({i, map.pois[size_t(i)].name, stat ? shareInWords(stat->probability) : kNoFigure, !stat ? -1 : most > 0 ? stat->probability / most : 0});
    }
    std::stable_sort(page.lines.begin(), page.lines.end(), [](const MapPage::Line& a, const MapPage::Line& b) { return lower(a.name) < lower(b.name); });
    return page;
}

} // namespace rp
