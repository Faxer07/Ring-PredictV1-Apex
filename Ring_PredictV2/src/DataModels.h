// What the app knows about the maps: the records read from data/maps.json, data/zoneStats.json and
// data/recordedGames.json, and the rules those files have to follow. Standard C++ only: the Windows program keeps the
// files on disk (DataStore.h), the web version in the browser.
//
// Every length is in meters. Every position is measured from the top-left corner of the map picture,
// x to the right and y down. data/README.md describes each field for people editing the files by hand.
#pragma once

#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace rp {

struct Point {
    double x = 0, y = 0;
    bool operator==(const Point&) const = default;
};

// A location without an outline counts as a disc this wide around its point, in meters
inline constexpr double kBareRadius = 110.0;

// A named location ("point of interest") on a map
struct Poi {
    std::string name;
    double x = 0, y = 0;               // where its name is written
    std::vector<Point> outline;        // optional: the ground that counts as this location

    // The specification's marker for "coordinates not known yet"
    bool isPlaceholder() const { return x == 0 && y == 0 && outline.empty(); }
    double area() const;               // of the outline, in square meters; 0 without one
    bool operator==(const Poi&) const = default;
};

// How often the predictor was right from one ring on one map, measured by predicting recorded games from the others
struct RingAccuracy {
    int ring = 0;
    double top1 = 0;                   // share of games where spot 1 was right
    double top3 = 0;                   // ... where any of the three spots was right
    double ringCenter = 0;             // ... where guessing the middle of the ring would have been right
    int gamesTested = 0;
    double rareEvidence = 0;           // evidence below which a ring placement counts as rare
    bool operator==(const RingAccuracy&) const = default;
};

struct MapInfo {
    std::string name;                  // as shown, e.g. "E-DISTRICT"
    std::string image;                 // picture file: looked up in the data folder, then among the built-in pictures
    std::string matchImage;            // the map as the game draws it, for reading screenshots; `image` when not given
    std::vector<std::string> otherMatchImages;           // the same map as other seasons draw it
    std::string background = "#141414";
    std::string note;                  // shown under the accuracy figures
    bool geometryPlaceholder = false;  // true when the file gave no sizes, so stand-in values are in use
    double sizeMeters = 0;             // width (and height) of the map picture
    std::array<double, 5> ringRadii{}; // Rings 1 to 5
    std::vector<std::array<double, 5>> otherRingRadii;   // other ring sizes seen in screenshots
    Point pullCenter;                  // the point the rings are pulled toward
    double pullInner = 0, pullOuter = 0;                 // reach at which the pull starts, and at which it is total
    double pullAngle = 30;             // half-width of the allowed directions at full pull, in degrees
    Point viewCenter;                  // the zoomed-out view
    double viewSpan = 0;
    Point exampleRing;                 // where Ring 2 sits before the first tap
    std::vector<RingAccuracy> accuracy;
    std::vector<Poi> pois;

    int poiIndex(const std::string& poiName) const;      // -1 when there is none by that name
    const RingAccuracy* accuracyFor(int ring) const;
    bool operator==(const MapInfo&) const = default;
};

// One row of zoneStats.json: of `sampleSize` recorded games on `map`, the share whose last ring closed on `poi`.
// `ring` is the ring the player predicts from; the app uses the row for the ring that was placed.
struct ZoneStat {
    std::string map;
    int ring = 0;
    std::string poi;
    double probability = 0;            // always a fraction here; the file may give a percentage
    int sampleSize = 0;

    // The specification's marker for "not measured yet"
    bool isPlaceholder() const { return sampleSize == 0; }
    bool operator==(const ZoneStat&) const = default;
};

// One recorded game: where the last ring closed, and where Rings 3 and 4 were centered relative to that
struct RecordedGame {
    double endX = 0, endY = 0, ring3dX = 0, ring3dY = 0, ring4dX = 0, ring4dY = 0;
    bool operator==(const RecordedGame&) const = default;
};
struct GameSet {
    std::string map;
    std::vector<RecordedGame> games;
    bool operator==(const GameSet&) const = default;
};

struct DataSet {
    std::vector<MapInfo> maps;
    std::vector<ZoneStat> stats;
    std::vector<GameSet> games;

    int mapIndex(const std::string& name) const;
    const ZoneStat* stat(const std::string& map, int ring, const std::string& poi) const;
    const GameSet* gamesFor(const std::string& map) const;
    bool operator==(const DataSet&) const = default;
};

// A data file that cannot be used. what() starts with the file name.
class DataError : public std::runtime_error {
public:
    DataError(std::string file, const std::string& message);
    const std::string& file() const { return file_; }
private:
    std::string file_;
};

// Reads the three files' text. recordedGames may be empty text: the file is optional.
// Throws DataError when a file is not valid JSON or breaks a rule of the schema.
DataSet parseDataSet(const std::string& mapsJson, const std::string& zoneStatsJson, const std::string& recordedGamesJson);

// The three data files, in this order wherever there is a list of them
inline constexpr std::array<const char*, 3> kDataFiles{"maps.json", "zoneStats.json", "recordedGames.json"};
struct DataFile {
    std::string name, text;
};
struct ImportedData {
    std::array<std::string, 3> texts;            // of the three files, with the new ones in their places
    std::array<bool, 3> isNew{};
};
// Files the user picked, taken in beside the ones in use. Each is recognised by what is in it, not by its name, and the
// three are checked together. Throws DataError, with the name of the picked file, when they cannot be used.
ImportedData importData(const std::vector<DataFile>& picked, const std::array<std::string, 3>& inUse);

// The location a point belongs to: the smallest outline that holds it, else the nearest one. -1 on a map without locations.
int assignPoi(const MapInfo& map, double x, double y);
// A point in words: "Energy Bank", "Beside Energy Bank" or "Between Energy Bank and City Hall"
std::string placeName(const MapInfo& map, double x, double y);
bool insidePolygon(const std::vector<Point>& outline, double x, double y);

} // namespace rp
