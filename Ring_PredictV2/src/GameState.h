// The session for the windows of the program: Session.h with Qt's strings and signals around it. The pages and the
// overlay all read this one object and repaint when it says `changed`.
#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <QList>
#include <QObject>
#include <QString>

#include "DataModels.h"
#include "PredictionEngine.h"
#include "Session.h"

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
    using Ring = Session::Ring;
    using Snapshot = Session::Snapshot;

    explicit GameState(std::shared_ptr<const DataSet> data, QObject* parent = nullptr);
    // New data from disk: the selected map and each map's rings are kept where the maps still exist
    void setData(std::shared_ptr<const DataSet> data);
    std::shared_ptr<const DataSet> data() const { return session_.data(); }
    const PredictionEngine& engine() const { return session_.engine(); }

    int mapIndex() const { return session_.mapIndex(); }         // -1 when the data has no maps
    const MapInfo* map() const { return session_.map(); }
    QString mapName() const;
    int stage() const { return session_.stage(); }               // the ring being placed: 2, 3 or 4

    void setMap(int index);
    bool setMapByName(const QString& name);
    void setStage(int ring);

    std::optional<Point> ring(int n) const { return session_.ring(n); }          // where the player put Ring n on this map
    bool hasPlacedRings() const { return session_.hasPlacedRings(); }
    bool isExample() const { return session_.isExample(); }      // nothing placed yet: the example Ring 2 shows
    Ring focus() const { return session_.focus(); }              // the ring the odds come from
    std::optional<Ring> parent() const { return session_.parent(); }             // the next bigger ring that is placed
    // The ring the map zooms in on and drags: the one being placed, or the example before the first tap
    std::optional<Ring> adjustable() const { return session_.adjustable(); }

    void placeRing(int n, double x, double y);                   // a tap: remembers the state before, for Undo
    void beginDrag();                                            // remember the state once ...
    void dragRing(int n, double x, double y);                    // ... then move as often as the pointer does
    void newGame();
    bool canUndo() const { return session_.canUndo(); }
    void undo();
    // Rings read off a screenshot. Rings left from an earlier game go; the newest detected ring becomes the selected one.
    void applyDetectedRings(int mapIndex, const std::vector<Ring>& rings);

    Snapshot snapshot() const { return session_.snapshot(); }
    void restore(const Snapshot& snapshot);

    const Prediction& prediction() const { return session_.prediction(); }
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
    void solved();                                               // the session has new odds: hands them on
    Session session_;
    Results results_;
};

} // namespace rp
