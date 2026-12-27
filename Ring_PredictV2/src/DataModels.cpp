#include "DataModels.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <tuple>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <nlohmann/json.hpp>

namespace rp {

using json = nlohmann::json;

namespace {

const char* const kMapsFile = "maps.json";
const char* const kStatsFile = "zoneStats.json";
const char* const kGamesFile = "recordedGames.json";
const char* const kNoteFile = "README.md";           // how to edit the three files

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
std::string plain(double v) { return QString::number(v, 'g', 10).toStdString(); }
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

QString defaultText(const QString& name) {
    QFile f(QStringLiteral(":/defaults/") + name);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
bool readText(const QString& path, std::string& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    out = f.readAll().toStdString();
    return true;
}
bool writeText(const QString& path, const std::string& textToWrite) {
    QSaveFile f(path);                                           // all or nothing, so a half-written file never replaces a good one
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(textToWrite.data(), qint64(textToWrite.size()));
    return f.commit();
}

using NamedText = std::pair<QString, std::string>;
// Several files, or none of them. Each is written out in full beside its place first. Should one then not go in, because
// another program holds the old one open, those before it are put back. Gives back the name of the one that failed.
QString writeTogether(const QDir& folder, const std::vector<NamedText>& files) {
    std::vector<std::unique_ptr<QSaveFile>> drafts;
    for (const auto& [name, content] : files) {
        drafts.push_back(std::make_unique<QSaveFile>(folder.filePath(name)));
        QSaveFile& draft = *drafts.back();
        const qint64 size = qint64(content.size());
        if (!draft.open(QIODevice::WriteOnly) || draft.write(content.data(), size) != size || !draft.flush()) return name;
    }
    std::vector<std::optional<std::string>> before;              // what stood in the places taken so far
    for (size_t i = 0; i < files.size(); i++) {
        std::string old;
        before.push_back(readText(folder.filePath(files[i].first), old) ? std::optional(old) : std::nullopt);
        if (drafts[i]->commit()) continue;
        for (size_t k = 0; k < i; k++) {
            const QString place = folder.filePath(files[k].first);
            if (before[k]) writeText(place, *before[k]); else QFile::remove(place);
        }
        return files[i].first;
    }
    return {};
}

// Which of the three files a piece of JSON is: 0 maps, 1 statistics, 2 games, -1 none of them
int kindOf(const std::string& textToCheck, const QString& fileName) {
    json root;
    try { root = json::parse(textToCheck, nullptr, true, true); } catch (const json::exception&) { root = nullptr; }
    if (root.is_array() && !root.empty() && root[0].is_object()) {
        const json& first = root[0];
        if (first.contains("pois") || first.contains("name")) return 0;
        if (first.contains("probability") || first.contains("poi")) return 1;
        if (first.contains("games")) return 2;
    }
    const QStringList names = DataStore::fileNames();            // an empty list, or text that does not parse: go by the name
    if (root.is_null() || (root.is_array() && root.empty())) return int(names.indexOf(fileName));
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

// ---- DataStore

DataStore::DataStore(const QString& dataDir, QObject* parent) : QObject(parent), dir_(dataDir) {
    settle_.setSingleShot(true);
    settle_.setInterval(250);                                    // editors save in several steps; wait for them to finish
    connect(&settle_, &QTimer::timeout, this, [this] { load(); rewatch(); });
    connect(&watcher_, &QFileSystemWatcher::fileChanged, this, [this] { settle_.start(); });
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this] { settle_.start(); });
}

QStringList DataStore::fileNames() { return {kMapsFile, kStatsFile, kGamesFile}; }

// Tried, not asked: under C:\Program Files a folder says it is writable and then refuses the file
QString DataStore::firstWritable(const QStringList& folders) {
    for (const QString& folder : folders) {
        if (!QDir().mkpath(folder)) continue;
        QTemporaryFile probe(QDir(folder).filePath(QStringLiteral("write-test-XXXXXX")));
        if (probe.open()) return folder;           // the probe file is removed again as it goes out of scope
    }
    return folders.isEmpty() ? QString() : folders.last();
}

QString DataStore::defaultDataDir() {
    return firstWritable({QDir(QCoreApplication::applicationDirPath()).filePath("data"),
                          QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("data")});
}

QString DataStore::path(const QString& name) const { return QDir(dir_).filePath(name); }

bool DataStore::fail(const QString& message) {
    error_ = message;
    return false;
}

bool DataStore::load() {
    QDir().mkpath(dir_);
    std::string texts[3];
    QString problem;
    const QStringList names = fileNames();
    // how to edit the files, beside the files; one the user changed is left alone
    if (!QFile::exists(path(kNoteFile))) writeText(path(kNoteFile), defaultText(kNoteFile).toStdString());
    for (int i = 0; i < 3; i++) {
        if (!QFile::exists(path(names[i]))) writeText(path(names[i]), defaultText(names[i]).toStdString());
        if (!readText(path(names[i]), texts[i])) {
            if (i < 2) problem = QStringLiteral("%1: the file could not be read from %2").arg(names[i], dir_);
            texts[i].clear();                                    // the recorded games are optional
        }
    }
    std::shared_ptr<const DataSet> fresh;
    if (problem.isEmpty()) {
        try { fresh = std::make_shared<const DataSet>(parseDataSet(texts[0], texts[1], texts[2])); }
        catch (const DataError& e) { problem = QString::fromStdString(e.what()); }
    }
    if (!fresh) {
        if (!data_) {                                            // nothing good was ever loaded: start from the built-in files
            data_ = std::make_shared<const DataSet>(parseDataSet(defaultText(names[0]).toStdString(), defaultText(names[1]).toStdString(), defaultText(names[2]).toStdString()));
            emit dataChanged();
        }
        fail(problem);
        emit loadFailed(problem);
        return false;
    }
    error_.clear();
    const bool same = data_ && *data_ == *fresh;
    data_ = fresh;
    if (!same) emit dataChanged();
    emit loaded();
    return true;
}

bool DataStore::put(const std::vector<std::pair<QString, std::string>>& files, const QString& folder) {
    QDir().mkpath(folder);
    const QString failed = writeTogether(QDir(folder), files);
    return failed.isEmpty() || fail(QStringLiteral("%1 could not be written to %2").arg(failed, folder));
}

bool DataStore::importFiles(const QStringList& files) {
    const QStringList names = fileNames();
    std::string texts[3];
    QString from[3];
    for (const QString& file : files) {
        const QString shortName = QFileInfo(file).fileName();
        std::string content;
        if (!readText(file, content)) return fail(QStringLiteral("%1: the file could not be read").arg(shortName));
        const int kind = kindOf(content, shortName);
        if (kind < 0) {
            try { parseText(content, qUtf8Printable(shortName)); }          // a slip of the pen, or a file of another sort?
            catch (const DataError& e) { return fail(QString::fromStdString(e.what())); }
            return fail(QStringLiteral("%1: not a Ring_PredictV2 data file. Expected a list of maps, zone statistics or recorded games.").arg(shortName));
        }
        if (!from[kind].isEmpty()) return fail(QStringLiteral("%1 and %2 hold the same kind of data. Import one of them.").arg(from[kind], shortName));
        texts[kind] = content;
        from[kind] = shortName;
    }
    for (int i = 0; i < 3; i++) if (from[i].isEmpty() && !readText(path(names[i]), texts[i])) texts[i] = defaultText(names[i]).toStdString();
    try {
        parseDataSet(texts[0], texts[1], texts[2]);
    } catch (const DataError& e) {
        // name the file the user picked, when the trouble is in one of those
        const int kind = int(names.indexOf(QString::fromStdString(e.file())));
        QString message = QString::fromStdString(e.what());
        if (kind >= 0 && !from[kind].isEmpty() && from[kind] != names[kind]) message = from[kind] + message.mid(names[kind].size());
        return fail(message);
    }
    std::vector<NamedText> chosen;
    for (int i = 0; i < 3; i++) if (!from[i].isEmpty()) chosen.push_back({names[i], texts[i]});
    if (!put(chosen, dir_)) return false;
    const bool ok = load();
    rewatch();
    return ok;
}

bool DataStore::exportTo(const QString& folder) {
    if (!QDir().mkpath(folder)) return fail(QStringLiteral("The folder %1 could not be created").arg(folder));
    std::vector<NamedText> files;
    for (const QString& name : fileNames()) {
        std::string content;
        if (!readText(path(name), content)) content = defaultText(name).toStdString();
        files.push_back({name, content});
    }
    if (!put(files, folder)) return false;
    error_.clear();
    return true;
}

bool DataStore::resetToDefaults() {
    std::vector<NamedText> files;
    for (const QString& name : fileNames()) files.push_back({name, defaultText(name).toStdString()});
    if (!put(files, dir_)) return false;
    const bool ok = load();
    rewatch();
    return ok;
}

void DataStore::setWatching(bool on) {
    watching_ = on;
    rewatch();
}

// Editors often replace a file instead of changing it, which drops it from the watch list: add it back
void DataStore::rewatch() {
    if (!watcher_.files().isEmpty()) watcher_.removePaths(watcher_.files());
    if (!watcher_.directories().isEmpty()) watcher_.removePaths(watcher_.directories());
    if (!watching_) return;
    watcher_.addPath(dir_);
    for (const QString& name : fileNames()) if (QFile::exists(path(name))) watcher_.addPath(path(name));
}

} // namespace rp
