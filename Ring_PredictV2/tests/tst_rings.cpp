// The rings on the game's map, at every moment of a match: before the storm, while it closes, when it has closed, and
// with the ring a scan has revealed. Nothing that only looks like a ring may be taken for one. The screens are painted
// the way the game draws them (tests/GameScreen.h).
#include <QtTest>

#include "MapKit.h"

using namespace rp;
using gamescreen::Scene;
using mapkit::listed;
using mapkit::withHole;

class TestRings : public QObject {
    Q_OBJECT

    std::unique_ptr<mapkit::Kit> kit_;

    struct Want { RingKind kind; int n; double u, v; };
    static const DetectedRing* ringNumber(const Detection& d, int n) {
        for (const DetectedRing& r : d.rings) if (r.n == n) return &r;
        return nullptr;
    }
    // Exactly these rings were read, with their middles within `within` meters of where they were painted
    void checkRings(const Detection& d, int map, const std::vector<Want>& want, double within = 15) {
        QCOMPARE(d.mapIndex, map);
        QVERIFY2(d.rings.size() == want.size(), qPrintable(listed(d)));
        for (size_t i = 0; i < want.size(); i++) {
            const DetectedRing& r = d.rings[i];
            QVERIFY2(r.n == want[i].n && r.kind == want[i].kind, qPrintable(listed(d)));
            const double off = kit_->meters(map, r.u - want[i].u, r.v - want[i].v);
            QVERIFY2(off < within, qPrintable(QString("Ring %1 is %2 m off").arg(r.n).arg(off, 0, 'f', 1)));
        }
    }

private slots:
    void initTestCase() { kit_ = std::make_unique<mapkit::Kit>(); }

    // ---- The match, moment by moment. `storm`: the radius the storm has now, in radii of its next ring; 0: no storm yet
    void eachMomentOfAMatch_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<int>("closed"); QTest::addColumn<int>("next"); QTest::addColumn<int>("revealed");
        QTest::addColumn<double>("moving");                                        // the storm on its way to the next ring, in radii of that ring
        QTest::addColumn<double>("glow");
        QTest::newRow("Ring 1 is shown") << "E-DISTRICT" << 0 << 1 << 0 << 0. << 1.;
        QTest::newRow("Ring 1 is shown and Ring 2 scanned") << "OLYMPUS" << 0 << 1 << 2 << 0. << 1.;
        QTest::newRow("Ring 1 closes") << "WORLD'S EDGE" << 0 << 1 << 0 << 1.8 << 1.;
        QTest::newRow("Ring 1 closes and Ring 2 is scanned") << "BROKEN MOON" << 0 << 1 << 2 << 1.4 << 1.;
        QTest::newRow("Ring 1 has closed") << "STORM POINT" << 1 << 0 << 0 << 0. << 1.;
        QTest::newRow("Ring 1 has closed and Ring 2 is scanned") << "E-DISTRICT" << 1 << 0 << 2 << 0. << 1.;
        QTest::newRow("Ring 2 waits") << "OLYMPUS" << 1 << 2 << 0 << 0. << 1.;
        QTest::newRow("Ring 2 waits and Ring 3 is scanned") << "STORM POINT" << 1 << 2 << 3 << 0. << 1.;
        QTest::newRow("Ring 2 closes") << "BROKEN MOON" << 0 << 2 << 0 << 1.5 << 1.;
        QTest::newRow("Ring 2 has closed") << "WORLD'S EDGE" << 2 << 0 << 0 << 0. << 1.;
        QTest::newRow("Ring 3 waits") << "E-DISTRICT" << 2 << 3 << 0 << 0. << 1.;
        QTest::newRow("Ring 3 waits and Ring 4 is scanned") << "OLYMPUS" << 2 << 3 << 4 << 0. << 1.;
        QTest::newRow("Ring 3 closes") << "STORM POINT" << 0 << 3 << 0 << 1.4 << 1.;
        QTest::newRow("Ring 4 waits") << "WORLD'S EDGE" << 3 << 4 << 0 << 0. << 1.;
        QTest::newRow("Ring 1 at its faintest") << "STORM POINT" << 0 << 1 << 0 << 0. << .55;
        QTest::newRow("Ring 2 at its faintest") << "WORLD'S EDGE" << 1 << 2 << 0 << 0. << .55;
        QTest::newRow("Ring 3 at its faintest") << "BROKEN MOON" << 2 << 3 << 0 << 0. << .55;
        QTest::newRow("Ring 4 at its faintest") << "OLYMPUS" << 3 << 4 << 0 << 0. << .55;
    }
    void eachMomentOfAMatch() {
        QFETCH(QString, map); QFETCH(int, closed); QFETCH(int, next); QFETCH(int, revealed); QFETCH(double, moving); QFETCH(double, glow);
        const int m = kit_->map(map.toUtf8().constData());
        Scene s;
        s.glow = glow;
        s.player = {.30, .35};
        std::vector<Want> want;
        cv::Point2d at(.47, .53);                                                   // each ring lies inside the one before, off its middle
        double around = 0;
        const auto place = [&](int n) {
            gamescreen::Ring r = kit_->ring(m, n, 0, 0);
            if (around > 0) at += cv::Point2d(.8, -.6) * .85 * (around - r.r);
            around = r.r;
            r.u = at.x;
            r.v = at.y;
            return r;
        };
        if (closed) { s.storm = place(closed); want.push_back({RingKind::Closed, closed, at.x, at.y}); }
        if (next) { s.next = place(next); want.push_back({RingKind::Next, next, at.x, at.y}); }
        if (moving > 0) {
            s.closing = true;
            s.storm = {s.next.u - .5 * (moving - 1) * s.next.r, s.next.v, moving * s.next.r};
        }
        if (revealed) { s.revealed = place(revealed); want.push_back({RingKind::Revealed, revealed, at.x, at.y}); }
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, want);
    }
    void aRingTheStormHasAlmostReachedIsRead_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<int>("n");
        QTest::addColumn<double>("storm");                                          // its radius, in radii of the ring
        QTest::newRow("storm point, Ring 2") << "STORM POINT" << 2 << 1.10;
        QTest::newRow("e-district, Ring 3") << "E-DISTRICT" << 3 << 1.12;
        QTest::newRow("broken moon, Ring 3") << "BROKEN MOON" << 3 << 1.2;
        QTest::newRow("world's edge, Ring 4") << "WORLD'S EDGE" << 4 << 1.3;
        QTest::newRow("olympus, Ring 4") << "OLYMPUS" << 4 << 1.6;
    }
    void aRingTheStormHasAlmostReachedIsRead() {
        // nearly all of the map lies in the storm, which is at its deepest red while it moves
        QFETCH(QString, map); QFETCH(int, n); QFETCH(double, storm);
        const int m = kit_->map(map.toUtf8().constData());
        Scene s;
        s.next = kit_->ring(m, n, .62, .42);
        s.storm = {s.next.u - .6 * (storm - 1) * s.next.r, s.next.v, storm * s.next.r};
        s.closing = true;
        s.glow = .7;
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Next, n, .62, .42}});
    }
    void aRingTheStormHasJustReachedIsReadOnce() {
        const int m = kit_->map("OLYMPUS");
        Scene s;
        s.storm = s.next = kit_->ring(m, 2, .46, .55);
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Closed, 2, .46, .55}});
    }
    void aScanBeforeRing1IsShownIsRead() {
        const int m = kit_->map("WORLD'S EDGE");
        Scene s;
        s.revealed = kit_->ring(m, 2, .41, .36);
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Revealed, 2, .41, .36}});
    }
    void ringsThatTouchAreRead() {
        const int m = kit_->map("STORM POINT");
        Scene s;
        s.storm = kit_->ring(m, 2, .50, .45);
        s.next = kit_->ring(m, 3, .50 + s.storm.r - kit_->ring(m, 3, 0, 0).r, .45);
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Closed, 2, .50, .45}, {RingKind::Next, 3, s.next.u, .45}});
    }
    void theOlderRingSizesAreReadToo() {
        const int m = kit_->map("BROKEN MOON");
        Scene s;
        s.storm = kit_->ring(m, 1, .45, .60, 1);
        s.next = kit_->ring(m, 2, .30, .70, 1);
        const Detection d = kit_->detector.detect(kit_->paint(m, s).picture);
        checkRings(d, m, {{RingKind::Closed, 1, .45, .60}, {RingKind::Next, 2, .30, .70}});
        QCOMPARE(d.rings[1].r, s.next.r);
    }
    void ringsAreReadOnAStretchedAndZoomedMap() {
        const int m = kit_->map("E-DISTRICT");
        Scene s;
        s.shape = 4 / 3.;
        s.zoom = 2.25;
        s.middle = {.50, .52};
        s.storm = kit_->ring(m, 1, .60, .55);                                       // reaches past the panel
        s.next = kit_->ring(m, 2, .52, .47);
        s.revealed = kit_->ring(m, 3, .50, .50);
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Closed, 1, .60, .55}, {RingKind::Next, 2, .52, .47}, {RingKind::Revealed, 3, .50, .50}});
    }

    void aFaintRing1IsReadWhereNoStormIs() {
        // nothing on World's Edge may be taken for a storm, which would rule Ring 1 out
        const int m = kit_->map("WORLD'S EDGE");
        Scene s;
        s.W = 1920;
        s.H = 1200;
        s.next = kit_->ring(m, 1, .570, .502);
        s.glow = .6;
        s.player = {.2, .8};
        s.seed = 2058;
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Next, 1, .570, .502}});
    }

    // ---- What is no ring
    void aMapWithoutRingsHasNone_data() {
        QTest::addColumn<QString>("map");
        for (const MapInfo& m : kit_->data.maps) QTest::newRow(m.name.c_str()) << QString::fromStdString(m.name);
    }
    void aMapWithoutRingsHasNone() {
        QFETCH(QString, map);
        const int m = kit_->map(map.toUtf8().constData());
        checkRings(kit_->detector.detect(kit_->paint(m, Scene{}).picture), m, {});
    }
    // Every map has round places drawn on it, some of them the size of a ring
    void roundPlacesOnTheMapAreNoRings_data() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<double>("u"); QTest::addColumn<double>("v");
        QTest::newRow("e-district") << "E-DISTRICT" << .211 << .726;
        QTest::newRow("world's edge, the dome") << "WORLD'S EDGE" << .716 << .70;
        QTest::newRow("storm point, the pylon") << "STORM POINT" << .576 << .687;
        QTest::newRow("storm point, barometer") << "STORM POINT" << .336 << .70;
        QTest::newRow("olympus, the upper right") << "OLYMPUS" << .652 << .269;
        QTest::newRow("olympus, the bottom") << "OLYMPUS" << .540 << .74;
        QTest::newRow("olympus, the upper left") << "OLYMPUS" << .372 << .26;
        QTest::newRow("broken moon, the lower right") << "BROKEN MOON" << .677 << .650;
        QTest::newRow("broken moon, the upper left") << "BROKEN MOON" << .376 << .287;
    }
    void roundPlacesOnTheMapAreNoRings() {
        QFETCH(QString, map); QFETCH(double, u); QFETCH(double, v);
        const int m = kit_->map(map.toUtf8().constData());
        for (const int n : {2, 3}) {                                               // inside a ring that has closed around them
            Scene s;
            s.storm = kit_->ring(m, n, u, v);
            checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {{RingKind::Closed, n, u, v}});
        }
        Scene close;                                                                // and from near by
        close.zoom = 2.25;
        close.middle = {std::clamp(u, .23, .77), std::clamp(v, .23, .77)};
        checkRings(kit_->detector.detect(kit_->paint(m, close).picture), m, {});
    }
    void aStormWithoutAnEdgeGivesNoRing_data() { aMapWithoutRingsHasNone_data(); }
    void aStormWithoutAnEdgeGivesNoRing() {
        QFETCH(QString, map);
        const int m = kit_->map(map.toUtf8().constData());
        Scene s;                                                                    // all of the map lies in the storm
        s.storm = {-9, -9, .1};
        checkRings(kit_->detector.detect(kit_->paint(m, s).picture), m, {});
    }

    // ---- Parts of a picture that are known to be hidden: this app's own window, 1288 by 754 pixels, in front of the
    //      game's map
    void hiddenColumns() {
        QTest::addColumn<QString>("map");
        QTest::addColumn<int>("closed"); QTest::addColumn<double>("cu"); QTest::addColumn<double>("cv");
        QTest::addColumn<int>("next"); QTest::addColumn<double>("nu"); QTest::addColumn<double>("nv");
        QTest::addColumn<QPoint>("window");
    }
    Detection readBehindAWindow(int m, const gamescreen::Ring& storm, const gamescreen::Ring& next, const QPoint& window) const {
        Scene s;
        s.storm = storm;
        s.next = next;
        return kit_->detector.detect(withHole(kit_->paint(m, s).picture, {window.x(), window.y(), 1288, 754}));
    }
    void ringsAreReadAroundAHiddenPart_data() {
        hiddenColumns();
        QTest::newRow("e-district, the lower left") << "E-DISTRICT" << 1 << .455 << .550 << 2 << .495 << .563 << QPoint(204, 574);
        QTest::newRow("olympus, the right side") << "OLYMPUS" << 3 << .454 << .578 << 4 << .452 << .587 << QPoint(904, 356);
        QTest::newRow("broken moon, the lower left") << "BROKEN MOON" << 1 << .591 << .598 << 2 << .557 << .611 << QPoint(-96, 620);
        QTest::newRow("storm point, the bottom") << "STORM POINT" << 3 << .484 << .515 << 4 << .515 << .527 << QPoint(37, 574);
        QTest::newRow("world's edge, the left side") << "WORLD'S EDGE" << 2 << .443 << .505 << 3 << .458 << .467 << QPoint(-420, 266);
    }
    void ringsAreReadAroundAHiddenPart() {
        QFETCH(QString, map); QFETCH(int, closed); QFETCH(double, cu); QFETCH(double, cv); QFETCH(int, next); QFETCH(double, nu); QFETCH(double, nv); QFETCH(QPoint, window);
        const int m = kit_->map(map.toUtf8().constData());
        checkRings(readBehindAWindow(m, kit_->ring(m, closed, cu, cv), kit_->ring(m, next, nu, nv), window), m, {{RingKind::Closed, closed, cu, cv}, {RingKind::Next, next, nu, nv}}, 40);
    }
    void noRingIsMadeUpWhereTheMapIsHidden_data() {
        hiddenColumns();
        QTest::newRow("e-district, the upper left") << "E-DISTRICT" << 2 << .407 << .454 << 3 << .396 << .445 << QPoint(-163, -122);
        QTest::newRow("e-district, most of it") << "E-DISTRICT" << 3 << .529 << .437 << 4 << .529 << .395 << QPoint(578, 202);
        QTest::newRow("olympus, the right half") << "OLYMPUS" << 2 << .510 << .421 << 3 << .503 << .419 << QPoint(681, 38);
        QTest::newRow("broken moon, the right half") << "BROKEN MOON" << 1 << .573 << .437 << 2 << .516 << .549 << QPoint(705, 58);
        QTest::newRow("broken moon, so that Rings 2 and 3 look like 3 and 4") << "BROKEN MOON" << 2 << .550 << .550 << 3 << .560 << .530 << QPoint(-200, 480);
        QTest::newRow("storm point, the lower half") << "STORM POINT" << 2 << .467 << .474 << 3 << .411 << .455 << QPoint(-68, 275);
        QTest::newRow("world's edge, all but its edges") << "WORLD'S EDGE" << 3 << .445 << .502 << 4 << .443 << .494 << QPoint(54, 74);
        // an arc of one ring taken for another ring
        QTest::newRow("e-district, an arc of Ring 2 as Ring 3") << "E-DISTRICT" << 2 << .442 << .548 << 3 << .416 << .554 << QPoint(657, 508);
        QTest::newRow("storm point, an arc of Ring 1 as Ring 3") << "STORM POINT" << 1 << .402 << .529 << 2 << .447 << .618 << QPoint(-174, 286);
        QTest::newRow("olympus, an arc of Ring 1 as Ring 2") << "OLYMPUS" << 1 << .580 << .418 << 2 << .601 << .334 << QPoint(902, 195);
        QTest::newRow("storm point, a faint arc as Ring 2") << "STORM POINT" << 1 << .479 << .541 << 2 << .481 << .621 << QPoint(150, 519);
    }
    void noRingIsMadeUpWhereTheMapIsHidden() {
        QFETCH(QString, map); QFETCH(int, closed); QFETCH(double, cu); QFETCH(double, cv); QFETCH(int, next); QFETCH(double, nu); QFETCH(double, nv); QFETCH(QPoint, window);
        const int m = kit_->map(map.toUtf8().constData());
        const Detection d = readBehindAWindow(m, kit_->ring(m, closed, cu, cv), kit_->ring(m, next, nu, nv), window);
        QVERIFY2(!d.found() || d.mapIndex == m, qPrintable(QString("took it for map %1").arg(d.mapIndex)));    // too little of it may be left to know it by
        for (const DetectedRing& r : d.rings) {                                     // whatever is read is a ring that was painted
            const bool painted = (r.n == closed && kit_->meters(m, r.u - cu, r.v - cv) < 60) || (r.n == next && kit_->meters(m, r.u - nu, r.v - nv) < 60);
            QVERIFY2(painted, qPrintable(listed(d)));
        }
    }
    void aRingWithAHiddenPartIsNotTheNewestByItself_data() {
        hiddenColumns();
        QTest::newRow("storm point") << "STORM POINT" << 3 << .407 << .525 << 4 << .435 << .544 << QPoint(865, 4);
        QTest::newRow("broken moon") << "BROKEN MOON" << 2 << .573 << .513 << 3 << .567 << .560 << QPoint(987, 436);
        QTest::newRow("world's edge") << "WORLD'S EDGE" << 2 << .584 << .431 << 3 << .582 << .433 << QPoint(583, 428);
    }
    void aRingWithAHiddenPartIsNotTheNewestByItself() {
        // the closed ring can be made out, but the one drawn inside it is behind the window: both are read, or none
        QFETCH(QString, map); QFETCH(int, closed); QFETCH(double, cu); QFETCH(double, cv); QFETCH(int, next); QFETCH(double, nu); QFETCH(double, nv); QFETCH(QPoint, window);
        const int m = kit_->map(map.toUtf8().constData());
        const Detection d = readBehindAWindow(m, kit_->ring(m, closed, cu, cv), kit_->ring(m, next, nu, nv), window);
        QCOMPARE(d.mapIndex, m);
        QVERIFY2(d.rings.empty() || ringNumber(d, next), qPrintable(listed(d)));
    }
    void theNextRingIsReadWithAPartOfItHidden() {
        // before the storm there is only Ring 1, whatever is behind the window
        const int m = kit_->map("OLYMPUS");
        checkRings(readBehindAWindow(m, {}, kit_->ring(m, 1, .45, .50), {900, 420}), m, {{RingKind::Next, 1, .45, .50}});
    }
    void aSingleRingThatShowsInFullIsRead() {
        // the window is in front of another part of the map
        const int m = kit_->map("E-DISTRICT");
        const QPoint window(1130, 300);
        const Detection closed = readBehindAWindow(m, kit_->ring(m, 3, .36, .47), {}, window);           // and no other ring yet
        checkRings(closed, m, {{RingKind::Closed, 3, .36, .47}});
        const gamescreen::Ring next = kit_->ring(m, 2, .35, .48);
        checkRings(readBehindAWindow(m, {.36, .47, 1.4 * next.r}, next, window), m, {{RingKind::Next, 2, .35, .48}});    // closing in on it: the size of no ring
        QVERIFY(closed.hidden > .2);
    }
};

QTEST_GUILESS_MAIN(TestRings)
#include "tst_rings.moc"
