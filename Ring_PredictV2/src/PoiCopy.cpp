#include "PoiCopy.h"

#include <cmath>

#include <QLocale>

namespace rp {

namespace {

QString upper(const std::string& s) { return QString::fromStdString(s).toUpper(); }
const QString kSeeReadme = QStringLiteral("IN THE DATA FOLDER; DATA/README.MD SAYS HOW.");

QList<Bar> barsOf(const std::vector<PoiShare>& shares) {
    QList<Bar> bars;
    for (const PoiShare& s : shares)
        bars.push_back({s.share, s.share < .005 ? QStringLiteral("<1%") : GameState::percentText(s.share), upper(s.name)});
    return bars;
}

PoiCopy::Step stepOf(const PoiReport::Transition& t, const QString& name) {
    const bool toRing4 = t.fromRing == 3;
    PoiCopy::Step step;
    step.heading = toRing4 ? QStringLiteral("FROM RING 3 TO RING 4") : QStringLiteral("FROM RING 4 TO THE LAST RING");
    if (!t.games) {
        step.lead = QStringLiteral("NO RECORDED GAME HAD RING %1 CENTERED ON %2.").arg(t.fromRing).arg(name);
        return step;
    }
    const QString next = toRing4 ? QStringLiteral("RING 4 WAS CENTERED ON:") : QStringLiteral("THE LAST RING CLOSED ON:");
    step.lead = t.games == 1 ? QStringLiteral("IN THE ONE RECORDED GAME WITH RING %1 CENTERED ON %2, %3").arg(t.fromRing).arg(name, next)
                             : QStringLiteral("IN THE %1 RECORDED GAMES WITH RING %2 CENTERED ON %3, %4").arg(GameState::numberText(t.games)).arg(t.fromRing).arg(name, next);
    step.bars = barsOf(t.to);
    if (t.games == 1) {
        step.note = QStringLiteral("THE CENTER MOVED %1.").arg(metersText(t.averageMove));
    } else {
        step.note = QStringLiteral("%1 %2 IN %3 OF THEM. THE CENTER MOVED %4 ON AVERAGE.")
                        .arg(toRing4 ? QStringLiteral("RING 4 STAYED ON") : QStringLiteral("THE LAST RING CLOSED ON"), name,
                             GameState::percentText(t.stayed), metersText(t.averageMove));
    }
    return step;
}

} // namespace

QString shareText(double share) { return QLocale::c().toString(share * 100, 'f', 1) + QLatin1Char('%'); }

QString metersText(double meters) {
    const int by = meters < 100 ? 5 : 10;
    return GameState::numberText(int(std::lround(meters / by)) * by) + QStringLiteral(" M");
}

PoiCopy poiCopy(const DataSet& data, int mapIndex, int poiIndex) {
    PoiCopy c;
    const PoiReport r = poiReport(data, mapIndex, poiIndex);
    if (r.poi.empty()) return c;
    c.exists = true;
    const QString name = upper(r.poi), map = QString::fromStdString(r.map);
    c.title = QStringLiteral("%1 (on %2)").arg(QString::fromStdString(r.poi), map);
    const QString noPoint = QStringLiteral("%1 HAS NO POINT ON THE MAP YET").arg(name);
    const QString givePoint = QStringLiteral("GIVE IT AN X AND A Y IN MAPS.JSON ") + kSeeReadme;

    // APPEARANCE FREQUENCY
    if (r.hasFrequency) {
        c.frequency.figure = shareText(r.frequency);
        c.frequency.caption = QStringLiteral("OF THE %1 RECORDED GAMES ON %2 ENDED ON %3.").arg(GameState::numberText(r.sampleSize), map, name);
        c.frequency.lines << (r.ranked > 1 ? QStringLiteral("RANK %1 OF %2 LOCATIONS ON %3. AN EVEN SPLIT WOULD GIVE EACH %4.").arg(r.rank).arg(r.ranked).arg(map, shareText(r.evenShare))
                                           : QStringLiteral("THE ONLY LOCATION ON %1 WITH A MEASURED SHARE.").arg(map));
        c.frequencyBars = {{r.frequency, shareText(r.frequency), name}};
        if (r.ranked > 1) c.frequencyBars.push_back({r.evenShare, shareText(r.evenShare), QStringLiteral("EVEN SPLIT")});
    } else {
        c.frequency.placeholder = true;
        c.frequency.figure = kNotMeasured;
        c.frequency.caption = QStringLiteral("NO SHARE HAS BEEN MEASURED FOR %1.").arg(name);
        c.frequency.lines << QStringLiteral("ADD ITS PROBABILITY AND SAMPLE SIZE TO ZONESTATS.JSON ") + kSeeReadme;
    }

    // COMMON ENDING ZONES
    if (r.known) c.zonesLead = QStringLiteral("WHERE THE LAST RING CLOSES WHEN RING 2 IS CENTERED ON %1:").arg(name);
    else c.zonesMissing = noPoint + QStringLiteral(", SO NO RING CAN BE CENTERED ON IT. ") + givePoint;

    // PULL CENTER RELATION
    if (!r.hasPull) {
        c.pull.placeholder = true;
        c.pull.figure = kNotMeasured;
        c.pull.caption = noPoint + QStringLiteral(", SO ITS DISTANCE TO THE PULL CENTER IS NOT KNOWN.");
        c.pull.lines << givePoint;
    } else {
        const QString side = QString::fromStdString(r.side);
        const bool onIt = r.distance < 5;
        if (r.endings) {
            c.pull.figure = metersText(r.averageDistance);
            c.pull.caption = r.endings == 1 ? QStringLiteral("DISTANCE FROM THE PULL CENTER TO THE ONE RECORDED ENDING ON %1.").arg(name)
                                            : QStringLiteral("AVERAGE DISTANCE FROM THE PULL CENTER TO THE %1 RECORDED ENDINGS ON %2.").arg(GameState::numberText(r.endings), name);
            c.pull.lines << (onIt ? QStringLiteral("%1 SITS ON THE PULL CENTER (THE CROSS), MEASURED FROM ITS NAME ON THE MAP.").arg(name)
                                  : QStringLiteral("%1 IS %2 %3 OF THE PULL CENTER (THE CROSS), MEASURED FROM ITS NAME ON THE MAP.").arg(name, metersText(r.distance), side));
        } else {
            c.pull.figure = metersText(r.distance);
            c.pull.caption = (onIt ? QStringLiteral("%1 SITS ON THE PULL CENTER (THE CROSS), MEASURED FROM ITS NAME ON THE MAP.").arg(name)
                                   : QStringLiteral("FROM THE PULL CENTER (THE CROSS) %1 TO %2, MEASURED TO ITS NAME ON THE MAP.").arg(side, name))
                             + QStringLiteral(" NO RECORDED GAME ENDED ON %1, SO THERE IS NO AVERAGE OVER ENDINGS.").arg(name);
        }
        if (r.pullOnRing2 <= 0)
            c.pull.lines << QStringLiteral("THIS CLOSE TO THE PULL CENTER, RINGS ARE NOT PUSHED: RING 2 CAN SIT ANYWHERE AROUND A RING 3 CENTERED HERE.");
        else if (r.pullOnRing2 >= 1)
            c.pull.lines << QStringLiteral("THIS FAR OUT THE PULL IS TOTAL: RING 2 IS PUSHED AS FAR TOWARD THE PULL CENTER AS IT GOES, SO A RING 3 CENTERED HERE SITS AT RING 2'S FAR EDGE.");
        else
            c.pull.lines << QStringLiteral("THE PULL IS AT %1 HERE: RING 2 LEANS TOWARD THE PULL CENTER AROUND A RING 3 CENTERED HERE.").arg(GameState::percentText(r.pullOnRing2));
        if (r.endings) {
            const QString those = r.endings == 1 ? QStringLiteral("IN THAT GAME") : QStringLiteral("IN THOSE GAMES");
            const QString average = r.endings == 1 ? QString() : QStringLiteral(", ON AVERAGE");
            if (std::abs(r.ring3Closer) < 2.5)
                c.pull.lines << QStringLiteral("%1 RING 3 WAS CENTERED AS FAR FROM THE PULL CENTER AS THE ENDING%2.").arg(those, average);
            else
                c.pull.lines << QStringLiteral("%1 RING 3 WAS CENTERED %2 %3 THE PULL CENTER THAN THE ENDING%4.")
                                    .arg(those, metersText(std::abs(r.ring3Closer)), r.ring3Closer > 0 ? QStringLiteral("CLOSER TO") : QStringLiteral("FARTHER FROM"), average);
        }
    }

    // RING TRANSITIONS
    if (!r.known) c.transitionsMissing = noPoint + QStringLiteral(", SO NO RING CAN BE COUNTED AS CENTERED ON IT. ") + givePoint;
    else if (!r.gamesOnMap) c.transitionsMissing = QStringLiteral("THERE ARE NO RECORDED GAMES FOR %1. ADD THEM TO RECORDEDGAMES.JSON ").arg(map) + kSeeReadme;
    else for (const PoiReport::Transition& t : r.transitions) c.steps.push_back(stepOf(t, name));
    return c;
}

} // namespace rp
