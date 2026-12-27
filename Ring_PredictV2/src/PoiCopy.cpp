#include "PoiCopy.h"

#include <cmath>

#include <QLocale>

namespace rp {

namespace {

QString text(const std::string& s) { return QString::fromStdString(s); }
const QString kSeeReadme = QStringLiteral("in the data folder; data/README.md says how.");

QList<Bar> barsOf(const std::vector<PoiShare>& shares) {
    QList<Bar> bars;
    for (const PoiShare& s : shares)
        bars.push_back({s.share, s.share < .005 ? QStringLiteral("<1%") : GameState::percentText(s.share), text(s.name)});
    return bars;
}

PoiCopy::Step stepOf(const PoiReport::Transition& t, const QString& name) {
    const bool toRing4 = t.fromRing == 3;
    PoiCopy::Step step;
    step.heading = toRing4 ? QStringLiteral("From Ring 3 to Ring 4") : QStringLiteral("From Ring 4 to the last ring");
    if (!t.games) {
        step.lead = QStringLiteral("No recorded game had Ring %1 centered on %2.").arg(t.fromRing).arg(name);
        return step;
    }
    const QString next = toRing4 ? QStringLiteral("Ring 4 was centered on:") : QStringLiteral("the last ring closed on:");
    step.lead = t.games == 1 ? QStringLiteral("In the one recorded game with Ring %1 centered on %2, %3").arg(t.fromRing).arg(name, next)
                             : QStringLiteral("In the %1 recorded games with Ring %2 centered on %3, %4").arg(GameState::numberText(t.games)).arg(t.fromRing).arg(name, next);
    step.bars = barsOf(t.to);
    if (t.games == 1) {
        step.note = QStringLiteral("The center moved %1.").arg(metersText(t.averageMove));
    } else {
        step.note = QStringLiteral("%1 %2 in %3 of them. The center moved %4 on average.")
                        .arg(toRing4 ? QStringLiteral("Ring 4 stayed on") : QStringLiteral("The last ring closed on"), name,
                             GameState::percentText(t.stayed), metersText(t.averageMove));
    }
    return step;
}

} // namespace

QString shareText(double share) { return QLocale::c().toString(share * 100, 'f', 1) + QLatin1Char('%'); }

QString metersText(double meters) {
    const int by = meters < 100 ? 5 : 10;
    return GameState::numberText(int(std::lround(meters / by)) * by) + QStringLiteral(" m");
}

PoiCopy poiCopy(const DataSet& data, int mapIndex, int poiIndex) {
    PoiCopy c;
    const PoiReport r = poiReport(data, mapIndex, poiIndex);
    if (r.poi.empty()) return c;
    c.exists = true;
    const QString name = text(r.poi), map = GameState::mapInWords(text(r.map));
    c.title = QStringLiteral("%1 (on %2)").arg(name, text(r.map));
    const QString noPoint = QStringLiteral("%1 has no point on the map yet").arg(name);
    const QString givePoint = QStringLiteral("Give it an x and a y in maps.json ") + kSeeReadme;

    // APPEARANCE FREQUENCY
    if (r.hasFrequency) {
        c.frequency.figure = shareText(r.frequency);
        c.frequency.caption = QStringLiteral("of the %1 recorded games on %2 ended on %3.").arg(GameState::numberText(r.sampleSize), map, name);
        c.frequency.lines << (r.ranked > 1 ? QStringLiteral("Rank %1 of %2 locations on %3. An even split would give each %4.").arg(r.rank).arg(r.ranked).arg(map, shareText(r.evenShare))
                                           : QStringLiteral("The only location on %1 with a measured share.").arg(map));
        c.frequencyBars = {{r.frequency, shareText(r.frequency), name}};
        if (r.ranked > 1) c.frequencyBars.push_back({r.evenShare, shareText(r.evenShare), QStringLiteral("Even split")});
    } else {
        c.frequency.placeholder = true;
        c.frequency.figure = kNotMeasured;
        c.frequency.caption = QStringLiteral("No share has been measured for %1.").arg(name);
        c.frequency.lines << QStringLiteral("Add its probability and sample size to zoneStats.json ") + kSeeReadme;
    }

    // COMMON ENDING ZONES
    if (r.known) c.zonesLead = QStringLiteral("Where the last ring closes when Ring 2 is centered on %1:").arg(name);
    else c.zonesMissing = noPoint + QStringLiteral(", so no ring can be centered on it. ") + givePoint;

    // PULL CENTER RELATION
    if (!r.hasPull) {
        c.pull.placeholder = true;
        c.pull.figure = kNotMeasured;
        c.pull.caption = noPoint + QStringLiteral(", so its distance to the pull center is not known.");
        c.pull.lines << givePoint;
    } else {
        const QString side = text(r.side).toLower();
        const bool onIt = r.distance < 5;
        if (r.endings) {
            c.pull.figure = metersText(r.averageDistance);
            c.pull.caption = r.endings == 1 ? QStringLiteral("Distance from the pull center to the one recorded ending on %1.").arg(name)
                                            : QStringLiteral("Average distance from the pull center to the %1 recorded endings on %2.").arg(GameState::numberText(r.endings), name);
            c.pull.lines << (onIt ? QStringLiteral("%1 sits on the pull center (the cross), measured from its name on the map.").arg(name)
                                  : QStringLiteral("%1 is %2 %3 of the pull center (the cross), measured from its name on the map.").arg(name, metersText(r.distance), side));
        } else {
            c.pull.figure = metersText(r.distance);
            c.pull.caption = (onIt ? QStringLiteral("%1 sits on the pull center (the cross), measured from its name on the map.").arg(name)
                                   : QStringLiteral("From the pull center (the cross) %1 to %2, measured to its name on the map.").arg(side, name))
                             + QStringLiteral(" No recorded game ended on %1, so there is no average over endings.").arg(name);
        }
        if (r.pullOnRing2 <= 0)
            c.pull.lines << QStringLiteral("This close to the pull center, rings are not pushed: Ring 2 can sit anywhere around a Ring 3 centered here.");
        else if (r.pullOnRing2 >= 1)
            c.pull.lines << QStringLiteral("This far out the pull is total: Ring 2 is pushed as far toward the pull center as it goes, so a Ring 3 centered here sits at Ring 2's far edge.");
        else
            c.pull.lines << QStringLiteral("The pull is at %1 here: Ring 2 leans toward the pull center around a Ring 3 centered here.").arg(GameState::percentText(r.pullOnRing2));
        if (r.endings) {
            const QString those = r.endings == 1 ? QStringLiteral("In that game") : QStringLiteral("In those games");
            const QString average = r.endings == 1 ? QString() : QStringLiteral(", on average");
            if (std::abs(r.ring3Closer) < 2.5)
                c.pull.lines << QStringLiteral("%1 Ring 3 was centered as far from the pull center as the ending%2.").arg(those, average);
            else
                c.pull.lines << QStringLiteral("%1 Ring 3 was centered %2 %3 the pull center than the ending%4.")
                                    .arg(those, metersText(std::abs(r.ring3Closer)), r.ring3Closer > 0 ? QStringLiteral("closer to") : QStringLiteral("farther from"), average);
        }
    }

    // RING TRANSITIONS
    if (!r.known) c.transitionsMissing = noPoint + QStringLiteral(", so no ring can be counted as centered on it. ") + givePoint;
    else if (!r.gamesOnMap) c.transitionsMissing = QStringLiteral("There are no recorded games for %1. Add them to recordedGames.json ").arg(map) + kSeeReadme;
    else for (const PoiReport::Transition& t : r.transitions) c.steps.push_back(stepOf(t, name));
    return c;
}

} // namespace rp
