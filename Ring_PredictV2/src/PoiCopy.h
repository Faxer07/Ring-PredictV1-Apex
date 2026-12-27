// The words and figures on a location's detail page, made from its PoiReport.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "GameState.h"
#include "PoiStats.h"

namespace rp {

// What stands where a number has not been measured yet
inline const QString kNotMeasured = QStringLiteral("N/A (PLACEHOLDER)");

struct PoiCopy {
    QString title;                     // "Energy Bank (on E-DISTRICT)"
    bool exists = false;               // false: there is no such location

    // One big figure with what it means under it
    struct Figure {
        QString figure;                // "16.7%", "210 m", or kNotMeasured
        QString caption;
        QStringList lines;             // further sentences, in order
        bool placeholder = false;
    };

    // COMMON ENDING ZONES: the page runs the predictor for a Ring 2 centered on the location and shows its answer
    QString zonesLead;                 // "Where the last ring closes when Ring 2 is centered on Energy Bank:"
    QString zonesMissing;              // set instead when the location has no point on the map

    Figure frequency;                  // APPEARANCE FREQUENCY
    QList<Bar> frequencyBars;          // this location, then an even split to compare with; empty for a placeholder

    Figure pull;                       // PULL CENTER RELATION

    // RING TRANSITIONS
    struct Step {
        QString heading;               // "From Ring 3 to Ring 4"
        QString lead;                  // "In the 312 recorded games with Ring 3 centered on Vibe Isle, Ring 4 was centered on:"
        QList<Bar> bars;               // empty when no recorded game had that ring here
        QString note;                  // "Ring 4 stayed on Vibe Isle in 68% of them. The center moved 80 m on average."
    };
    QList<Step> steps;
    QString transitionsMissing;        // set instead of steps when there is nothing to count from
};

PoiCopy poiCopy(const DataSet& data, int mapIndex, int poiIndex);

// 0.167 -> "16.7%"
QString shareText(double share);
// A distance in round meters: to the nearest 10, or 5 under 100 m
QString metersText(double meters);

} // namespace rp
