#include "DataModels.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <tuple>

#include <nlohmann/json.hpp>

namespace rp {

using json = nlohmann::json;

namespace {

const char* const kMapsFile = kDataFiles[0];
const char* const kStatsFile = kDataFiles[1];
const char* const kGamesFile = kDataFiles[2];

// Stand-in geometry for a map that gives none: the sizes most maps share
const double kDefaultSize = 2286.0;
const std::array<double, 5> kDefaultRadii{673.1, 330.2, 203.2, 101.6, 50.8};
const double kDefaultInner = 762.0, kDefaultOuter = 1016.0;
// What the numbers can be. The five maps are 2,191 to 2,591 m wide, so anything far outside these is a slip: a lost
// decimal point, or another unit. It is refused rather than tried, because the work for the odds grows with the
// square of the ring sizes, up to minutes and then to more memory than there is.
const double kSmallestMap = 100, kLargestMap = 5000, kSmallestRing = 1, kFarthest = 100000;
const double kMostGames = 1e9;
const double kPi = 3.14159265358979323846;

std::string inQuotes(const std::string& s) { return "\"" + s + "\""; }

json parseText(const std::string& text, const char* file) {
    try {
        return json::parse(text, nullptr, true, /* ignore_comments */ true);
    } catch (const json::exception& e) {                         // not only parse_error: 1e999 is an out_of_range
        std::string why = e.what();                              // "[json.exception.parse_error.101] parse error at line 1, ..."
        const auto cut = why.find("] ");
        if (cut != std::string::npos) why = why.substr(cut + 2);
        throw DataError(file, "not valid JSON (" + why + ")");
    }
}

// A number as people write it: 12 or 12.5, not 12.500000
std::string plain(double v) {
    char text[40];
    std::snprintf(text, sizeof text, "%.10g", v);
    return text;
}
bool usableNumber(const json& v) { return v.is_number() && std::abs(v.get<double>()) <= kFarthest; }

// Reads obj[key] as a number; `where` says which record this is, for the error message
double number(const json& obj, const char* key, const char* file, const std::string& where) {
    if (!obj.contains(key) || !obj[key].is_number()) throw DataError(file, where + ": " + inQuotes(key) + " must be a number");
    if (!usableNumber(obj[key])) throw DataError(file, where + ": " + inQuotes(key) + " must be between " + plain(-kFarthest) + " and " + plain(kFarthest));
    return obj[key].get<double>();
}
// A width in meters: of a map, or of the part of it on show
double width(const json& obj, const char* key, const char* file, const std::string& where) {
    const double v = obj[key].is_number() ? obj[key].get<double>() : 0;
    if (v < kSmallestMap || v > kLargestMap) throw DataError(file, where + ": " + inQuotes(key) + " must be a number of meters between " + plain(kSmallestMap) + " and " + plain(kLargestMap));
    return v;
}
// How many games
int count(const json& obj, const char* key, const char* file, const std::string& where) {
    if (!obj.contains(key) || !obj[key].is_number_integer() || obj[key].get<double>() < 0 || obj[key].get<double>() > kMostGames)
        throw DataError(file, where + ": " + inQuotes(key) + " must be a whole number from 0 to " + plain(kMostGames));
    return obj[key].get<int>();
}
// One of the rings the odds are for
int ringNumber(const json& obj, const char* file, const std::string& where) {
    if (!obj.contains("ring") || !obj["ring"].is_number_integer() || obj["ring"].get<long long>() < 2 || obj["ring"].get<long long>() > 4)
        throw DataError(file, where + ": \"ring\" must be 2, 3 or 4");
    return obj["ring"].get<int>();
}
std::string text(const json& obj, const char* key, const char* file, const std::string& where) {
    if (!obj.contains(key) || !obj[key].is_string() || obj[key].get<std::string>().empty())
        throw DataError(file, where + ": " + inQuotes(key) + " must be text");
    return obj[key].get<std::string>();
}
Point point(const json& obj, const char* key, const char* file, const std::string& where) {
    if (!obj[key].is_object()) throw DataError(file, where + ": " + inQuotes(key) + " must be { \"x\": ..., \"y\": ... }");
    const std::string inner = where + ", " + inQuotes(key);
    return {number(obj[key], "x", file, inner), number(obj[key], "y", file, inner)};
}
// The radii of Rings 1 to 5 on a map this wide
std::array<double, 5> ringSizes(const json& v, const char* key, double mapWidth, const std::string& where) {
    std::array<double, 5> out{};
    bool fine = v.is_array() && v.size() == 5 && std::all_of(v.begin(), v.end(), [](const json& r) { return r.is_number(); });
    for (size_t i = 0; fine && i < 5; i++) {
        out[i] = v[i].get<double>();
        fine = out[i] >= kSmallestRing && (!i || out[i] < out[i - 1]);
    }
    if (!fine) throw DataError(kMapsFile, where + ": " + inQuotes(key) + " must hold five sizes in meters for Rings 1 to 5, each smaller than the one before and none below " + plain(kSmallestRing));
    if (out[0] * 2 > mapWidth)
        throw DataError(kMapsFile, where + ": in " + inQuotes(key) + ", Ring 1 is wider than the map (radius " + plain(out[0]) + " m, map " + plain(mapWidth) + " m). Check the decimal points");
    return out;
}

std::vector<MapInfo> readMaps(const json& root) {
    if (!root.is_array()) throw DataError(kMapsFile, "must be a list of maps");
    std::vector<MapInfo> maps;
    std::set<std::string> seen;
    for (size_t i = 0; i < root.size(); i++) {
        const json& j = root[i];
        std::string where = "map " + std::to_string(i + 1);
        if (!j.is_object()) throw DataError(kMapsFile, where + ": must be an object with a \"name\" and \"pois\"");
        MapInfo m;
        m.name = text(j, "name", kMapsFile, where);
        where += " (" + inQuotes(m.name) + ")";
        if (!seen.insert(m.name).second) throw DataError(kMapsFile, "the map " + inQuotes(m.name) + " is listed twice");

        if (j.contains("image")) m.image = text(j, "image", kMapsFile, where);
        m.matchImage = j.contains("matchImage") ? text(j, "matchImage", kMapsFile, where) : m.image;
        if (j.contains("otherMatchImages")) {
            const json& list = j["otherMatchImages"];
            const bool fine = list.is_array() && std::all_of(list.begin(), list.end(), [](const json& v) { return v.is_string() && !v.get<std::string>().empty(); });
            if (!fine) throw DataError(kMapsFile, where + ": \"otherMatchImages\" must be a list of picture files");
            m.otherMatchImages = list.get<std::vector<std::string>>();
        }
        if (j.contains("background")) m.background = text(j, "background", kMapsFile, where);
        if (j.contains("note") && j["note"].is_string()) m.note = j["note"].get<std::string>();

        if (j.contains("placeholderGeometry") && !j["placeholderGeometry"].is_boolean()) throw DataError(kMapsFile, where + ": \"placeholderGeometry\" must be true or false");
        m.geometryPlaceholder = !j.contains("sizeMeters") || !j.contains("ringRadiiMeters") || j.value("placeholderGeometry", false);
        m.sizeMeters = j.contains("sizeMeters") ? width(j, "sizeMeters", kMapsFile, where) : kDefaultSize;
        m.ringRadii = j.contains("ringRadiiMeters") ? ringSizes(j["ringRadiiMeters"], "ringRadiiMeters", m.sizeMeters, where) : kDefaultRadii;
        if (j.contains("otherRingRadiiMeters")) {
            const json& list = j["otherRingRadiiMeters"];
            if (!list.is_array()) throw DataError(kMapsFile, where + ": \"otherRingRadiiMeters\" must be a list of ring-size lists");
            for (const json& one : list) m.otherRingRadii.push_back(ringSizes(one, "otherRingRadiiMeters", m.sizeMeters, where));
        }
        m.pullCenter = j.contains("pullCenter") ? point(j, "pullCenter", kMapsFile, where) : Point{m.sizeMeters / 2, m.sizeMeters / 2};
        m.pullInner = kDefaultInner; m.pullOuter = kDefaultOuter; m.pullAngle = 30;
        if (j.contains("pull")) {
            const json& p = j["pull"];
            if (!p.is_object()) throw DataError(kMapsFile, where + ": \"pull\" must be an object");
            const std::string inner = where + ", \"pull\"";
            if (p.contains("innerMeters")) m.pullInner = number(p, "innerMeters", kMapsFile, inner);
            if (p.contains("outerMeters")) m.pullOuter = number(p, "outerMeters", kMapsFile, inner);
            if (p.contains("angleDegrees")) m.pullAngle = number(p, "angleDegrees", kMapsFile, inner);
            if (m.pullInner < 0 || m.pullOuter <= m.pullInner) throw DataError(kMapsFile, inner + ": \"outerMeters\" must be more than \"innerMeters\"");
            if (m.pullAngle <= 0 || m.pullAngle > 180) throw DataError(kMapsFile, inner + ": \"angleDegrees\" must be between 0 and 180");
        }
        m.viewCenter = {m.sizeMeters / 2, m.sizeMeters / 2};
        m.viewSpan = m.sizeMeters;
        if (j.contains("view")) {
            m.viewCenter = point(j, "view", kMapsFile, where);
            if (j["view"].contains("spanMeters")) m.viewSpan = width(j["view"], "spanMeters", kMapsFile, where + ", \"view\"");
        }
        m.exampleRing = j.contains("exampleRing") ? point(j, "exampleRing", kMapsFile, where) : Point{m.sizeMeters * 0.62, m.sizeMeters * 0.42};

        if (j.contains("accuracy")) {
            if (!j["accuracy"].is_array()) throw DataError(kMapsFile, where + ": \"accuracy\" must be a list");
            for (const json& a : j["accuracy"]) {
                const std::string inner = where + ", \"accuracy\"";
                if (!a.is_object()) throw DataError(kMapsFile, inner + ": each entry must be an object");
                RingAccuracy acc;
                acc.ring = ringNumber(a, kMapsFile, inner);
                acc.top1 = number(a, "top1", kMapsFile, inner);
                acc.top3 = number(a, "top3", kMapsFile, inner);
                acc.ringCenter = a.contains("ringCenter") ? number(a, "ringCenter", kMapsFile, inner) : 0;
                acc.gamesTested = a.contains("gamesTested") ? count(a, "gamesTested", kMapsFile, inner) : 0;
                acc.rareEvidence = a.contains("rareEvidence") ? number(a, "rareEvidence", kMapsFile, inner) : 0;
                for (double share : {acc.top1, acc.top3, acc.ringCenter})
                    if (share < 0 || share > 1) throw DataError(kMapsFile, inner + ": shares must be between 0 and 1");
                m.accuracy.push_back(acc);
            }
        }

        if (j.contains("pois")) {
            if (!j["pois"].is_array()) throw DataError(kMapsFile, where + ": \"pois\" must be a list");
            std::set<std::string> names;
            for (size_t k = 0; k < j["pois"].size(); k++) {
                const json& p = j["pois"][k];
                std::string at = where + ", location " + std::to_string(k + 1);
                if (!p.is_object()) throw DataError(kMapsFile, at + ": must be an object with \"name\", \"x\" and \"y\"");
                Poi poi;
                poi.name = text(p, "name", kMapsFile, at);
                at += " (" + inQuotes(poi.name) + ")";
                if (!names.insert(poi.name).second) throw DataError(kMapsFile, where + ": the location " + inQuotes(poi.name) + " is listed twice");
                poi.x = number(p, "x", kMapsFile, at);
                poi.y = number(p, "y", kMapsFile, at);
                if (p.contains("outline")) {
                    const json& o = p["outline"];
                    const bool fine = o.is_array() && o.size() >= 3 && std::all_of(o.begin(), o.end(), [](const json& q) {
                        return q.is_array() && q.size() == 2 && usableNumber(q[0]) && usableNumber(q[1]);
                    });
                    if (!fine) throw DataError(kMapsFile, at + ": \"outline\" must be a list of at least three [x, y] points");
                    for (const json& q : o) poi.outline.push_back({q[0].get<double>(), q[1].get<double>()});
                }
                m.pois.push_back(std::move(poi));
            }
        }
        maps.push_back(std::move(m));
    }
    return maps;
}

std::vector<ZoneStat> readStats(const json& root, const std::vector<MapInfo>& maps) {
    if (!root.is_array()) throw DataError(kStatsFile, "must be a list of rows");
    std::vector<ZoneStat> stats;
    std::set<std::tuple<std::string, int, std::string>> seen;
    for (size_t i = 0; i < root.size(); i++) {
        const json& j = root[i];
        const std::string where = "row " + std::to_string(i + 1);
        if (!j.is_object()) throw DataError(kStatsFile, where + ": must be an object with \"map\", \"ring\", \"poi\", \"probability\" and \"sampleSize\"");
        ZoneStat s;
        s.map = text(j, "map", kStatsFile, where);
        const auto map = std::find_if(maps.begin(), maps.end(), [&](const MapInfo& m) { return m.name == s.map; });
        if (map == maps.end()) throw DataError(kStatsFile, where + ": there is no map " + inQuotes(s.map) + " in maps.json");
        s.ring = ringNumber(j, kStatsFile, where);
        s.poi = text(j, "poi", kStatsFile, where);
        if (map->poiIndex(s.poi) < 0) throw DataError(kStatsFile, where + ": the map " + inQuotes(s.map) + " has no location " + inQuotes(s.poi) + " in maps.json");
        s.probability = number(j, "probability", kStatsFile, where);
        if (s.probability < 0 || s.probability > 100)
            throw DataError(kStatsFile, where + ": \"probability\" must be a fraction between 0 and 1, or a percentage up to 100");
        if (s.probability > 1) s.probability /= 100;             // a value above 1 is a percentage
        s.sampleSize = count(j, "sampleSize", kStatsFile, where);
        if (!seen.insert({s.map, s.ring, s.poi}).second)
            throw DataError(kStatsFile, where + ": " + s.map + ", Ring " + std::to_string(s.ring) + ", " + s.poi + " is listed twice");
        stats.push_back(std::move(s));
    }
    return stats;
}

std::vector<GameSet> readGames(const json& root, const std::vector<MapInfo>& maps) {
    if (!root.is_array()) throw DataError(kGamesFile, "must be a list with one entry per map");
    std::vector<GameSet> sets;
    std::set<std::string> seen;
    for (size_t i = 0; i < root.size(); i++) {
        const json& j = root[i];
        std::string where = "entry " + std::to_string(i + 1);
        if (!j.is_object()) throw DataError(kGamesFile, where + ": must be an object with \"map\" and \"games\"");
        GameSet set;
        set.map = text(j, "map", kGamesFile, where);
        where = "map " + inQuotes(set.map);
        if (std::none_of(maps.begin(), maps.end(), [&](const MapInfo& m) { return m.name == set.map; }))
            throw DataError(kGamesFile, where + ": there is no map " + inQuotes(set.map) + " in maps.json");
        if (!seen.insert(set.map).second) throw DataError(kGamesFile, where + " is listed twice");
        if (!j.contains("games") || !j["games"].is_array()) throw DataError(kGamesFile, where + ": \"games\" must be a list");
        set.games.reserve(j["games"].size());
        for (size_t k = 0; k < j["games"].size(); k++) {
            const json& g = j["games"][k];
            const bool fine = g.is_array() && g.size() == 6 && std::all_of(g.begin(), g.end(), usableNumber);
            if (!fine) throw DataError(kGamesFile, where + ", game " + std::to_string(k + 1) + ": must be six numbers (endX, endY, ring3dX, ring3dY, ring4dX, ring4dY)");
            set.games.push_back({g[0].get<double>(), g[1].get<double>(), g[2].get<double>(), g[3].get<double>(), g[4].get<double>(), g[5].get<double>()});
        }
        sets.push_back(std::move(set));
    }
    return sets;
}

// Distance from a point to the edge of an outline
double edgeDistance(const std::vector<Point>& pts, double x, double y) {
    double best = 1e18;
    for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        const double a = pts[j].x, b = pts[j].y, dx = pts[i].x - a, dy = pts[i].y - b;
        const double len = dx * dx + dy * dy;
        const double t = std::clamp(((x - a) * dx + (y - b) * dy) / (len > 0 ? len : 1.0), 0.0, 1.0);
        best = std::min(best, std::hypot(x - a - t * dx, y - b - t * dy));
    }
    return best;
}

struct Reach { int index; bool inside; double area; double distance; };
// How every location with known ground relates to a point
std::vector<Reach> reaches(const MapInfo& map, double x, double y) {
    std::vector<Reach> out;
    for (size_t i = 0; i < map.pois.size(); i++) {
        const Poi& p = map.pois[i];
        if (p.isPlaceholder()) continue;                          // coordinates not known yet
        if (p.outline.size() >= 3) {
            const bool in = insidePolygon(p.outline, x, y);
            out.push_back({int(i), in, p.area(), in ? 0.0 : edgeDistance(p.outline, x, y)});
        } else {
            const double d = std::hypot(x - p.x, y - p.y);
            out.push_back({int(i), d <= kBareRadius, kPi * kBareRadius * kBareRadius, std::max(0.0, d - kBareRadius)});
        }
    }
    return out;
}

// Which of the three files a piece of JSON is: 0 maps, 1 statistics, 2 games, -1 none of them
int kindOf(const std::string& textToCheck, const std::string& fileName) {
    json root;
    try { root = json::parse(textToCheck, nullptr, true, true); } catch (const json::exception&) { root = nullptr; }
    if (root.is_array() && !root.empty() && root[0].is_object()) {
        const json& first = root[0];
        if (first.contains("pois") || first.contains("name")) return 0;
        if (first.contains("probability") || first.contains("poi")) return 1;
        if (first.contains("games")) return 2;
    }
    if (root.is_null() || (root.is_array() && root.empty()))     // an empty list, or text that does not parse: go by the name
        for (size_t i = 0; i < kDataFiles.size(); i++) if (fileName == kDataFiles[i]) return int(i);
    return -1;
}

} // namespace

// ---- Records

double Poi::area() const {
    double sum = 0;
    for (size_t i = 0; i < outline.size(); i++) {
        const Point& p = outline[i];
        const Point& q = outline[(i + 1) % outline.size()];
        sum += (p.x * q.y - q.x * p.y) / 2;
    }
    return std::abs(sum);
}

int MapInfo::poiIndex(const std::string& poiName) const {
    for (size_t i = 0; i < pois.size(); i++) if (pois[i].name == poiName) return int(i);
    return -1;
}
const RingAccuracy* MapInfo::accuracyFor(int ring) const {
    for (const RingAccuracy& a : accuracy) if (a.ring == ring) return &a;
    return nullptr;
}

int DataSet::mapIndex(const std::string& name) const {
    for (size_t i = 0; i < maps.size(); i++) if (maps[i].name == name) return int(i);
    return -1;
}
const ZoneStat* DataSet::stat(const std::string& map, int ring, const std::string& poi) const {
    for (const ZoneStat& s : stats) if (s.ring == ring && s.map == map && s.poi == poi) return &s;
    return nullptr;
}
const GameSet* DataSet::gamesFor(const std::string& map) const {
    for (const GameSet& g : games) if (g.map == map) return &g;
    return nullptr;
}

DataError::DataError(std::string file, const std::string& message)
    : std::runtime_error(file.empty() ? message : file + ": " + message), file_(std::move(file)) {}

DataSet parseDataSet(const std::string& mapsJson, const std::string& zoneStatsJson, const std::string& recordedGamesJson) {
    DataSet d;
    d.maps = readMaps(parseText(mapsJson, kMapsFile));
    d.stats = readStats(parseText(zoneStatsJson, kStatsFile), d.maps);
    const bool blank = std::all_of(recordedGamesJson.begin(), recordedGamesJson.end(), [](unsigned char c) { return std::isspace(c); });
    if (!blank) d.games = readGames(parseText(recordedGamesJson, kGamesFile), d.maps);
    return d;
}

ImportedData importData(const std::vector<DataFile>& picked, const std::array<std::string, 3>& inUse) {
    ImportedData out;
    std::array<std::string, 3> from;                             // the picked file of each kind
    for (const DataFile& file : picked) {
        const int kind = kindOf(file.text, file.name);
        if (kind < 0) {
            parseText(file.text, file.name.c_str());             // a slip of the pen, or a file of another sort?
            throw DataError(file.name, "not a Ring_PredictV2 data file. Expected a list of maps, zone statistics or recorded games");
        }
        const size_t k = size_t(kind);
        if (out.isNew[k]) throw DataError({}, from[k] + " and " + file.name + " hold the same kind of data. Import one of them");
        out.isNew[k] = true;
        out.texts[k] = file.text;
        from[k] = file.name;
    }
    for (size_t i = 0; i < 3; i++) if (!out.isNew[i]) out.texts[i] = inUse[i];
    try {
        parseDataSet(out.texts[0], out.texts[1], out.texts[2]);
    } catch (const DataError& e) {
        for (size_t i = 0; i < 3; i++)                           // name the file the user picked, when the trouble is in one of those
            if (out.isNew[i] && e.file() == kDataFiles[i]) throw DataError(from[i], std::string(e.what()).substr(e.file().size() + 2));
        throw;
    }
    return out;
}

bool insidePolygon(const std::vector<Point>& pts, double x, double y) {
    bool hit = false;
    for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        const double a = pts[i].x, b = pts[i].y, p = pts[j].x, q = pts[j].y;
        if ((b > y) != (q > y) && x < (p - a) * (y - b) / (q - b) + a) hit = !hit;
    }
    return hit;
}

int assignPoi(const MapInfo& map, double x, double y) {
    int best = -1;
    double bestArea = 1e300, bestDistance = 1e300;
    bool anyInside = false;
    for (const Reach& r : reaches(map, x, y)) {
        if (r.inside) {
            if (!anyInside || r.area < bestArea) { best = r.index; bestArea = r.area; }
            anyInside = true;
        } else if (!anyInside && r.distance < bestDistance) {
            best = r.index; bestDistance = r.distance;
        }
    }
    return best;
}

std::string placeName(const MapInfo& map, double x, double y) {
    std::vector<Reach> all = reaches(map, x, y);
    if (all.empty()) return {};
    const Reach* here = nullptr;
    for (const Reach& r : all) if (r.inside && (!here || r.area < here->area)) here = &r;
    if (here) return map.pois[here->index].name;
    std::sort(all.begin(), all.end(), [](const Reach& a, const Reach& b) { return a.distance < b.distance; });
    const std::string& first = map.pois[all[0].index].name;
    if (all.size() < 2 || all[1].distance > all[0].distance * 2 + 60) return "Beside " + first;
    return "Between " + first + " and " + map.pois[all[1].index].name;
}

} // namespace rp
