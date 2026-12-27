// The session: which map and ring are selected, where the rings are, the overlap check, and the words on screen.
#include <QtTest>
#include <QFile>
#include <QSignalSpy>

#include "DataModels.h"
#include "GameState.h"

using namespace rp;

static std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}
static std::shared_ptr<const DataSet> shippedData() {
    static const auto data = std::make_shared<const DataSet>(parseDataSet(
        readFile(RP_DATA_DIR "/maps.json"), readFile(RP_DATA_DIR "/zoneStats.json"), readFile(RP_DATA_DIR "/recordedGames.json")));
    return data;
}

class TestGameState : public QObject {
    Q_OBJECT
private slots:
    void startsOnEDistrictRing2WithTheExampleRing() {
        GameState s(shippedData());
        QCOMPARE(s.mapName(), QString("E-DISTRICT"));
        QCOMPARE(s.stage(), 2);
        QVERIFY(s.isExample());
        QVERIFY(!s.hasPlacedRings());
        const GameState::Ring f = s.focus();
        QCOMPARE(f.n, 2);
        QCOMPARE(f.x, shippedData()->maps[0].exampleRing.x);
        QCOMPARE(s.instruction(false), QString("TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST."));
    }
    void tappingMovesTheSelectedRing() {
        GameState s(shippedData());
        QSignalSpy changed(&s, &GameState::changed);
        s.placeRing(2, 1000, 1100);
        QVERIFY(!s.isExample());
        QVERIFY(s.ring(2).has_value());
        QCOMPARE(s.ring(2)->x, 1000.0);
        QCOMPARE(s.ring(2)->y, 1100.0);
        QCOMPARE(changed.count(), 1);
        s.placeRing(2, 1200, 900);
        QCOMPARE(s.ring(2)->x, 1200.0);
        QCOMPARE(s.instruction(false), QString("TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST."));
        QCOMPARE(s.instruction(true), QString("DRAG UNTIL THE CIRCLE MATCHES YOUR RING 2."));
    }
    void aRingCannotLeaveTheMap() {
        GameState s(shippedData());
        s.placeRing(2, -500, 99999);
        QCOMPARE(s.ring(2)->x, 0.0);
        QCOMPARE(s.ring(2)->y, shippedData()->maps[0].sizeMeters);
    }
    void instructionsGuideTheNextRing() {
        GameState s(shippedData());
        s.setStage(3);
        QCOMPARE(s.instruction(false), QString("TAP THE MAP TO PLACE RING 3."));
        s.placeRing(2, 1000, 1100);
        s.setStage(3);
        QCOMPARE(s.instruction(false), QString("TAP INSIDE RING 2 TO PLACE RING 3."));
        s.placeRing(3, 1050, 1100);
        QCOMPARE(s.instruction(false), QString("TAP TO MOVE RING 3, OR ZOOM IN TO ADJUST."));
        QCOMPARE(s.focus().n, 3);                                 // the odds now come from the newest ring
    }
    void switchingMapsKeepsEachMapsRings() {
        GameState s(shippedData());
        s.placeRing(2, 1000, 1100);
        s.setMap(1);
        QCOMPARE(s.mapName(), QString("OLYMPUS"));
        QVERIFY(s.isExample());
        s.setMap(0);
        QCOMPARE(s.ring(2)->x, 1000.0);
        s.setMap(99);                                             // out of range: ignored
        QCOMPARE(s.mapName(), QString("E-DISTRICT"));
        s.setStage(7);
        QCOMPARE(s.stage(), 2);
    }
    void aNewGameAnnouncesItself() {
        GameState s(shippedData());
        QSignalSpy cleared(&s, &GameState::cleared);
        s.placeRing(2, 1500, 1000);
        QCOMPARE(cleared.count(), 0);
        s.newGame();
        QCOMPARE(cleared.count(), 1);
        s.undo();                                                   // taking it back is not a new game
        QCOMPARE(cleared.count(), 1);
    }
    void newGameClearsTheRingsAndUndoBringsThemBack() {
        GameState s(shippedData());
        s.placeRing(2, 1000, 1100);
        s.setStage(3);
        s.placeRing(3, 1050, 1100);
        s.newGame();
        QVERIFY(s.isExample());
        QCOMPARE(s.stage(), 2);
        QVERIFY(s.canUndo());
        s.undo();
        QCOMPARE(s.stage(), 3);
        QCOMPARE(s.ring(3)->x, 1050.0);
        s.undo();                                                 // before Ring 3 was placed
        QVERIFY(!s.ring(3).has_value());
        QCOMPARE(s.ring(2)->x, 1000.0);
    }

    // ---- Overlap check (specification 6.6)
    void aRingStickingOutOfTheOneBeforeItIsReportedInTheSpecsWords() {
        GameState s(shippedData());
        s.placeRing(2, 1000, 1000);
        // Ring 2 is 330.2 m and Ring 3 203.2 m, so the centers may be 127 m apart. 472 m is 345 m too far.
        s.placeRing(3, 1472, 1000);
        QCOMPARE(s.clashText(), QString("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 345 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF."));
        const Results r = s.results();
        QVERIFY(!r.hasPrediction);                                // prediction is off until the rings are fixed
        QVERIFY(r.spots.isEmpty());
        QVERIFY(r.histogram.isEmpty());
        QCOMPARE(r.warning, s.clashText());
    }
    void fixingTheRingBringsThePredictionBack() {
        GameState s(shippedData());
        s.placeRing(2, 1000, 1000);
        s.placeRing(3, 1472, 1000);
        QVERIFY(!s.results().hasPrediction);
        s.placeRing(3, 1080, 1000);
        QCOMPARE(s.clashText(), QString());
        QVERIFY(s.results().hasPrediction);
    }
    void aRingThatBarelyTouchesTheEdgeIsNotAnOverlap() {
        GameState s(shippedData());
        s.placeRing(2, 1000, 1000);
        s.placeRing(3, 1000 + 127 + 20, 1000);                    // 20 m over: within what a tap can miss by
        QCOMPARE(s.clashText(), QString());
        s.placeRing(3, 1000 + 127 + 30, 1000);
        QCOMPARE(s.clashText(), QString("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT 30 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF."));
    }
    void ring4IsCheckedAgainstRing2AndRing3() {
        GameState s(shippedData());
        s.placeRing(2, 1000, 1000);
        s.placeRing(4, 1500, 1000);
        QVERIFY(s.clashText().startsWith("RING 4 STICKS OUT OF YOUR RING 2 BY ABOUT "));
        s.placeRing(4, 1010, 1000);
        s.placeRing(3, 1100, 1000);                               // Ring 4 is now 90 m from Ring 3's center; 101.6 m is allowed
        QCOMPARE(s.clashText(), QString());
        s.placeRing(3, 1127, 1150);
        QVERIFY(s.clashText().startsWith("RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT ") || s.clashText().startsWith("RING 4 STICKS OUT OF YOUR RING 3 BY ABOUT "));
    }

    // ---- Results (specification 6.7 and 8)
    void resultsCarryTheSpecsSentences() {
        GameState s(shippedData());
        const Results r = s.results();                            // the example Ring 2 on E-District
        QVERIFY(r.hasPrediction);
        QCOMPARE(int(r.spots.size()), 3);
        QVERIFY(QRegularExpression("^\\d{1,3}%$").match(r.spots[0].percent).hasMatch());
        QCOMPARE(r.spots[0].location, r.spots[0].location.toUpper());
        QVERIFY(!r.spots[0].location.isEmpty());
        QVERIFY2(QRegularExpression("^(\\d+ M (NORTH|SOUTH|EAST|WEST|NORTH-EAST|NORTH-WEST|SOUTH-EAST|SOUTH-WEST) OF CENTER|RIGHT IN THE MIDDLE OF RING 2)$").match(r.spots[0].offset).hasMatch(), qPrintable(r.spots[0].offset));
        QVERIFY2(QRegularExpression("^\\d{1,3}% — .+$").match(r.spots[1].line).hasMatch(), qPrintable(r.spots[1].line));
        QVERIFY2(QRegularExpression("^BASED ON THE [\\d,]+ RECORDED GAMES THAT ENDED WHERE THIS RING CAN STILL CLOSE, OUT OF 4,022 ON E-DISTRICT$").match(r.basis).hasMatch(), qPrintable(r.basis));
        QCOMPARE(r.accuracyHeading, QString("HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT"));
        QVERIFY2(r.explanation.contains("pull center"), qPrintable(r.explanation));
        QVERIFY2(QRegularExpression("^The middle of Ring 2 is (only )?[\\d,]+ m from the pull center \\(the cross\\)").match(r.explanation).hasMatch(), qPrintable(r.explanation));
        QVERIFY(r.warning.isEmpty());
    }
    void theBasisCountsGamesInReachWithThousandsSeparators() {
        GameState s(shippedData());
        s.placeRing(2, 1534.6, 947.1);
        QCOMPARE(s.results().basis, QString("BASED ON THE 543 RECORDED GAMES THAT ENDED WHERE THIS RING CAN STILL CLOSE, OUT OF 4,022 ON E-DISTRICT"));
    }
    void offsetsAreRoundedAndNamedByCompassPoint() {
        QCOMPARE(GameState::offsetText(2, 1000, 1000, 1000 - 42.4, 1000 - 42.4), QString("60 M NORTH-WEST OF CENTER"));
        QCOMPARE(GameState::offsetText(2, 1000, 1000, 1151, 1000), QString("150 M EAST OF CENTER"));
        QCOMPARE(GameState::offsetText(4, 1000, 1000, 1000, 1033), QString("35 M SOUTH OF CENTER"));
        QCOMPARE(GameState::offsetText(2, 1000, 1000, 1010, 1010), QString("RIGHT IN THE MIDDLE OF RING 2"));
    }
    void accuracyComesFromTheDataFileWithV1sFigures() {
        GameState s(shippedData());
        const Results r = s.results();
        QVERIFY(!r.accuracyPlaceholder);
        QCOMPARE(int(r.accuracy.size()), 3);
        QCOMPARE(r.accuracy[0].percent, QString("60%"));
        QCOMPARE(r.accuracy[0].label, QString("Spot 1"));
        QCOMPARE(r.accuracy[1].percent, QString("92%"));
        QCOMPARE(r.accuracy[1].label, QString("Any of the three spots"));
        QCOMPARE(r.accuracy[2].label, QString("Just guessing the middle of Ring 2"));
        QCOMPARE(r.accuracyNote, QString("Tested on 4,022 recorded games, predicting each one from the others. Right means the last ring was centered within 100 m of the spot."));
    }
    void histogramListsLocationsBiggestFirstAndAddsUp() {
        GameState s(shippedData());
        const Results r = s.results();
        QVERIFY(r.histogram.size() >= 2 && r.histogram.size() <= 7);
        double sum = 0;
        for (int i = 0; i < r.histogram.size(); i++) {
            sum += r.histogram[i].share;
            // names as the map writes them
            QVERIFY2(r.histogram[i].label == "Elsewhere" || shippedData()->maps[0].poiIndex(r.histogram[i].label.toStdString()) >= 0, qPrintable(r.histogram[i].label));
            if (i && r.histogram[i].label != "Elsewhere") QVERIFY(r.histogram[i - 1].share >= r.histogram[i].share);
        }
        QVERIFY(std::abs(sum - 1.0) < 0.01);
    }
    void histogramLeavesOutLocationsThatWouldRead0Percent() {
        GameState s(shippedData());
        s.placeRing(2, 1534.6, 947.1);                                   // nearly all of the odds in two locations
        const Results r = s.results();
        QVERIFY(r.hasPrediction);
        QVERIFY(r.histogram.size() >= 2);
        double sum = 0;
        for (const Bar& bar : r.histogram) {
            QVERIFY2(bar.percent != "0%", qPrintable(bar.label));
            sum += bar.share;
        }
        QVERIFY(std::abs(sum - 1.0) < 0.01);                             // what was left out is counted under Elsewhere
    }
    void theRingCardsCaptionsAreShortSentences() {
        GameState s(shippedData());
        QCOMPARE(s.ringCaption(2), QString("Right 60% of the time"));
        const Poi& bank = shippedData()->maps[0].pois[size_t(shippedData()->maps[0].poiIndex("Energy Bank"))];
        s.placeRing(2, bank.x, bank.y);
        QCOMPARE(s.ringCaption(2), QString("Placed at Energy Bank"));
        s.placeRing(2, 30, 30);                                          // off every location
        QVERIFY2(QRegularExpression("^Placed (beside [A-Z]|between [A-Z].* and [A-Z])").match(s.ringCaption(2)).hasMatch(), qPrintable(s.ringCaption(2)));
    }
    // Map names are capitals on buttons and headings, and words like any other name inside a sentence
    void aMapsNameIsWrittenAsANameInsideASentence() {
        QCOMPARE(GameState::mapInWords("E-DISTRICT"), QString("E-District"));
        QCOMPARE(GameState::mapInWords("WORLD'S EDGE"), QString("World's Edge"));
        QCOMPARE(GameState::mapInWords("BROKEN MOON"), QString("Broken Moon"));
        QCOMPARE(GameState::mapInWords("OLYMPUS"), QString("Olympus"));
        QCOMPARE(GameState::mapInWords("King's Canyon at Night"), QString("King's Canyon at Night"));   // already written as one
        QCOMPARE(GameState::mapInWords(""), QString());
    }
    void aRingWhereNothingEverEndedSaysSoInsteadOfGuessing() {
        GameState s(shippedData());
        s.placeRing(2, 30, 30);
        const Results r = s.results();
        QVERIFY(!r.hasPrediction);
        QVERIFY(r.spots.isEmpty());
        QCOMPARE(r.warning, QString("NONE OF THE 4,022 RECORDED GAMES ON E-DISTRICT HAD A RING 2 LIKE THIS, SO THERE ARE NO ODDS TO SHOW. CHECK THE MAP AND THE CIRCLE."));
        QVERIFY(r.basis.isEmpty());
    }

    // ---- Maps without real numbers (placeholders)
    void aMapWithPlaceholderDataShowsPlaceholdersNotNumbers() {
        const std::string maps = R"([{"name": "BLANK", "pois": [{"name": "A", "x": 900, "y": 900}]}])";
        const std::string stats = R"([{"map": "BLANK", "ring": 2, "poi": "A", "probability": 0.00, "sampleSize": 0}])";
        GameState s(std::make_shared<const DataSet>(parseDataSet(maps, stats, "")));
        const Results r = s.results();
        QVERIFY(!r.hasPrediction);
        QVERIFY2(r.warning.contains("PLACEHOLDER"), qPrintable(r.warning));
        QVERIFY(r.accuracyPlaceholder);
        QVERIFY(r.accuracy.isEmpty());
        QCOMPARE(r.accuracyHeading, QString("HOW OFTEN IT'S RIGHT FROM RING 2 ON BLANK"));
        QVERIFY2(r.accuracyNote.startsWith("N/A (PLACEHOLDER)"), qPrintable(r.accuracyNote));
    }
    void aDataSetWithNoMapsDoesNotCrash() {
        GameState s(std::make_shared<const DataSet>(parseDataSet("[]", "[]", "")));
        QCOMPARE(s.mapIndex(), -1);
        QCOMPARE(s.mapName(), QString());
        s.placeRing(2, 10, 10);
        s.setStage(3);
        s.newGame();
        QVERIFY(!s.results().hasPrediction);
    }

    // ---- New data arriving while the app runs
    void newDataKeepsTheSelectedMapAndItsRings() {
        GameState s(shippedData());
        s.setMap(3);
        s.placeRing(2, 1200, 1300);
        DataSet edited = *shippedData();
        edited.maps.erase(edited.maps.begin());                   // E-DISTRICT removed: STORM POINT is now third
        std::erase_if(edited.stats, [](const ZoneStat& z) { return z.map == "E-DISTRICT"; });
        std::erase_if(edited.games, [](const GameSet& g) { return g.map == "E-DISTRICT"; });
        s.setData(std::make_shared<const DataSet>(edited));
        QCOMPARE(s.mapName(), QString("STORM POINT"));
        QCOMPARE(s.ring(2)->x, 1200.0);
    }
    void whenTheSelectedMapDisappearsTheFirstMapIsShown() {
        GameState s(shippedData());
        s.setMap(4);
        DataSet edited = *shippedData();
        edited.maps.pop_back();
        std::erase_if(edited.stats, [](const ZoneStat& z) { return z.map == "WORLD'S EDGE"; });
        std::erase_if(edited.games, [](const GameSet& g) { return g.map == "WORLD'S EDGE"; });
        s.setData(std::make_shared<const DataSet>(edited));
        QCOMPARE(s.mapName(), QString("E-DISTRICT"));
    }

    // ---- Rings read from a screenshot
    void detectedRingsReplaceTheOldGame() {
        GameState s(shippedData());
        s.placeRing(2, 400, 400);
        s.setStage(3);
        s.placeRing(3, 420, 400);
        s.applyDetectedRings(0, {{2, 1500, 1500, false}});         // a Ring 2 far from the old one: a new game
        QCOMPARE(s.ring(2)->x, 1500.0);
        QVERIFY(!s.ring(3).has_value());
        QCOMPARE(s.stage(), 2);
        s.applyDetectedRings(0, {{2, 1500, 1500, false}, {3, 1550, 1500, false}});
        QCOMPARE(s.stage(), 3);
        QCOMPARE(s.ring(3)->x, 1550.0);
        s.undo();                                                 // one step back: before the second screenshot
        QVERIFY(!s.ring(3).has_value());
    }
    void aSnapshotPutsEverythingBack() {
        GameState s(shippedData());
        s.placeRing(2, 400, 400);
        const GameState::Snapshot before = s.snapshot();
        s.setMap(2);
        s.placeRing(2, 900, 900);
        s.restore(before);
        QCOMPARE(s.mapName(), QString("E-DISTRICT"));
        QCOMPARE(s.ring(2)->x, 400.0);
        s.setMap(2);
        QVERIFY(s.isExample());
    }
};

QTEST_GUILESS_MAIN(TestGameState)
#include "tst_gamestate.moc"
