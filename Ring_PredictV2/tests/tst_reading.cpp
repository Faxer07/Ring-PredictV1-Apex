// What is said about a picture that has been read (Reading.h), and the words it is made of (Words.h). Both the Windows
// program and the phone version show these sentences, so they are pinned here once for both.
#include <QtTest>

#include "Reading.h"
#include "Words.h"

using namespace rp;

namespace {

QString q(const std::string& s) { return QString::fromStdString(s); }

DataSet twoMaps() {
    DataSet data;
    data.maps.resize(2);
    data.maps[0].name = "E-DISTRICT";
    data.maps[0].sizeMeters = 4000;
    data.maps[1].name = "STORM POINT";
    data.maps[1].sizeMeters = 5000;
    return data;
}

Reading reading(Reading::Source source, std::vector<int> rings, double hidden = 0, double score = 3) {
    Reading r;
    r.source = source;
    r.name = "IMG_2041.jpeg";
    r.mapIndex = 1;
    r.strength = .71;
    r.hidden = hidden;
    for (int n : rings) r.rings.push_back({RingKind::Next, n, .5, .25, .1, score});
    return r;
}
const auto Camera = Reading::Source::Camera, File = Reading::Source::File, Screen = Reading::Source::Screen;

} // namespace

class ReadingTest : public QObject {
    Q_OBJECT
    const DataSet data_ = twoMaps();

private slots:
    // ---- A photo taken with the phone
    void aPhotoIsCalledAPhoto() {
        const Reading r = reading(Camera, {2});
        QCOMPARE(q(r.started()), "Reading your photo...");
        QCOMPARE(q(r.title()), "Read off your photo");
        QCOMPARE(q(r.summary(data_)), "Storm Point, Ring 2 read off your photo. Check it, then confirm.");
        QCOMPARE(q(r.noMap()), q("No map detected — open the map and try again."));
        QCOMPARE(q(r.notOpened()), "The camera gave no picture. Try again.");
    }
    void severalRingsAreListed() {
        QCOMPARE(q(reading(Camera, {1, 2, 3}).summary(data_)), "Storm Point, Rings 2 and 3 read off your photo. Check them, then confirm.");
        QCOMPARE(q(reading(File, {2, 3, 4}).summary(data_)), "Storm Point, Rings 2, 3 and 4 read from IMG_2041.jpeg. Check them, then confirm.");
    }
    void lightOnTheScreenIsNamed() {
        QCOMPARE(q(reading(Camera, {2}, .2).summary(data_)), "Storm Point, Ring 2 read off your photo. Light on the screen hides part of the map: check the ring, then confirm.");
        QCOMPARE(q(reading(Camera, {}, .2).summary(data_)), "Storm Point, but no ring found. Light on the screen hides part of the map. Tilt the phone a little and take it again.");
        QCOMPARE(q(reading(Camera, {}, .02).summary(data_)), "Storm Point, but no ring found. Tap the map to place your newest ring.");
    }
    // The Windows program cuts its own window out of a capture
    void aWindowInTheWayIsNamed() {
        QCOMPARE(q(reading(Screen, {2}, .2).summary(data_)), "Storm Point, Ring 2 read off your screen. Ring Predictor's window hid part of the map: check the ring, then confirm.");
        QCOMPARE(q(reading(Screen, {}, .2).summary(data_)), "Storm Point, but no ring found. Move Ring Predictor's window off the map and read it again.");
    }
    void ring1AloneGivesNoOdds() {
        const Reading r = reading(Camera, {1});
        QCOMPARE(r.newestRing(), 0);
        QCOMPARE(q(r.ringNote()), "Ring 1 only");
        QCOMPARE(q(r.summary(data_)), "Storm Point, Ring 1 only. The odds start at Ring 2: read the map again once Ring 2 shows.");
        QVERIFY(r.placed(data_).empty());
        QCOMPARE(q(r.confirmed(data_)), "Confirmed: Storm Point.");
    }

    // ---- Corrections
    void anotherRingMovesAllOfThemAlong() {
        Reading r = reading(Camera, {2, 3});
        r.renumber(4);
        QCOMPARE(r.newestRing(), 4);
        const std::vector<Session::Ring> placed = r.placed(data_);
        QCOMPARE(placed.size(), size_t(2));
        QCOMPARE(placed[0].n, 3);
        QCOMPARE(placed[1].n, 4);
        QCOMPARE(placed[1].x, 2500.);
        QCOMPARE(placed[1].y, 1250.);
        QCOMPARE(q(r.renumbered()), "Taken as Ring 4. Check it, then confirm.");
        QCOMPARE(q(r.confirmed(data_)), "Confirmed: Ring 4 on Storm Point.");
        r.renumber(2);                                           // the older one is a Ring 1 now, and Ring 1 has no odds
        QCOMPARE(r.placed(data_).size(), size_t(1));
        QCOMPARE(r.newestRing(), 2);
    }
    void anotherMap() {
        Reading r = reading(Camera, {2});
        r.askedMap = 0;
        r.mapIndex = -1;
        QCOMPARE(r.map(), 0);
        QCOMPARE(q(r.mapNote(data_)), "No match with E-District");
        QCOMPARE(q(r.readAgain(data_)), "The picture does not match E-District. Pick another map, or tap the map to place your ring.");
        QCOMPARE(q(readingAgainAs(data_, 0)), "Reading it again as E-District...");
        r.mapIndex = 0;
        QCOMPARE(q(r.readAgain(data_)), "Read again as E-District. Check it, then confirm.");
    }

    // ---- How sure it is
    void confidence() {
        QCOMPARE(q(reading(Camera, {2}).mapNote(data_)), "Match 71% (high)");
        QCOMPARE(q(reading(Camera, {2}).ringNote()), "Confidence: high");
        QCOMPARE(q(reading(Camera, {2}, 0, 1.6).ringNote()), "Confidence: medium");
        QCOMPARE(q(reading(Camera, {2}, 0, 1.1).ringNote()), "Confidence: low");
        QCOMPARE(q(reading(Camera, {2}, .2).ringNote()), "Confidence: medium");        // a part of a circle fits more than one ring
        QCOMPARE(q(matchText(.3)), "Match 30% (medium)");
        QCOMPARE(q(matchText(.18)), "Match 18% (low)");
    }

    // ---- Names of files
    void aLongNameLosesItsMiddle() {
        Reading r = reading(File, {2});
        r.name = "Screenshot 2026-12-28 at 21.43.09 (Apex Legends).png";
        QCOMPARE(q(r.title()), q("Read from Screenshot 2026-12-28 at …x Legends).png"));
        r.name = "";
        QCOMPARE(q(r.title()), "Read from the picture");
        // counted in letters, and never cut inside one
        r.name.clear();
        for (int i = 0; i < 60; ++i) r.name += "ä";
        QString shown;
        for (int i = 0; i < 25; ++i) shown += QChar(0xE4);
        shown += QChar(0x2026);
        for (int i = 0; i < 14; ++i) shown += QChar(0xE4);
        QCOMPARE(q(r.title()), "Read from " + shown);
    }

    // ---- Words
    void letters() {
        QCOMPARE(q(words::upper("Straße, café, ŝ, Łódź, αθήνα, путь, đường")), q("STRASSE, CAFÉ, Ŝ, ŁÓDŹ, ΑΘΉΝΑ, ПУТЬ, ĐƯỜNG"));
        QCOMPARE(q(words::lower("CAFÉ, ŁÓDŹ, ΑΘΉΝΑ, ПУТЬ, ĐƯỜNG")), q("café, łódź, αθήνα, путь, đường"));
        QCOMPARE(q(words::capitalized("WORLD'S EDGE")), "World's Edge");
        QCOMPARE(q(words::capitalized("E-DISTRICT")), "E-District");
        QCOMPARE(q(words::upper("\xFF\x41 b")), q("\xFF\x41 B"));           // no UTF-8: left as it is
    }
    void figures() {
        QCOMPARE(q(words::number(4022)), "4,022");
        QCOMPARE(q(words::number(1234567)), "1,234,567");
        QCOMPARE(q(words::number(-1000)), "-1,000");
        QCOMPARE(q(words::percent(.425)), "43%");
        QCOMPARE(q(words::say("%2 of %1, %3%", "a", 7)), "7 of a, %3%");
    }
};

QTEST_GUILESS_MAIN(ReadingTest)
#include "tst_reading.moc"
