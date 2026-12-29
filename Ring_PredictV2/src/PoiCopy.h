// The words and figures on a location's detail page for the windows of the program: PoiPage.h with Qt's strings
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "GameState.h"
#include "PoiPage.h"

namespace rp {

// What stands where a number has not been measured yet
inline const QString kNotMeasured = QString::fromLatin1(kNoFigure);

// What each part is for: see PoiPage
struct PoiCopy {
    QString title;
    bool exists = false;               // false: there is no such location

    struct Figure {
        QString figure;
        QString caption;
        QStringList lines;
        bool placeholder = false;
    };

    QString zonesLead, zonesMissing;   // COMMON ENDING ZONES
    Figure frequency;                  // APPEARANCE FREQUENCY
    QList<Bar> frequencyBars;
    Figure pull;                       // PULL CENTER RELATION

    struct Step {                      // RING TRANSITIONS
        QString heading, lead;
        QList<Bar> bars;
        QString note;
    };
    QList<Step> steps;
    QString transitionsMissing;
};

PoiCopy poiCopy(const DataSet& data, int mapIndex, int poiIndex);

// 0.167 -> "16.7%"
QString shareText(double share);
// A distance in round meters: to the nearest 10, or 5 under 100 m
QString metersText(double meters);

} // namespace rp
