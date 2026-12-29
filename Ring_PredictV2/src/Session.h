// The session: which map and ring are selected, where the player's rings are, and everything that follows from that: the
// odds, the overlap warning and the sentences on screen. Standard C++ only. The Windows program wraps it for its windows
// (GameState.h), the phone version runs it in the browser (web/).
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "DataModels.h"
#include "PredictionEngine.h"

namespace rp {

class Session {
public:
    struct Ring {
        int n = 2;
        double x = 0, y = 0;           // center, in meters on the map
        bool example = false;          // the stand-in Ring 2 shown before the first tap
    };
    // Everything needed to put the session back as it was
    struct Snapshot {
        std::string map;
        int stage = 2;
        std::map<std::string, std::map<int, Point>> rings;
    };

    // One of the three numbered spots, in words
    struct SpotLine {
        double p = 0, x = 0, y = 0;
        std::string percent;           // "43%"
        std::string location;          // "ENERGY BANK"
        std::string offset;            // "60 M NORTH-WEST OF CENTER"
        std::string line;              // "43% — ENERGY BANK"
    };
    struct Bar {
        double share = 0;              // 0 to 1
        std::string percent;
        std::string label;
    };
    // What the results view shows for the current rings
    struct Results {
        bool hasPrediction = false;    // false while rings overlap, or when there are no odds to give
        int ring = 2;                  // the ring the odds come from
        std::string mapName;
        std::string warning;           // overlap, no odds, or a ring where rings rarely are; empty when all is well
        std::vector<SpotLine> spots;   // best first, up to three
        std::string explanation;       // refers to the pull center
        std::string basis;             // "BASED ON THE 625 RECORDED GAMES ..."
        std::vector<Bar> histogram;    // where the last ring closes, by location
        std::string accuracyHeading;   // "HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT"
        std::vector<Bar> accuracy;     // empty when nothing was measured
        std::string accuracyNote;
        bool accuracyPlaceholder = false;
    };

    explicit Session(std::shared_ptr<const DataSet> data);
    // New data: the selected map and each map's rings are kept where the maps still exist
    void setData(std::shared_ptr<const DataSet> data);
    std::shared_ptr<const DataSet> data() const { return data_; }
    const PredictionEngine& engine() const { return *engine_; }

    int mapIndex() const { return map_; }                        // -1 when the data has no maps
    const MapInfo* map() const;
    std::string mapName() const;
    int stage() const { return stage_; }                         // the ring being placed: 2, 3 or 4

    // Each of these says whether it did anything: then the odds and sentences have been worked out anew
    bool setMap(int index);
    bool setStage(int ring);
    bool placeRing(int n, double x, double y);                   // a tap: remembers the state before, for Undo
    void beginDrag();                                            // remember the state once ...
    bool dragRing(int n, double x, double y);                    // ... then move as often as the pointer does
    bool newGame();
    bool undo();
    // Rings read off a picture. Rings left from an earlier game go; the newest detected ring becomes the selected one.
    bool applyDetectedRings(int mapIndex, const std::vector<Ring>& rings);
    Snapshot snapshot() const;
    void restore(const Snapshot& snapshot);

    std::optional<Point> ring(int n) const;                      // where the player put Ring n on this map
    bool hasPlacedRings() const;
    bool isExample() const { return !hasPlacedRings(); }         // nothing placed yet: the example Ring 2 shows
    Ring focus() const;                                          // the ring the odds come from
    std::optional<Ring> parent() const;                          // the next bigger ring that is placed
    // The ring the map zooms in on and drags: the one being placed, or the example before the first tap
    std::optional<Ring> adjustable() const;
    bool canUndo() const;

    const Prediction& prediction() const { return prediction_; }
    const Results& results() const { return results_; }
    std::string clashText() const;                               // empty when no ring sticks out of a bigger one
    std::string instruction(bool zoomedIn) const;                // the line beside NEW GAME
    std::string ringCaption(int n) const;                        // small print on a ring card
    static std::string offsetText(int ring, double ringX, double ringY, double spotX, double spotY);
    static std::string mapInWords(const std::string& name);      // "E-DISTRICT" -> "E-District", for use inside a sentence

private:
    std::map<int, Point>& mine();
    const std::map<int, Point>* mineOrNull() const;
    void put(int n, double x, double y);
    void keep();
    void solve();
    void chooseNewestStage();
    std::optional<Ring> at(int n) const;

    std::shared_ptr<const DataSet> data_;
    std::unique_ptr<PredictionEngine> engine_;
    int map_ = -1, stage_ = 2;
    std::map<std::string, std::map<int, Point>> rings_;          // per map name: Ring number -> center
    struct Past { int stage; std::map<int, Point> rings; };
    std::map<std::string, std::vector<Past>> past_;              // per map name: earlier states, for Undo
    Prediction prediction_;
    Results results_;
};

} // namespace rp
