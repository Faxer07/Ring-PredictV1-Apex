// The data layer: the shipped JSON files, the schema from the build specification, and what happens to bad files.
#include <QtTest>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <functional>

#include <nlohmann/json.hpp>

#include "DataModels.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace rp;

static std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}
static std::string shipped(const char* name) { return readFile(QStringLiteral(RP_DATA_DIR "/") + name); }
static DataSet shippedData() { return parseDataSet(shipped("maps.json"), shipped("zoneStats.json"), shipped("recordedGames.json")); }
static void writeFile(const QString& path, const std::string& text) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text.data(), qint64(text.size()));
}

// The smallest files the specification allows
static const char* kMaps = R"([{"name": "TEST MAP", "pois": [{"name": "Alpha", "x": 123.4, "y": 567.8}, {"name": "Beta", "x": 0, "y": 0}]}])";
static const char* kStats = R"([{"map": "TEST MAP", "ring": 2, "poi": "Alpha", "probability": 0.12, "sampleSize": 4022},
                               {"map": "TEST MAP", "ring": 2, "poi": "Beta", "probability": 0.00, "sampleSize": 0}])";

// Runs the parser and gives back the error it raised, or an empty one
static DataError errorOf(const std::string& maps, const std::string& stats, const std::string& games = "") {
    try { parseDataSet(maps, stats, games); }
    catch (const DataError& e) { return e; }
    catch (const std::exception& e) { return DataError("not a DataError", e.what()); }     // the app does not catch these: it would close
    return DataError("", "");
}
static QString mapWith(const QString& fields) { return QStringLiteral("[{\"name\": \"M\", %1, \"pois\": []}]").arg(fields); }

class TestDataModels : public QObject {
    Q_OBJECT
private slots:
    void shippedMapsAreTheFiveFromTheSpecInOrder() {
        const DataSet d = shippedData();
        QCOMPARE(d.maps.size(), size_t(5));
        const char* names[] = {"E-DISTRICT", "OLYMPUS", "BROKEN MOON", "STORM POINT", "WORLD'S EDGE"};
        for (int i = 0; i < 5; i++) QCOMPARE(QString::fromStdString(d.maps[i].name), QString(names[i]));
    }
    void shippedEDistrictHasItsLocations() {
        const DataSet d = shippedData();
        const MapInfo& m = d.maps[0];
        QCOMPARE(m.pois.size(), size_t(20));
        for (const char* poi : {"Resort", "The Lotus", "Electro Dam", "Boardwalk", "City Hall", "Energy Bank"})
            QVERIFY2(m.poiIndex(poi) >= 0, poi);
        const Poi& resort = m.pois[m.poiIndex("Resort")];
        QCOMPARE(resort.x, 438.5);
        QCOMPARE(resort.y, 442.8);
        QVERIFY(resort.outline.size() >= 3);
        QVERIFY(!m.geometryPlaceholder);
        QCOMPARE(m.ringRadii[1], 330.2);          // Ring 2 on E-District: 13,000 game units
        QCOMPARE(m.sizeMeters, 2192.274);
    }
    void shippedStatsSumToOneForEveryMapAndRing() {
        const DataSet d = shippedData();
        for (const MapInfo& m : d.maps) for (int ring : {2, 3, 4}) {
            double sum = 0;
            for (const Poi& p : m.pois) {
                const ZoneStat* s = d.stat(m.name, ring, p.name);
                QVERIFY2(s, qPrintable(QString::fromStdString(m.name + " / " + p.name)));
                sum += s->probability;
            }
            QVERIFY2(std::abs(sum - 1.0) < 0.001, qPrintable(QString::fromStdString(m.name) + QString(" ring %1 sums to %2").arg(ring).arg(sum)));
        }
        QCOMPARE(d.stat("E-DISTRICT", 2, "Resort")->sampleSize, 4022);
    }
    void shippedGamesCoverEveryMap() {
        const DataSet d = shippedData();
        const size_t counts[] = {4022, 938, 819, 3837, 1127};
        for (int i = 0; i < 5; i++) {
            const GameSet* g = d.gamesFor(d.maps[i].name);
            QVERIFY(g);
            QCOMPARE(g->games.size(), counts[i]);
        }
    }

    void minimalSchemaFromTheSpecLoads() {
        const DataSet d = parseDataSet(kMaps, kStats, "");
        QCOMPARE(d.maps.size(), size_t(1));
        QCOMPARE(d.maps[0].pois[0].x, 123.4);
        QCOMPARE(d.maps[0].pois[0].y, 567.8);
        QCOMPARE(d.stat("TEST MAP", 2, "Alpha")->probability, 0.12);
        QCOMPARE(d.stat("TEST MAP", 2, "Alpha")->sampleSize, 4022);
        QVERIFY(d.gamesFor("TEST MAP") == nullptr);
    }
    void everyShippedMapNamesItsPicturesAndTheFilesExist() {
        const DataSet d = shippedData();
        for (const MapInfo& m : d.maps) {
            QVERIFY2(QFile::exists(QStringLiteral(RP_IMAGES_DIR "/") + QString::fromStdString(m.image)), m.image.c_str());
            QVERIFY2(m.matchImage != m.image, m.name.c_str());   // the picture screenshots are compared with is its own file
            QVERIFY2(QFile::exists(QStringLiteral(RP_IMAGES_DIR "/") + QString::fromStdString(m.matchImage)), m.matchImage.c_str());
            for (const std::string& other : m.otherMatchImages)
                QVERIFY2(QFile::exists(QStringLiteral(RP_IMAGES_DIR "/") + QString::fromStdString(other)), other.c_str());
        }
    }
    // The game redraws its maps between seasons. World's Edge has changed since V1's picture of it was made.
    void aMapCanNameMorePicturesToCompareScreenshotsWith() {
        const DataSet d = parseDataSet(R"([{"name": "A", "matchImage": "a.png", "otherMatchImages": ["a2.png", "a3.webp"], "pois": []}, {"name": "B", "pois": []}])", "[]", "");
        QCOMPARE(d.maps[0].otherMatchImages, (std::vector<std::string>{"a2.png", "a3.webp"}));
        QVERIFY(d.maps[1].otherMatchImages.empty());
        const DataSet mine = shippedData();
        QCOMPARE(mine.maps[4].name, std::string("WORLD'S EDGE"));
        QCOMPARE(mine.maps[4].otherMatchImages, (std::vector<std::string>{"match-worlds-edge-2.webp"}));
    }
    void withoutAMatchPictureScreenshotsAreComparedWithTheMapPicture() {
        const DataSet d = parseDataSet(R"([{"name": "A", "image": "a.png", "pois": []}, {"name": "B", "pois": []}])", "[]", "");
        QCOMPARE(d.maps[0].matchImage, std::string("a.png"));
        QCOMPARE(d.maps[1].matchImage, std::string());
    }
    void mapWithoutMetadataGetsMarkedPlaceholderGeometry() {
        const DataSet d = parseDataSet(kMaps, kStats, "");
        const MapInfo& m = d.maps[0];
        QVERIFY(m.geometryPlaceholder);
        QVERIFY(m.sizeMeters > 0);
        for (int i = 0; i < 4; i++) QVERIFY(m.ringRadii[i] > m.ringRadii[i + 1]);
        QVERIFY(m.pullOuter > m.pullInner);
    }
    void placeholdersAreRecognised() {
        const DataSet d = parseDataSet(kMaps, kStats, "");
        QVERIFY(!d.maps[0].pois[0].isPlaceholder());
        QVERIFY(d.maps[0].pois[1].isPlaceholder());                    // x 0, y 0
        QVERIFY(!d.stat("TEST MAP", 2, "Alpha")->isPlaceholder());
        QVERIFY(d.stat("TEST MAP", 2, "Beta")->isPlaceholder());       // probability 0.00, sampleSize 0
        QVERIFY(d.stat("TEST MAP", 3, "Alpha") == nullptr);            // no row at all
    }
    void probabilityMayBeAPercentage() {
        const DataSet d = parseDataSet(kMaps, R"([{"map": "TEST MAP", "ring": 3, "poi": "Alpha", "probability": 12, "sampleSize": 50}])", "");
        QCOMPARE(d.stat("TEST MAP", 3, "Alpha")->probability, 0.12);
    }
    void commentsInTheFilesAreAllowed() {
        const DataSet d = parseDataSet(std::string("// where the POIs are\n") + kMaps, std::string("/* stats */\n") + kStats, "");
        QCOMPARE(d.maps.size(), size_t(1));
    }

    void badFilesAreRejectedWithTheFileAndTheReason_data() {
        QTest::addColumn<QString>("maps");
        QTest::addColumn<QString>("stats");
        QTest::addColumn<QString>("games");
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("mentions");
        const QString m = kMaps, s = kStats;
        QTest::newRow("maps not json") << "[{\"name\": " << s << "" << "maps.json" << "";
        QTest::newRow("maps not a list") << "{\"name\": \"X\"}" << "[]" << "" << "maps.json" << "list";
        QTest::newRow("map without name") << "[{\"pois\": []}]" << "[]" << "" << "maps.json" << "name";
        QTest::newRow("poi without x") << "[{\"name\": \"M\", \"pois\": [{\"name\": \"A\", \"y\": 1}]}]" << "[]" << "" << "maps.json" << "\"x\"";
        QTest::newRow("poi x is text") << "[{\"name\": \"M\", \"pois\": [{\"name\": \"A\", \"x\": \"N/A\", \"y\": 1}]}]" << "[]" << "" << "maps.json" << "\"x\"";
        QTest::newRow("two maps same name") << "[{\"name\": \"M\", \"pois\": []}, {\"name\": \"M\", \"pois\": []}]" << "[]" << "" << "maps.json" << "twice";
        QTest::newRow("two pois same name") << "[{\"name\": \"M\", \"pois\": [{\"name\": \"A\", \"x\": 1, \"y\": 1}, {\"name\": \"A\", \"x\": 2, \"y\": 2}]}]" << "[]" << "" << "maps.json" << "twice";
        QTest::newRow("ring sizes not shrinking") << "[{\"name\": \"M\", \"sizeMeters\": 2000, \"ringRadiiMeters\": [100, 200, 50, 20, 10], \"pois\": []}]" << "[]" << "" << "maps.json" << "ringRadiiMeters";
        QTest::newRow("stats not json") << m << "[{]" << "" << "zoneStats.json" << "";
        QTest::newRow("negative probability") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": -0.1, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "probability";
        QTest::newRow("probability over 100") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 140, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "probability";
        QTest::newRow("unknown map") << m << "[{\"map\": \"TEST MAPP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 0.1, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "TEST MAPP";
        QTest::newRow("unknown poi") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Gamma\", \"probability\": 0.1, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "Gamma";
        QTest::newRow("ring 7") << m << "[{\"map\": \"TEST MAP\", \"ring\": 7, \"poi\": \"Alpha\", \"probability\": 0.1, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "ring";
        QTest::newRow("negative sample") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 0.1, \"sampleSize\": -3}]" << "" << "zoneStats.json" << "sampleSize";
        QTest::newRow("same row twice") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 0.1, \"sampleSize\": 5}, {\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 0.2, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "twice";
        QTest::newRow("game row too short") << m << s << "[{\"map\": \"TEST MAP\", \"games\": [[1, 2, 3, 4, 5]]}]" << "recordedGames.json" << "six";
        QTest::newRow("games for unknown map") << m << s << "[{\"map\": \"NOPE\", \"games\": []}]" << "recordedGames.json" << "NOPE";

        // numbers no computer number can hold, and ones far beyond anything on a map
        QTest::newRow("endless number in maps") << mapWith("\"sizeMeters\": 1e999") << "[]" << "" << "maps.json" << "1e999";
        QTest::newRow("endless number in stats") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 1e999, \"sampleSize\": 5}]" << "" << "zoneStats.json" << "1e999";
        QTest::newRow("endless number in games") << m << s << "[{\"map\": \"TEST MAP\", \"games\": [[1, 2, 3, 4, 5, 1e999]]}]" << "recordedGames.json" << "1e999";
        QTest::newRow("a location on another planet") << "[{\"name\": \"M\", \"pois\": [{\"name\": \"A\", \"x\": 1e300, \"y\": 1}]}]" << "[]" << "" << "maps.json" << "\"x\"";
        QTest::newRow("an outline on another planet") << "[{\"name\": \"M\", \"pois\": [{\"name\": \"A\", \"x\": 1, \"y\": 1, \"outline\": [[0, 0], [1, 0], [0, 1e300]]}]}]" << "[]" << "" << "maps.json" << "outline";
        QTest::newRow("a game on another planet") << m << s << "[{\"map\": \"TEST MAP\", \"games\": [[1e300, 2, 3, 4, 5, 6]]}]" << "recordedGames.json" << "game 1";
        QTest::newRow("more games than were ever played") << m << "[{\"map\": \"TEST MAP\", \"ring\": 2, \"poi\": \"Alpha\", \"probability\": 0.1, \"sampleSize\": 4022000000000}]" << "" << "zoneStats.json" << "sampleSize";
        QTest::newRow("other pictures are not a list") << mapWith("\"otherMatchImages\": \"a2.png\"") << "[]" << "" << "maps.json" << "otherMatchImages";
        QTest::newRow("one of the other pictures has no name") << mapWith("\"otherMatchImages\": [\"a2.png\", \"\"]") << "[]" << "" << "maps.json" << "otherMatchImages";
        QTest::newRow("accuracy for a ring and a half") << mapWith("\"accuracy\": [{\"ring\": 2.7, \"top1\": 0.5, \"top3\": 0.9}]") << "[]" << "" << "maps.json" << "\"ring\" must be 2, 3 or 4";
        QTest::newRow("placeholder mark is not true or false") << mapWith("\"placeholderGeometry\": \"yes\"") << "[]" << "" << "maps.json" << "placeholderGeometry";

        // sizes that cannot be a map's or a ring's in meters: with these the odds took minutes, or all the memory there was
        QTest::newRow("a map 20 km wide") << mapWith("\"sizeMeters\": 21922") << "[]" << "" << "maps.json" << "sizeMeters";
        QTest::newRow("a map 2 m wide") << mapWith("\"sizeMeters\": 2.19") << "[]" << "" << "maps.json" << "sizeMeters";
        QTest::newRow("a view 2 m wide") << mapWith("\"view\": {\"x\": 1000, \"y\": 1000, \"spanMeters\": 2}") << "[]" << "" << "maps.json" << "spanMeters";
        QTest::newRow("ring sizes without their decimal points") << mapWith("\"sizeMeters\": 2192.3, \"ringRadiiMeters\": [6731, 3302, 2032, 1016, 508]") << "[]" << "" << "maps.json" << "Ring 1 is wider than the map";
        QTest::newRow("Ring 1 without its decimal point") << mapWith("\"sizeMeters\": 2192.3, \"ringRadiiMeters\": [6731, 330.2, 203.2, 101.6, 50.8]") << "[]" << "" << "maps.json" << "6731";
        QTest::newRow("another season's rings without their decimal points") << mapWith("\"sizeMeters\": 2192.3, \"otherRingRadiiMeters\": [[6731, 3302, 2032, 1016, 508]]") << "[]" << "" << "maps.json" << "otherRingRadiiMeters";
        QTest::newRow("rings smaller than a player") << mapWith("\"sizeMeters\": 2192.3, \"ringRadiiMeters\": [0.6731, 0.3302, 0.2032, 0.1016, 0.0508]") << "[]" << "" << "maps.json" << "ringRadiiMeters";
    }
    void badFilesAreRejectedWithTheFileAndTheReason() {
        QFETCH(QString, maps); QFETCH(QString, stats); QFETCH(QString, games); QFETCH(QString, file); QFETCH(QString, mentions);
        const DataError e = errorOf(maps.toStdString(), stats.toStdString(), games.toStdString());
        QCOMPARE(QString::fromStdString(e.file()), file);
        QVERIFY2(QString(e.what()).contains(mentions), e.what());
        QVERIFY2(QString(e.what()).startsWith(file), e.what());      // the message itself names the file
    }

    // The app catches DataError and nothing else, so nothing else may come out of the parser, whatever a hand-edited
    // file holds. Every field of the three files in turn is left out and given every kind of wrong value.
    void anyWrongValueInAnyFieldIsTakenOrRefusedNeverACrash() {
        using json = nlohmann::json;
        json maps = json::array({json::parse(shipped("maps.json"), nullptr, true, true)[0]});
        json& map = maps[0];
        map["placeholderGeometry"] = false;                                  // the fields the shipped file leaves out
        map["note"] = "a note";
        map["background"] = "#101010";
        map["otherRingRadiiMeters"] = json::array({map["ringRadiiMeters"]});
        map["otherMatchImages"] = json::array({"another.png", "a third.png"});
        map["pois"] = json::array({map["pois"][0], map["pois"][1]});
        const json row = {{"map", map["name"]}, {"ring", 2}, {"poi", map["pois"][0]["name"]}, {"probability", .5}, {"sampleSize", 10}};
        json stats = json::array({row});
        json games = json::array({{{"map", map["name"]}, {"games", json::array({json::array({1000, 1000, 10, 20, 5, 5})})}}});

        int taken = 0, refused = 0;
        QStringList escaped;
        const auto check = [&](const std::string& what) {
            const DataError e = errorOf(maps.dump(), stats.dump(), games.dump());
            if (e.file().empty()) taken++;
            else if (e.file() == "not a DataError") escaped << QString::fromStdString(what + ": " + e.what());
            else refused++;
        };
        check("the files as they are");
        QCOMPARE(taken, 1);

        const std::vector<json> wrong{nullptr, true, "text", "", -1, 0, 1.5, 1e300, -1e300, 18446744073709551615ull, json::array(), json::array({1}), json::object(), json::object({{"x", 1}})};
        const std::function<void(json&, const std::string&)> walk = [&](json& at, const std::string& path) {
            const json keep = at;
            for (const json& w : wrong) { at = w; check(path + " = " + w.dump()); }
            at = keep;
            if (at.is_object()) {
                for (const auto& [key, value] : keep.items()) {
                    at.erase(key);
                    check(path + " without " + key);
                    at[key] = value;
                    walk(at[key], path + "." + key);
                }
            } else if (at.is_array()) {
                for (size_t i = 0; i < std::min<size_t>(at.size(), 2); i++) walk(at[i], path + "[" + std::to_string(i) + "]");
            }
        };
        walk(maps, "maps");
        walk(stats, "stats");
        walk(games, "games");
        QVERIFY2(escaped.isEmpty(), qPrintable(QStringLiteral("%1 escaped, such as %2").arg(escaped.size()).arg(escaped.value(0))));
        QVERIFY(taken > 100 && refused > 500);                               // both ends of it were really tried
    }

    // ---- Which location a point belongs to, and how it is described
    void pointsAreAssignedToTheOutlineThatHoldsThemElseTheNearest() {
        const DataSet d = shippedData();
        const MapInfo& m = d.maps[0];
        QCOMPARE(assignPoi(m, 438.5, 442.8), m.poiIndex("Resort"));
        QCOMPARE(assignPoi(m, 5.0, 5.0), m.poiIndex("Resort"));           // off in the corner: Resort is the nearest outline
    }
    void placesAreNamedTheWayV1NamedThem() {
        const std::string maps = R"([{"name": "M", "pois": [
            {"name": "A", "x": 50, "y": 50, "outline": [[0, 0], [100, 0], [100, 100], [0, 100]]},
            {"name": "B", "x": 1050, "y": 50, "outline": [[1000, 0], [1100, 0], [1100, 100], [1000, 100]]}]}])";
        const DataSet d = parseDataSet(maps, "[]", "");
        const MapInfo& m = d.maps[0];
        QCOMPARE(QString::fromStdString(placeName(m, 50, 50)), QString("A"));
        QCOMPARE(QString::fromStdString(placeName(m, 150, 50)), QString("Beside A"));              // 50 m from A, 850 m from B
        QCOMPARE(QString::fromStdString(placeName(m, 550, 50)), QString("Between A and B"));       // 450 m from each
    }
    void aLocationWithoutAnOutlineStillGetsPoints() {
        const DataSet d = parseDataSet(kMaps, kStats, "");
        QCOMPARE(assignPoi(d.maps[0], 130, 560), 0);
        QCOMPARE(QString::fromStdString(placeName(d.maps[0], 123.4, 567.8)), QString("Alpha"));
    }

    // ---- DataStore: the files on disk
    void theDataFolderIsTheFirstOneThatCanReallyBeWrittenTo() {
        // Beside the program when that works; under C:\Program Files it does not, and asking the folder whether
        // it is writable is not answered truthfully there. So the folders are tried.
        QTemporaryDir dir;
        writeFile(dir.filePath("taken"), "a file, not a folder");
        const QString blocked = dir.filePath("taken/data");          // cannot be made: its parent is a file
        const QString fine = dir.filePath("mine/data");
        const QString other = dir.filePath("other/data");
        QCOMPARE(DataStore::firstWritable({blocked, fine, other}), fine);
        QVERIFY(QDir(fine).exists());
        QVERIFY(QDir(fine).entryList(QDir::Files | QDir::Hidden).isEmpty());     // trying it left nothing behind
        QVERIFY(!QDir(other).exists());                                          // and stopped at the first that works
        QCOMPARE(DataStore::firstWritable({fine, other}), fine);
        QCOMPARE(DataStore::firstWritable({blocked}), blocked);      // none works: the last one, and loading says why
    }

    void aNoteOnHowToEditTheFilesIsPutBesideThem() {
        QTemporaryDir dir;
        DataStore store(dir.filePath("data"));
        QVERIFY(store.load());
        const QString path = dir.filePath("data/README.md");
        const QString note = QString::fromStdString(readFile(path));
        for (const char* word : {"maps.json", "zoneStats.json", "probability", "sampleSize", "Placeholder"}) QVERIFY2(note.contains(word), word);
        writeFile(path, "my own notes");                             // a note the user wrote over is left alone
        QVERIFY(store.load());
        QCOMPARE(QString::fromStdString(readFile(path)), QString("my own notes"));
        QVERIFY(store.resetToDefaults());                            // the data goes back; the note is not data
        QCOMPARE(QString::fromStdString(readFile(path)), QString("my own notes"));
    }

    void storeWritesTheDefaultsIntoAnEmptyFolder() {
        QTemporaryDir dir;
        DataStore store(dir.filePath("data"));
        QVERIFY2(store.load(), qPrintable(store.lastError()));
        QCOMPARE(store.data()->maps.size(), size_t(5));
        for (const char* f : {"maps.json", "zoneStats.json", "recordedGames.json"}) QVERIFY(QFile::exists(dir.filePath(QString("data/") + f)));
    }
    void editingAFileChangesWhatTheAppKnows() {
        QTemporaryDir dir;
        DataStore store(dir.path());
        QVERIFY(store.load());
        writeFile(dir.filePath("maps.json"), kMaps);
        writeFile(dir.filePath("zoneStats.json"), kStats);
        QFile::remove(dir.filePath("recordedGames.json"));
        writeFile(dir.filePath("recordedGames.json"), "[]");
        QVERIFY2(store.load(), qPrintable(store.lastError()));
        QCOMPARE(store.data()->maps.size(), size_t(1));
        QCOMPARE(QString::fromStdString(store.data()->maps[0].pois[0].name), QString("Alpha"));
    }
    void aBrokenEditKeepsTheLastGoodData() {
        QTemporaryDir dir;
        DataStore store(dir.path());
        QVERIFY(store.load());
        QSignalSpy failed(&store, &DataStore::loadFailed);
        writeFile(dir.filePath("zoneStats.json"), "[{ this is not json");
        QVERIFY(!store.load());
        QCOMPARE(store.data()->maps.size(), size_t(5));                    // still the data from before
        QVERIFY(store.data()->stat("E-DISTRICT", 2, "Resort") != nullptr);
        QVERIFY2(store.lastError().contains("zoneStats.json"), qPrintable(store.lastError()));
        QCOMPARE(failed.count(), 1);
    }
    void aFileThatReadsAgainIsAnnouncedEvenWhenTheDataIsWhatItWas() {
        QTemporaryDir dir;
        DataStore store(dir.path());
        QVERIFY(store.load());
        const std::string good = readFile(dir.filePath("zoneStats.json"));
        writeFile(dir.filePath("zoneStats.json"), "[{ this is not json");
        QVERIFY(!store.load());
        QSignalSpy changed(&store, &DataStore::dataChanged);
        QSignalSpy loaded(&store, &DataStore::loaded);
        writeFile(dir.filePath("zoneStats.json"), good);                   // the edit is taken back
        QVERIFY(store.load());
        QCOMPARE(changed.count(), 0);                                      // the same data as before the slip
        QCOMPARE(loaded.count(), 1);                                       // but whoever showed the error can take it down
        QVERIFY(store.lastError().isEmpty());
    }
    void aBrokenFileOnFirstLoadFallsBackToTheDefaults() {
        QTemporaryDir dir;
        writeFile(dir.filePath("maps.json"), "nonsense");
        DataStore store(dir.path());
        QVERIFY(!store.load());
        QCOMPARE(store.data()->maps.size(), size_t(5));
        QVERIFY(store.lastError().contains("maps.json"));
        QCOMPARE(readFile(dir.filePath("maps.json")), std::string("nonsense"));   // the user's file is left alone
    }
    void aFileWithAnImpossibleNumberIsReportedLikeAnyOther() {
        QTemporaryDir dir;
        writeFile(dir.filePath("zoneStats.json"), R"([{"map": "E-DISTRICT", "ring": 2, "poi": "Resort", "probability": 1e999, "sampleSize": 10}])");
        DataStore store(dir.path());
        QVERIFY(!store.load());                                              // at the app's start
        QCOMPARE(store.data()->maps.size(), size_t(5));
        QVERIFY2(store.lastError().startsWith("zoneStats.json"), qPrintable(store.lastError()));
        QVERIFY(!store.importFiles({dir.filePath("zoneStats.json")}));       // and when it is imported
        QVERIFY2(store.lastError().startsWith("zoneStats.json"), qPrintable(store.lastError()));
    }
    void importReplacesTheNamedFilesAfterChecking() {
        QTemporaryDir dir, from;
        DataStore store(dir.path());
        QVERIFY(store.load());
        // new statistics for an existing map, saved under a name of the user's choosing
        writeFile(from.filePath("my-numbers.json"), R"([{"map": "OLYMPUS", "ring": 2, "poi": "Rift", "probability": 0.5, "sampleSize": 10}])");
        QSignalSpy changed(&store, &DataStore::dataChanged);
        QVERIFY2(store.importFiles({from.filePath("my-numbers.json")}), qPrintable(store.lastError()));
        QCOMPARE(store.data()->stat("OLYMPUS", 2, "Rift")->probability, 0.5);
        QVERIFY(store.data()->stat("E-DISTRICT", 2, "Resort") == nullptr);   // the file was replaced, not merged
        QCOMPARE(changed.count(), 1);
    }
    void importOfABadFileChangesNothing() {
        QTemporaryDir dir, from;
        DataStore store(dir.path());
        QVERIFY(store.load());
        const std::string before = readFile(dir.filePath("zoneStats.json"));
        writeFile(from.filePath("zoneStats.json"), R"([{"map": "ATLANTIS", "ring": 2, "poi": "Rift", "probability": 0.5, "sampleSize": 10}])");
        QVERIFY(!store.importFiles({from.filePath("zoneStats.json")}));
        QVERIFY(store.lastError().contains("ATLANTIS"));
        QCOMPARE(readFile(dir.filePath("zoneStats.json")), before);
        QVERIFY(store.data()->stat("E-DISTRICT", 2, "Resort") != nullptr);
        writeFile(from.filePath("notes.json"), R"({"hello": "world"})");
        QVERIFY(!store.importFiles({from.filePath("notes.json")}));
        QVERIFY2(store.lastError().contains("notes.json"), qPrintable(store.lastError()));
    }
    // A slip of the pen in a file with a name of its own: the reason is the slip, not that the file is a stranger
    void aBrokenFileUnderAnotherNameIsCalledBroken() {
        QTemporaryDir dir, from;
        DataStore store(dir.path());
        QVERIFY(store.load());
        writeFile(from.filePath("my-maps.json"), "[{\"name\": \"KINGS CANYON\",\n \"pois\": [}]");
        QVERIFY(!store.importFiles({from.filePath("my-maps.json")}));
        QVERIFY2(store.lastError().startsWith("my-maps.json: not valid JSON"), qPrintable(store.lastError()));
        QVERIFY2(store.lastError().contains("line 2"), qPrintable(store.lastError()));
    }
    // Several files go in together or not at all, so that "Nothing was imported" is true. Here a folder has the name of
    // the second one.
    void anImportThatFailsHalfwayLeavesEveryFileAsItWas() {
        QTemporaryDir dir, from;
        DataStore store(dir.path());
        QVERIFY(store.load());
        const std::string maps = readFile(dir.filePath("maps.json")), games = readFile(dir.filePath("recordedGames.json"));
        QVERIFY(QFile::remove(dir.filePath("zoneStats.json")));
        QVERIFY(QDir(dir.path()).mkpath("zoneStats.json/in the way"));
        writeFile(from.filePath("maps.json"), kMaps);
        writeFile(from.filePath("zoneStats.json"), kStats);
        writeFile(from.filePath("recordedGames.json"), "[]");
        QVERIFY(!store.importFiles({from.filePath("maps.json"), from.filePath("zoneStats.json"), from.filePath("recordedGames.json")}));
        QVERIFY2(store.lastError().startsWith("zoneStats.json could not be written"), qPrintable(store.lastError()));
        QVERIFY(readFile(dir.filePath("maps.json")) == maps);
        QVERIFY(readFile(dir.filePath("recordedGames.json")) == games);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 3);         // the two and the note: nothing half written is left behind
    }
    void anExportThatFailsHalfwayLeavesTheFolderAsItWas() {
        QTemporaryDir dir, to;
        DataStore store(dir.path());
        QVERIFY(store.load());
        writeFile(to.filePath("maps.json"), "somebody else's");
        QVERIFY(QDir(to.path()).mkpath("recordedGames.json/in the way"));
        QVERIFY(!store.exportTo(to.path()));
        QVERIFY2(store.lastError().startsWith("recordedGames.json could not be written"), qPrintable(store.lastError()));
        QCOMPARE(readFile(to.filePath("maps.json")), std::string("somebody else's"));
        QCOMPARE(QDir(to.path()).entryList(QDir::Files), QStringList{"maps.json"});
    }
    void aResetThatFailsHalfwayLeavesEveryFileAsItWas() {
        QTemporaryDir dir;
        DataStore store(dir.path());
        QVERIFY(store.load());
        writeFile(dir.filePath("maps.json"), kMaps);
        QVERIFY(QFile::remove(dir.filePath("zoneStats.json")));
        QVERIFY(QDir(dir.path()).mkpath("zoneStats.json/in the way"));
        QVERIFY(!store.resetToDefaults());
        QCOMPARE(readFile(dir.filePath("maps.json")), std::string(kMaps));
    }
#ifdef Q_OS_WIN
    // A program that keeps a file open can stop it from being replaced, which only shows when that is tried
    void aFileHeldOpenElsewhereLeavesTheOthersAsTheyWere() {
        QTemporaryDir dir, from;
        DataStore store(dir.path());
        QVERIFY(store.load());
        const std::string maps = readFile(dir.filePath("maps.json"));
        writeFile(from.filePath("maps.json"), kMaps);
        writeFile(from.filePath("zoneStats.json"), kStats);
        writeFile(from.filePath("recordedGames.json"), "[]");
        const QString stats = QDir::toNativeSeparators(dir.filePath("zoneStats.json"));
        const HANDLE held = CreateFileW(reinterpret_cast<const wchar_t*>(stats.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        const bool imported = store.importFiles({from.filePath("maps.json"), from.filePath("zoneStats.json"), from.filePath("recordedGames.json")});
        CloseHandle(held);
        QVERIFY(!imported);
        QVERIFY2(store.lastError().startsWith("zoneStats.json could not be written"), qPrintable(store.lastError()));
        QVERIFY(readFile(dir.filePath("maps.json")) == maps);
        QVERIFY(store.load());                                               // and the three still fit together
        QCOMPARE(store.data()->maps.size(), size_t(5));
    }
#endif
    void exportCopiesTheThreeFiles() {
        QTemporaryDir dir, to;
        DataStore store(dir.path());
        QVERIFY(store.load());
        QVERIFY2(store.exportTo(to.filePath("backup")), qPrintable(store.lastError()));
        for (const char* f : {"maps.json", "zoneStats.json", "recordedGames.json"})
            QCOMPARE(readFile(to.filePath(QString("backup/") + f)), readFile(dir.filePath(f)));
    }
    void resetPutsTheDefaultsBack() {
        QTemporaryDir dir;
        DataStore store(dir.path());
        QVERIFY(store.load());
        writeFile(dir.filePath("maps.json"), kMaps);
        writeFile(dir.filePath("zoneStats.json"), kStats);
        writeFile(dir.filePath("recordedGames.json"), "[]");
        QVERIFY(store.load());
        QVERIFY2(store.resetToDefaults(), qPrintable(store.lastError()));
        QCOMPARE(store.data()->maps.size(), size_t(5));
        QCOMPARE(readFile(dir.filePath("maps.json")), shipped("maps.json"));
    }
    void anOutsideEditIsNoticedWithoutAsking() {
        QTemporaryDir dir;
        DataStore store(dir.path());
        QVERIFY(store.load());
        store.setWatching(true);
        QSignalSpy changed(&store, &DataStore::dataChanged);
        writeFile(dir.filePath("maps.json"), kMaps);
        writeFile(dir.filePath("zoneStats.json"), kStats);
        writeFile(dir.filePath("recordedGames.json"), "[]");
        QTRY_VERIFY_WITH_TIMEOUT(changed.count() >= 1 && store.data()->maps.size() == 1, 5000);
    }
};

QTEST_GUILESS_MAIN(TestDataModels)
#include "tst_datamodels.moc"
