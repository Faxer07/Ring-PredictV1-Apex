// The session: which map and ring are selected, where the player's rings are, and everything that follows from
// that (the odds, the overlap warning, the sentences on screen). The pages and the overlay all read this one
// object and repaint when it says `changed`.
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <QList>
#include <QObject>
#include <QString>

#include "DataModels.h"
#include "PredictionEngine.h"

namespace rp {

// One of the three numbered spots, in words
struct SpotLine {
    double p = 0, x = 0, y = 0;
    QString percent;                   // "43%"
    QString location;                  // "ENERGY BANK"
    QString offset;                    // "60 M NORTH-WEST OF CENTER"
    QString line;                      // "43% — ENERGY BANK"
};
struct Bar {
    double share = 0;                  // 0 to 1
    QString percent;
    QString label;
};

// What the results view and the overlay show for the current rings
struct Results {
    bool hasPrediction = false;        // false while rings overlap, or when there are no odds to give
    int ring = 2;                      // the ring the odds come from
    QString mapName;
    QString warning;                   // overlap, no odds, or a ring where rings rarely are; empty when all is well
    QList<SpotLine> spots;             // best first, up to three
    QString explanation;               // refers to the pull center
    QString basis;                     // "BASED ON THE 625 RECORDED GAMES ..."
    QList<Bar> histogram;              // where the last ring closes, by location
    QString accuracyHeading;           // "HOW OFTEN IT'S RIGHT FROM RING 2 ON E-DISTRICT"
    QList<Bar> accuracy;               // empty when nothing was measured
    QString accuracyNote;
    bool accuracyPlaceholder = false;
};

class GameState : public QObject {
    Q_OBJECT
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

    explicit GameState(std::shared_ptr<const DataSet> data, QObject* parent = nullptr);
    // New data from disk: the selected map and each map's rings are kept where the maps still exist
    void setData(std::shared_ptr<const DataSet> data);
    std::shared_ptr<const DataSet> data() const { return data_; }
    const PredictionEngine& engine() const { return *engine_; }

    int mapIndex() const { return map_; }                        // -1 when the data has no maps
    const MapInfo* map() const;
    QString mapName() const;
    int stage() const { return stage_; }                         // the ring being placed: 2, 3 or 4

    void setMap(int index);
    bool setMapByName(const QString& name);
    void setStage(int ring);

    std::optional<Point> ring(int n) const;                      // where the player put Ring n on this map
    bool hasPlacedRings() const;
    bool isExample() const { return !hasPlacedRings(); }         // nothing placed yet: the example Ring 2 shows
    Ring focus() const;                                          // the ring the odds come from
    std::optional<Ring> parent() const;                          // the next bigger ring that is placed
    // The ring the map zooms in on and drags: the one being placed, or the example before the first tap
    std::optional<Ring> adjustable() const;

    void placeRing(int n, double x, double y);                   // a tap: remembers the state before, for Undo
    void beginDrag();                                            // remember the state once ...
    void dragRing(int n, double x, double y);                    // ... then move as often as the pointer does
    void newGame();
    bool canUndo() const;
    void undo();
    // Rings read off a screenshot. Rings left from an earlier game go; the newest detected ring becomes the selected one.
    void applyDetectedRings(int mapIndex, const std::vector<Ring>& rings);

    Snapshot snapshot() const;
    void restore(const Snapshot& snapshot);

    const Prediction& prediction() const { return prediction_; }
    const Results& results() const { return results_; }
    QString clashText() const;                                   // empty when no ring sticks out of a bigger one
    QString instruction(bool zoomedIn) const;                    // the line beside NEW GAME
    QString ringCaption(int n) const;                            // small print on a ring card
    static QString offsetText(int ring, double ringX, double ringY, double spotX, double spotY);
    static QString percentText(double share);                    // 0.43 -> "43%"
    static QString numberText(int value);                        // 4022 -> "4,022"
    static QString mapInWords(const QString& name);              // "E-DISTRICT" -> "E-District", for use inside a sentence

signals:
    void changed();
    void cleared();                                              // NEW GAME: the rings of this map were taken off

private:
    std::map<int, Point>& mine();
    const std::map<int, Point>* mineOrNull() const;
    void put(int n, double x, double y);
    void keep();
    void solve();
    void update() { solve(); emit changed(); }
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
