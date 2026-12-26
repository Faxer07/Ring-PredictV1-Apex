// What the detail page says about one location.
#include <QtTest>

#include <cmath>

#include "PoiCopy.h"
#include "PoiStats.h"

using namespace rp;

namespace {
std::string readText(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll().toStdString();
}
bool close(double a, double b) { return std::abs(a - b) < 1e-9; }
} // namespace

class TestPoiStats : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;

    // A 2 km map with its pull center in the middle. Locations: 0 Firing Line (300 m east of the pull center),
    // 1 Bunker (far north-west), 2 Unknown Yet (a placeholder), 3 Middle (40 m from the pull center, no statistics).
    static DataSet small(bool withGames) {
        DataSet d;
        MapInfo m;
        m.name = "TEST RANGE";
        m.sizeMeters = 2000;
        m.ringRadii = {600, 300, 180, 90, 45};
        m.pullCenter = {1000, 1000};
        m.pullInner = 400; m.pullOuter = 700;
        m.viewCenter = {1000, 1000}; m.viewSpan = 2000;
        m.exampleRing = {900, 900};
        m.pois = {{"Firing Line", 1300, 1000, {}}, {"Bunker", 400, 400, {}}, {"Unknown Yet", 0, 0, {}}, {"Middle", 1040, 1000, {}}};
        d.maps = {m};
        d.stats = {{"TEST RANGE", 2, "Firing Line", .75, 4}, {"TEST RANGE", 2, "Bunker", .25, 4}, {"TEST RANGE", 2, "Unknown Yet", 0, 0}};
        if (withGames) {
            GameSet set;
            set.map = "TEST RANGE";
            //            ends on             Ring 3 centered on            Ring 4 centered on
            set.games = {{1300, 1000, 0, 0, 0, 0},              // Firing Line   Firing Line (1300, 1000)   Firing Line (1300, 1000)
                         {1320, 1000, -40, 0, -10, 0},          // Firing Line   Firing Line (1280, 1000)   Firing Line (1310, 1000)
                         {1280, 1010, -900, -620, 0, 30},       // Firing Line   Bunker (380, 390)          Firing Line (1280, 1040)
                         {400, 400, 100, 0, 20, 0}};            // Bunker        Bunker (500, 400)          Bunker (420, 400)
            d.games = {set};
        }
        return d;
    }

private slots:
    void initTestCase() {
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
    }

    void theCompassReadsMapDirections() {
        QCOMPARE(compassSide(0, 0, 10, 0), std::string("EAST"));
        QCOMPARE(compassSide(0, 0, 0, 10), std::string("SOUTH"));            // y grows downward on the map
        QCOMPARE(compassSide(0, 0, -7, -7), std::string("NORTH-WEST"));
        QCOMPARE(compassSide(5, 5, 5, -20), std::string("NORTH"));
    }

    void frequencyComesFromTheZoneStatistics() {
        const MapInfo& m = data_->maps[0];
        const int poi = m.poiIndex("Energy Bank");
        QVERIFY(poi >= 0);
        const PoiReport r = poiReport(*data_, 0, poi);
        QCOMPARE(r.map, std::string("E-DISTRICT"));
        QCOMPARE(r.poi, std::string("Energy Bank"));
        QVERIFY(r.known);
        QVERIFY(r.hasFrequency);
        const ZoneStat* stat = data_->stat("E-DISTRICT", 2, "Energy Bank");
        QVERIFY(stat);
        QCOMPARE(r.frequency, stat->probability);
        QCOMPARE(r.sampleSize, 4022);
        QCOMPARE(r.gamesOnMap, 4022);
        QCOMPARE(r.ranked, int(m.pois.size()));
        QVERIFY(close(r.evenShare, 1.0 / double(m.pois.size())));
        QVERIFY(r.rank >= 1 && r.rank <= r.ranked);
    }

    void theMostFrequentLocationRanksFirst() {
        const MapInfo& m = data_->maps[0];
        int best = 0, ones = 0;
        double most = -1;
        for (int i = 0; i < int(m.pois.size()); i++) {
            const PoiReport r = poiReport(*data_, 0, i);
            ones += r.rank == 1;
            if (r.frequency > most) { most = r.frequency; best = i; }
        }
        QCOMPARE(poiReport(*data_, 0, best).rank, 1);
        QCOMPARE(ones, 1);
    }

    void aRowMeasuredForALaterRingStandsInWhenRing2IsAPlaceholder() {
        DataSet d = small(true);
        d.stats = {{"TEST RANGE", 2, "Firing Line", 0, 0}, {"TEST RANGE", 3, "Firing Line", .6, 10}};
        const PoiReport r = poiReport(d, 0, 0);
        QVERIFY(r.hasFrequency);
        QCOMPARE(r.frequency, .6);
        QCOMPARE(r.sampleSize, 10);
        QCOMPARE(r.ranked, 1);
    }

    void thePullRelationIsMeasuredFromThePullCenter() {
        const DataSet d = small(true);
        const PoiReport r = poiReport(d, 0, 0);                              // Firing Line
        QVERIFY(r.hasPull);
        QCOMPARE(r.distance, 300.0);
        QCOMPARE(r.side, std::string("EAST"));
        QCOMPARE(r.endings, 3);
        QVERIFY(close(r.averageDistance, (300 + 320 + std::hypot(280.0, 10.0)) / 3));
        // Ring 3 was 0 m, 40 m closer and (869.8 - 280.2) m farther than the three endings
        QVERIFY(close(r.ring3Closer, (0 + 40 + std::hypot(280.0, 10.0) - std::hypot(620.0, 610.0)) / 3));
        const PoiReport far = poiReport(d, 0, 1);                            // Bunker
        QVERIFY(close(far.distance, std::hypot(600.0, 600.0)));
        QCOMPARE(far.side, std::string("NORTH-WEST"));
        QCOMPARE(far.endings, 1);
    }

    void thePullOnRing2FollowsTheRingRules() {
        // Ring 2 (300 m) around a Ring 3 centered d from the pull center is free until d + 300 passes 400 m,
        // and fully pulled once it reaches 700 m
        const DataSet d = small(true);
        QCOMPARE(poiReport(d, 0, 3).pullOnRing2, 0.0);                       // Middle: 40 m out
        QVERIFY(close(poiReport(d, 0, 0).pullOnRing2, 200.0 / 300.0));       // Firing Line: 300 m out
        QCOMPARE(poiReport(d, 0, 1).pullOnRing2, 1.0);                       // Bunker: 849 m out
    }

    void transitionsFollowTheRingThatWasCenteredHere() {
        const DataSet d = small(true);
        const PoiReport line = poiReport(d, 0, 0);
        QCOMPARE(int(line.transitions.size()), 2);
        const PoiReport::Transition& three = line.transitions[0];            // games 1 and 2 had Ring 3 on Firing Line
        QCOMPARE(three.fromRing, 3);
        QCOMPARE(three.games, 2);
        QCOMPARE(int(three.to.size()), 1);
        QCOMPARE(three.to[0].name, std::string("Firing Line"));
        QCOMPARE(three.to[0].share, 1.0);
        QCOMPARE(three.to[0].games, 2);
        QCOMPARE(three.stayed, 1.0);
        QVERIFY(close(three.averageMove, (0 + 30) / 2.0));
        const PoiReport::Transition& four = line.transitions[1];             // games 1, 2 and 3 had Ring 4 there
        QCOMPARE(four.fromRing, 4);
        QCOMPARE(four.games, 3);
        QCOMPARE(four.to[0].name, std::string("Firing Line"));
        QCOMPARE(four.stayed, 1.0);
        QVERIFY(close(four.averageMove, (0 + 10 + 30) / 3.0));

        const PoiReport bunker = poiReport(d, 0, 1);
        const PoiReport::Transition& away = bunker.transitions[0];           // games 3 and 4 had Ring 3 on Bunker
        QCOMPARE(away.games, 2);
        QCOMPARE(int(away.to.size()), 2);
        QCOMPARE(away.to[0].share, .5);
        QCOMPARE(away.to[1].share, .5);
        QCOMPARE(away.stayed, .5);
        QVERIFY(close(away.averageMove, (std::hypot(900.0, 650.0) + 80) / 2));
        QCOMPARE(bunker.transitions[1].games, 1);                            // only game 4 had Ring 4 there
        QCOMPARE(bunker.transitions[1].to[0].name, std::string("Bunker"));
        QVERIFY(close(bunker.transitions[1].averageMove, 20));
    }

    void aLocationNoRingWasCenteredOnHasEmptyTransitions() {
        const PoiReport r = poiReport(small(true), 0, 3);                    // Middle
        QVERIFY(r.known && r.hasPull);
        QVERIFY(!r.hasFrequency);                                            // no row in the statistics
        QCOMPARE(r.gamesOnMap, 4);
        QCOMPARE(r.endings, 0);
        QCOMPARE(r.averageDistance, 0.0);
        QCOMPARE(int(r.transitions.size()), 2);
        QCOMPARE(r.transitions[0].games, 0);
        QVERIFY(r.transitions[0].to.empty());
        QCOMPARE(r.transitions[1].games, 0);
    }

    void transitionsOnTheShippedDataAddUp() {
        const MapInfo& m = data_->maps[0];
        const PoiReport r = poiReport(*data_, 0, m.poiIndex("Vibe Isle"));
        QVERIFY(r.endings > 20);
        QCOMPARE(int(r.transitions.size()), 2);
        for (const PoiReport::Transition& t : r.transitions) {
            QVERIFY(t.games > 20);
            QVERIFY(t.to.size() >= 2 && t.to.size() <= 5);
            double sum = 0;
            int games = 0;
            for (size_t i = 0; i < t.to.size(); i++) {
                sum += t.to[i].share;
                games += t.to[i].games;
                if (i && t.to[i].name != "Elsewhere") QVERIFY(t.to[i - 1].games >= t.to[i].games);
            }
            QVERIFY(std::abs(sum - 1) < 1e-9);
            QCOMPARE(games, t.games);
            QVERIFY(t.averageMove > 0);
            QVERIFY(t.stayed > 0 && t.stayed < 1);
        }
        QVERIFY(r.transitions[1].averageMove < r.transitions[0].averageMove);        // the rings shrink, so the later step is shorter
    }

    void farFromThePullCenterRing3SitsCloserToItThanTheEnding() {
        const MapInfo& m = data_->maps[0];
        const PoiReport far = poiReport(*data_, 0, m.poiIndex("Heights"));   // 786 m out, where the pull is total
        QCOMPARE(far.pullOnRing2, 1.0);
        QVERIFY(far.ring3Closer > 20);
        const PoiReport near = poiReport(*data_, 0, m.poiIndex("Energy Bank"));      // 150 m out, where rings are free
        QCOMPARE(near.pullOnRing2, 0.0);
        QVERIFY(std::abs(near.ring3Closer) < far.ring3Closer);
    }

    void aPlaceholderLocationHasNothingMeasured() {
        const PoiReport r = poiReport(small(true), 0, 2);                    // "Unknown Yet": x 0, y 0, sample size 0
        QCOMPARE(r.poi, std::string("Unknown Yet"));
        QVERIFY(!r.known);
        QVERIFY(!r.hasFrequency);
        QVERIFY(!r.hasPull);
        QCOMPARE(r.endings, 0);
        QVERIFY(r.transitions.empty());
    }

    void aMapWithoutRecordedGamesStillHasItsStatisticsAndDistance() {
        const PoiReport r = poiReport(small(false), 0, 0);
        QCOMPARE(r.gamesOnMap, 0);
        QVERIFY(r.hasFrequency);
        QCOMPARE(r.frequency, .75);
        QCOMPARE(r.rank, 1);
        QCOMPARE(r.ranked, 2);                                               // the placeholder and the location without a row are not ranked
        QCOMPARE(r.evenShare, .5);
        QVERIFY(r.hasPull);
        QCOMPARE(r.distance, 300.0);
        QCOMPARE(r.endings, 0);
        QCOMPARE(r.transitions[0].games, 0);
    }

    // ---- the page's words

    void figuresAreWrittenTheWayThePageShowsThem() {
        QCOMPARE(shareText(.1668), QString("16.7%"));
        QCOMPARE(shareText(.003), QString("0.3%"));
        QCOMPARE(shareText(1), QString("100.0%"));
        QCOMPARE(metersText(207.4), QString("210 M"));
        QCOMPARE(metersText(1016), QString("1,020 M"));
        QCOMPARE(metersText(42.4), QString("40 M"));
        QCOMPARE(metersText(13.4), QString("15 M"));
        QCOMPARE(metersText(0), QString("0 M"));
    }

    void theTitleNamesTheLocationAndItsMap() {
        const PoiCopy c = poiCopy(*data_, 0, data_->maps[0].poiIndex("Energy Bank"));
        QVERIFY(c.exists);
        QCOMPARE(c.title, QString("Energy Bank (on E-DISTRICT)"));
        QCOMPARE(poiCopy(*data_, 4, 0).title, QString::fromStdString(data_->maps[4].pois[0].name) + " (on WORLD'S EDGE)");
    }

    void frequencyIsAFigureACaptionAndAComparison() {
        const DataSet d = small(true);
        const PoiCopy c = poiCopy(d, 0, 0);
        QCOMPARE(c.frequency.figure, QString("75.0%"));
        QCOMPARE(c.frequency.caption, QString("OF THE 4 RECORDED GAMES ON TEST RANGE ENDED ON FIRING LINE."));
        QCOMPARE(c.frequency.lines, QStringList{"RANK 1 OF 2 LOCATIONS ON TEST RANGE. AN EVEN SPLIT WOULD GIVE EACH 50.0%."});
        QVERIFY(!c.frequency.placeholder);
        QCOMPARE(int(c.frequencyBars.size()), 2);
        QCOMPARE(c.frequencyBars[0].label, QString("FIRING LINE"));
        QCOMPARE(c.frequencyBars[0].percent, QString("75.0%"));
        QCOMPARE(c.frequencyBars[0].share, .75);
        QCOMPARE(c.frequencyBars[1].label, QString("EVEN SPLIT"));
        QCOMPARE(c.frequencyBars[1].share, .5);
    }

    void aShareThatWasNotMeasuredIsLabelledAsAPlaceholder() {
        const PoiCopy c = poiCopy(small(true), 0, 2);                        // Unknown Yet
        QCOMPARE(c.frequency.figure, QString("N/A (PLACEHOLDER)"));
        QVERIFY(c.frequency.placeholder);
        QCOMPARE(c.frequency.caption, QString("NO SHARE HAS BEEN MEASURED FOR UNKNOWN YET."));
        QVERIFY(c.frequency.lines.join(' ').contains("ZONESTATS.JSON"));
        QVERIFY(c.frequencyBars.isEmpty());
    }

    void thePullSectionGivesTheAverageDistanceOfEndingsHere() {
        const DataSet d = small(true);
        const PoiCopy c = poiCopy(d, 0, 0);                                  // endings 300, 320 and 280 m out: 300 on average
        QCOMPARE(c.pull.figure, QString("300 M"));
        QCOMPARE(c.pull.caption, QString("AVERAGE DISTANCE FROM THE PULL CENTER TO THE 3 RECORDED ENDINGS ON FIRING LINE."));
        QCOMPARE(int(c.pull.lines.size()), 3);
        QCOMPARE(c.pull.lines[0], QString("FIRING LINE IS 300 M EAST OF THE PULL CENTER (THE CROSS), MEASURED FROM ITS NAME ON THE MAP."));
        QCOMPARE(c.pull.lines[1], QString("THE PULL IS AT 67% HERE: RING 2 LEANS TOWARD THE PULL CENTER AROUND A RING 3 CENTERED HERE."));
        QCOMPARE(c.pull.lines[2], QString("IN THOSE GAMES RING 3 WAS CENTERED 180 M FARTHER FROM THE PULL CENTER THAN THE ENDING, ON AVERAGE."));
        const PoiCopy one = poiCopy(d, 0, 1);                                // Bunker: one ending
        QCOMPARE(one.pull.caption, QString("DISTANCE FROM THE PULL CENTER TO THE ONE RECORDED ENDING ON BUNKER."));
        QVERIFY(one.pull.lines[1].startsWith("THIS FAR OUT THE PULL IS TOTAL"));
        QCOMPARE(one.pull.lines[2], QString("IN THAT GAME RING 3 WAS CENTERED 70 M CLOSER TO THE PULL CENTER THAN THE ENDING."));
    }

    void withoutEndingsThePullFigureIsTheLocationsOwnDistance() {
        const PoiCopy c = poiCopy(small(true), 0, 3);                        // Middle: nothing ended there
        QCOMPARE(c.pull.figure, QString("40 M"));
        QCOMPARE(c.pull.caption, QString("FROM THE PULL CENTER (THE CROSS) EAST TO MIDDLE, MEASURED TO ITS NAME ON THE MAP. NO RECORDED GAME ENDED ON MIDDLE, SO THERE IS NO AVERAGE OVER ENDINGS."));
        QCOMPARE(int(c.pull.lines.size()), 1);
        QVERIFY(c.pull.lines[0].startsWith("THIS CLOSE TO THE PULL CENTER, RINGS ARE NOT PUSHED"));
        QVERIFY(!c.pull.placeholder);
    }

    void aLocationWithoutAPointHasPlaceholdersThatSayWhatToAdd() {
        const PoiCopy c = poiCopy(small(true), 0, 2);
        QCOMPARE(c.title, QString("Unknown Yet (on TEST RANGE)"));
        QCOMPARE(c.pull.figure, QString("N/A (PLACEHOLDER)"));
        QVERIFY(c.pull.placeholder);
        QVERIFY(c.pull.caption.contains("NO POINT ON THE MAP"));
        QVERIFY(c.pull.lines.join(' ').contains("MAPS.JSON"));
        QVERIFY(c.steps.isEmpty());
        QVERIFY(c.transitionsMissing.contains("NO POINT ON THE MAP"));
        QVERIFY(c.zonesLead.isEmpty());
        QVERIFY(c.zonesMissing.contains("MAPS.JSON"));
    }

    void transitionsAreTwoStepsWithBars() {
        const DataSet d = small(true);
        const PoiCopy c = poiCopy(d, 0, 1);                                  // Bunker
        QVERIFY(c.transitionsMissing.isEmpty());
        QCOMPARE(int(c.steps.size()), 2);
        QCOMPARE(c.steps[0].heading, QString("FROM RING 3 TO RING 4"));
        QCOMPARE(c.steps[0].lead, QString("IN THE 2 RECORDED GAMES WITH RING 3 CENTERED ON BUNKER, RING 4 WAS CENTERED ON:"));
        QCOMPARE(int(c.steps[0].bars.size()), 2);
        QCOMPARE(c.steps[0].bars[0].label, QString("FIRING LINE"));
        QCOMPARE(c.steps[0].bars[0].percent, QString("50%"));
        QCOMPARE(c.steps[0].bars[1].label, QString("BUNKER"));
        QCOMPARE(c.steps[0].note, QString("RING 4 STAYED ON BUNKER IN 50% OF THEM. THE CENTER MOVED 600 M ON AVERAGE."));
        QCOMPARE(c.steps[1].heading, QString("FROM RING 4 TO THE LAST RING"));
        QCOMPARE(c.steps[1].lead, QString("IN THE ONE RECORDED GAME WITH RING 4 CENTERED ON BUNKER, THE LAST RING CLOSED ON:"));
        QCOMPARE(c.steps[1].bars[0].percent, QString("100%"));
        QCOMPARE(c.steps[1].note, QString("THE CENTER MOVED 20 M."));
        const PoiCopy line = poiCopy(d, 0, 0);
        QCOMPARE(line.steps[1].note, QString("THE LAST RING CLOSED ON FIRING LINE IN 100% OF THEM. THE CENTER MOVED 15 M ON AVERAGE."));
    }

    void aStepNoGameTookSaysSo() {
        const PoiCopy c = poiCopy(small(true), 0, 3);                        // Middle
        QCOMPARE(int(c.steps.size()), 2);
        QCOMPARE(c.steps[0].lead, QString("NO RECORDED GAME HAD RING 3 CENTERED ON MIDDLE."));
        QVERIFY(c.steps[0].bars.isEmpty());
        QVERIFY(c.steps[0].note.isEmpty());
        QCOMPARE(c.steps[1].lead, QString("NO RECORDED GAME HAD RING 4 CENTERED ON MIDDLE."));
    }

    void withoutRecordedGamesTransitionsAreAPlaceholder() {
        const PoiCopy c = poiCopy(small(false), 0, 0);
        QVERIFY(c.steps.isEmpty());
        QCOMPARE(c.transitionsMissing, QString("THERE ARE NO RECORDED GAMES FOR TEST RANGE. ADD THEM TO RECORDEDGAMES.JSON IN THE DATA FOLDER; DATA/README.MD SAYS HOW."));
        QCOMPARE(c.zonesLead, QString("WHERE THE LAST RING CLOSES WHEN RING 2 IS CENTERED ON FIRING LINE:"));
        QVERIFY(c.zonesMissing.isEmpty());
    }

    void everyShippedLocationHasFullCopy() {
        for (int mi = 0; mi < int(data_->maps.size()); mi++) {
            for (int pi = 0; pi < int(data_->maps[size_t(mi)].pois.size()); pi++) {
                const PoiCopy c = poiCopy(*data_, mi, pi);
                QVERIFY(c.exists && !c.frequency.placeholder && !c.pull.placeholder);
                QVERIFY(c.transitionsMissing.isEmpty() && c.steps.size() == 2 && !c.zonesLead.isEmpty());
                for (const QString& text : QStringList{c.frequency.caption, c.pull.caption, c.zonesLead} + c.frequency.lines + c.pull.lines)
                    QVERIFY2(text == text.toUpper() && !text.contains("NAN") && !text.contains("INF"), qPrintable(text));
            }
        }
        QVERIFY(!poiCopy(*data_, 0, 999).exists);
    }

    void indexesOutOfRangeGiveAnEmptyReport() {
        QVERIFY(poiReport(*data_, -1, 0).poi.empty());
        QVERIFY(poiReport(*data_, 99, 0).poi.empty());
        QVERIFY(poiReport(*data_, 0, -1).poi.empty());
        QVERIFY(poiReport(*data_, 0, 9999).poi.empty());
    }

    void everyShippedLocationHasAReport() {
        for (int mi = 0; mi < int(data_->maps.size()); mi++) {
            const MapInfo& m = data_->maps[size_t(mi)];
            for (int pi = 0; pi < int(m.pois.size()); pi++) {
                const PoiReport r = poiReport(*data_, mi, pi);
                QVERIFY2(r.known && r.hasFrequency && r.hasPull, m.pois[size_t(pi)].name.c_str());
                QVERIFY(std::isfinite(r.distance) && std::isfinite(r.averageDistance) && std::isfinite(r.ring3Closer));
                QVERIFY(r.pullOnRing2 >= 0 && r.pullOnRing2 <= 1);
            }
        }
    }
};

QTEST_GUILESS_MAIN(TestPoiStats)
#include "tst_poistats.moc"
