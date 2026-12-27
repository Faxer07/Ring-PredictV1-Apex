// Reading a picture for the map and its rings: from a file, from a pasted picture, from the screens.
// The reading runs on a worker thread; only one runs at a time.
#include <QtTest>

#include <QApplication>
#include <QTemporaryDir>

#include <opencv2/imgcodecs.hpp>

#include "OwnWindows.h"
#include "ScreenshotManager.h"
#include "ShotKit.h"

using namespace rp;

class TestCapture : public QObject {
    Q_OBJECT

    std::unique_ptr<shotkit::Kit> kit_;
    QImage ring2_, ring23_, desktop_;

    struct Rig {
        ScreenshotManager shots;
        QSignalSpy finished{&shots, &ScreenshotManager::finished};
        QSignalSpy busy{&shots, &ScreenshotManager::busyChanged};
        explicit Rig(const shotkit::Kit& kit) : shots(kit.data, const_cast<MapPictures*>(&kit.pictures)) {}
        ScreenRead wait() {
            [&] { QVERIFY(finished.wait(60000)); }();
            return finished.takeFirst()[0].value<ScreenRead>();
        }
    };
    static const DetectedRing* ringNumber(const ScreenRead& read, int n) {
        for (const DetectedRing& r : read.rings) if (r.n == n) return &r;
        return nullptr;
    }

private slots:
    void initTestCase() {
        kit_ = std::make_unique<shotkit::Kit>();
        ring2_ = kit_->screen("E-DISTRICT", 1, .50, .52, 2, .53, .49);
        ring23_ = kit_->screen("OLYMPUS", 2, .48, .55, 3, .51, .52);
        desktop_ = kit_->desktop();
    }

    void aPictureWithTheMapIsReadOnAWorkerThread() {
        Rig r(*kit_);
        QVERIFY(!r.shots.isBusy());
        QVERIFY(r.shots.readImage(ring2_, "pasted picture"));
        QVERIFY(r.shots.isBusy());                                   // the call came straight back
        QCOMPARE(r.finished.count(), 0);
        const ScreenRead read = r.wait();
        QVERIFY(!r.shots.isBusy());
        QCOMPARE(r.busy.count(), 2);
        QCOMPARE(r.busy[0][0].toBool(), true);
        QCOMPARE(r.busy[1][0].toBool(), false);

        QVERIFY(read.opened);
        QVERIFY(read.found());
        QCOMPARE(read.source, ScreenRead::Source::File);
        QCOMPARE(read.name, QString("pasted picture"));
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
        QVERIFY2(read.strength > 0.5, qPrintable(QString::number(read.strength)));
        const DetectedRing* ring2 = ringNumber(read, 2);
        QVERIFY(ring2);
        QVERIFY(std::abs(ring2->u - .53) < .02 && std::abs(ring2->v - .49) < .02);
        QCOMPARE(read.rings.back().n, 2);                            // the newest ring is listed last
    }

    void thePanelIsTheMapCutOutOfThePictureWithTheRingsMarkedOnIt() {
        Rig r(*kit_);
        QVERIFY(r.shots.readImage(ring23_));
        const ScreenRead read = r.wait();
        QVERIFY(read.found());
        QCOMPARE(read.mapIndex, kit_->map("OLYMPUS"));
        QVERIFY(!read.panel.isNull());
        QVERIFY(read.panel.width() <= 640 && read.panel.height() <= 640);
        QVERIFY(std::abs(read.panel.width() - read.panel.height()) <= 8);       // the whole map square was on the screen
        QCOMPARE(read.circles.size(), read.rings.size());
        QCOMPARE(int(read.rings.size()), 2);
        const double side = read.panel.width();
        // Ring 3 was painted at 51%, 52% of the map
        QVERIFY2(std::abs(read.circles[1].x - .51 * side) < 12 && std::abs(read.circles[1].y - .52 * side) < 12,
                 qPrintable(QString("%1, %2 of %3").arg(read.circles[1].x).arg(read.circles[1].y).arg(side)));
        QVERIFY(read.circles[0].r > read.circles[1].r);              // Ring 2 is the bigger circle
        // the cut is the map, not the screen around it: its middle is map-colored, not the dark frame
        QVERIFY(qGray(read.panel.pixel(read.panel.width() / 2, read.panel.height() / 2)) > 20);
    }

    void aStretchedMapIsShownSquareAgainWithRoundRings() {
        // a game that renders 4 to 3 and fills a 16 to 9 screen: its map is a third wider than tall
        gamescreen::Scene s;
        s.shape = 4 / 3.;
        s.next = kit_->ring("STORM POINT", 1, .53, .36);
        s.revealed = kit_->ring("STORM POINT", 2, .58, .21);
        const gamescreen::Painted game = kit_->paint("STORM POINT", s);
        QVERIFY(game.panel.width > 1.3 * game.panel.height);
        Rig r(*kit_);
        QVERIFY(r.shots.readImage(shotkit::toImage(game.picture)));
        const ScreenRead read = r.wait();
        QCOMPARE(read.mapIndex, kit_->map("STORM POINT"));
        QVERIFY2(std::abs(read.panel.width() - read.panel.height()) <= 6, qPrintable(QString("%1 by %2").arg(read.panel.width()).arg(read.panel.height())));
        QCOMPARE(int(read.circles.size()), 2);
        const double side = read.panel.width();
        const gamescreen::Ring painted[] = {s.next, s.revealed};
        for (size_t i = 0; i < 2; i++) {
            QCOMPARE(read.rings[i].n, int(i) + 1);
            QVERIFY(std::abs(read.circles[i].x - painted[i].u * side) < 6 && std::abs(read.circles[i].y - painted[i].v * side) < 6);
            QVERIFY(std::abs(read.circles[i].r - painted[i].r * side) < 4);
        }
    }

    void aZoomedInMapIsShownAsFarAsItWasOnTheScreen() {
        gamescreen::Scene s;
        s.zoom = 2.25;
        s.middle = {.60, .45};
        s.next = kit_->ring("OLYMPUS", 2, .62, .47);
        const gamescreen::Painted game = kit_->paint("OLYMPUS", s);
        Rig r(*kit_);
        QVERIFY(r.shots.readImage(shotkit::toImage(game.picture)));
        const ScreenRead read = r.wait();
        QCOMPARE(read.mapIndex, kit_->map("OLYMPUS"));
        QCOMPARE(int(read.circles.size()), 1);
        const double side = read.panel.width();                      // the panel shows 1 / 2.25 of the map
        QVERIFY(std::abs(read.panel.width() - read.panel.height()) <= 8);
        QVERIFY(std::abs(read.circles[0].x - (.5 + .02 * s.zoom) * side) < 12 && std::abs(read.circles[0].y - (.5 + .02 * s.zoom) * side) < 12);
        QVERIFY(std::abs(read.circles[0].r - s.next.r * s.zoom * side) < 10);
    }

    void aPictureWithoutAMapIsNotFound() {
        Rig r(*kit_);
        QVERIFY(r.shots.readImage(desktop_));
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QVERIFY(!read.found());
        QCOMPARE(read.mapIndex, -1);
        QVERIFY(read.rings.empty());
        QVERIFY(read.panel.isNull());
        QVERIFY(!r.shots.canReread());                               // a picture without a map is not kept
    }

    void aSecondRequestWhileOneIsRunningIsIgnored() {
        Rig r(*kit_);
        QVERIFY(r.shots.readImage(ring2_));
        QVERIFY(!r.shots.readImage(ring23_));                        // still reading the first
        QVERIFY(!r.shots.captureScreens());
        QVERIFY(!r.shots.readFile("whatever.png"));
        const ScreenRead read = r.wait();
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
        QTest::qWait(50);
        QCOMPARE(r.finished.count(), 0);                             // one request, one answer
        QVERIFY(r.shots.readImage(ring23_));                         // and now it listens again
        QCOMPARE(r.wait().mapIndex, kit_->map("OLYMPUS"));
    }

    void everyScreenIsSearchedAndTheOneWithTheMapWins() {
        Rig r(*kit_);
        int grabs = 0;
        r.shots.grabScreens = [&](const QList<QRect>&) { grabs++; return QList<QImage>{desktop_, ring2_}; };
        QVERIFY(r.shots.captureScreens());
        const ScreenRead read = r.wait();
        QCOMPARE(grabs, 1);
        QCOMPARE(read.source, ScreenRead::Source::Screen);
        QVERIFY(read.found());
        QCOMPARE(read.screen, 1);
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
    }

    void aMapWithRingsWinsOverABareOne() {
        // the game on one screen, a page about the map on the other: the one with the rings is the match
        gamescreen::Scene s;
        s.next = kit_->ring("E-DISTRICT", 1, .53, .49);
        const QImage game = shotkit::toImage(kit_->paint("E-DISTRICT", s).picture), page = kit_->screen("BROKEN MOON", 0, 0, 0, 0, 0, 0);
        for (const bool gameFirst : {true, false}) {
            Rig r(*kit_);
            r.shots.grabScreens = [&](const QList<QRect>&) { return gameFirst ? QList<QImage>{game, page} : QList<QImage>{page, game}; };
            QVERIFY(r.shots.captureScreens());
            const ScreenRead read = r.wait();
            QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
            QCOMPARE(read.screen, gameFirst ? 0 : 1);
        }
    }

    void screensWithoutAMapAreNotFound() {
        Rig r(*kit_);
        r.shots.grabScreens = [&](const QList<QRect>&) { return QList<QImage>{desktop_, kit_->desktop(5)}; };
        QVERIFY(r.shots.captureScreens());
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QVERIFY(!read.found());
        QCOMPARE(read.source, ScreenRead::Source::Screen);
    }

    void aScreenThatCannotBeGrabbedSaysSo() {
        Rig r(*kit_);
        r.shots.grabScreens = [](const QList<QRect>&) { return QList<QImage>{QImage()}; };
        QVERIFY(r.shots.captureScreens());
        const ScreenRead read = r.wait();
        QVERIFY(!read.opened);
        QVERIFY(!read.found());
        QCOMPARE(read.source, ScreenRead::Source::Screen);
    }

    void theAppsOwnWindowsAreCutOutOfACapture() {
        // a screen 400 by 200 points at 2 pixels a point, standing right of another screen
        QImage screen(800, 400, QImage::Format_RGB32);
        screen.fill(Qt::white);
        const QImage out = blankOut(screen, QRect(1000, 0, 400, 200), 2.0, {QRect(1100, 50, 100, 60), QRect(0, 0, 500, 500)});
        QCOMPARE(out.size(), screen.size());
        QCOMPARE(out.pixelColor(200 + 5, 100 + 5).alpha(), 0);                // inside the window: (1100-1000)*2, 50*2
        QCOMPARE(out.pixelColor(399, 219).alpha(), 0);
        QCOMPARE(out.pixelColor(190, 110), QColor(Qt::white));                // left of it
        QCOMPARE(out.pixelColor(410, 110), QColor(Qt::white));                // right of it
        QCOMPARE(out.pixelColor(300, 90), QColor(Qt::white));                 // above it
        QCOMPARE(out.pixelColor(300, 230), QColor(Qt::white));                // below it
        QCOMPARE(out.pixelColor(2, 2), QColor(Qt::white));                    // the window on the other screen is not here
        QCOMPARE(blankOut(screen, QRect(1000, 0, 400, 200), 2.0, {}), screen);
    }

    void aRingIsReadAroundTheAppsOwnWindow() {
        Rig r(*kit_);
        const QRect screen(0, 0, 1920, 1080), window(204, 540, 1288, 754);    // over the lower part of the map, and of both rings
        const QRectF map(452.4, 0, 1015.2, 1015.2);
        const double hidden = (map.bottom() - window.y()) / map.height();
        const QImage game = kit_->screen("E-DISTRICT", 1, .455, .550, 2, .495, .563);
        r.shots.grabScreens = [&](const QList<QRect>& covered) { return QList<QImage>{blankOut(game, screen, 1.0, covered)}; };
        QVERIFY(r.shots.captureScreens({window}));
        ScreenRead read = r.wait();
        for (const bool again : {false, true}) {                              // the second time as the map the user names
            QCOMPARE(read.again, again);
            QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
            const DetectedRing* ring2 = ringNumber(read, 2);
            QVERIFY(ring2);
            QVERIFY2(std::abs(ring2->u - .495) < .02 && std::abs(ring2->v - .563) < .02, qPrintable(QString("%1, %2").arg(ring2->u).arg(ring2->v)));
            QVERIFY2(std::abs(read.hidden - hidden) < .02, qPrintable(QString("%1, not %2").arg(read.hidden).arg(hidden)));
            QCOMPARE(read.panel.pixelColor(read.panel.width() / 2, read.panel.height() - 20), QColor(Qt::black));      // shown as it is: hidden
            if (again) break;
            QVERIFY(r.shots.rereadAs(kit_->map("E-DISTRICT")));
            read = r.wait();
        }
    }

    void inAPictureFileTransparencyMeansNothing() {
        // some programs leave the alpha channel of a screenshot at 0 all over
        Rig r(*kit_);
        QImage ghost = ring2_.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < ghost.height(); y++) {
            QRgb* line = reinterpret_cast<QRgb*>(ghost.scanLine(y));
            for (int x = 0; x < ghost.width(); x++) line[x] &= 0x00ffffff;
        }
        QVERIFY(r.shots.readImage(ghost));
        const ScreenRead read = r.wait();
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
        QVERIFY(ringNumber(read, 2));
        QCOMPARE(read.hidden, 0.0);
    }

    // ---- Which parts of this app's windows are on the screen

    void whatOtherWindowsCoverIsNotBlanked() {
        const QRect own(100, 100, 400, 300);
        // nothing in front: the whole window
        QCOMPARE(uncovered(own, {}), QList<QRect>{own});
        // the game in front of all of it: nothing of this app is on the screen
        QVERIFY(uncovered(own, {QRect(0, 0, 1920, 1080)}).isEmpty());
        // a window over the right half
        QCOMPARE(uncovered(own, {QRect(300, 0, 900, 900)}), QList<QRect>{QRect(100, 100, 200, 300)});
        // two windows: what is left is the top left corner
        const QList<QRect> left = uncovered(own, {QRect(300, 0, 900, 900), QRect(0, 250, 900, 900)});
        QCOMPARE(left, QList<QRect>{QRect(100, 100, 200, 150)});
        // a window that does not touch it changes nothing
        QCOMPARE(uncovered(own, {QRect(600, 600, 50, 50)}), QList<QRect>{own});
    }

    void partsMeasuredInScreenPixelsAreTurnedIntoDesktopUnits() {
        // the window is 800 by 600 pixels on the screen, at (2000, 100); the app knows it as 400 by 300 at (1500, 50)
        const QRect pixels(2000, 100, 800, 600), units(1500, 50, 400, 300);
        QCOMPARE(toDesktopUnits({QRect(2000, 100, 800, 600)}, pixels, units), QList<QRect>{units});
        QCOMPARE(toDesktopUnits({QRect(2400, 400, 400, 300)}, pixels, units), QList<QRect>{QRect(1700, 200, 200, 150)});
        QVERIFY(toDesktopUnits({}, pixels, units).isEmpty());
        QVERIFY(toDesktopUnits({QRect(0, 0, 10, 10)}, QRect(), units).isEmpty());    // a window without a size
    }

    void aWindowThatIsNotOnTheScreenHasNoPartsToBlank() {
        QWidget window;
        window.setGeometry(60, 70, 300, 200);
        QVERIFY(visibleParts(&window).isEmpty());                    // not shown yet
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(visibleParts(&window), QList<QRect>{window.frameGeometry()});
        window.showMinimized();
        QTRY_VERIFY(window.isMinimized());
        QVERIFY(visibleParts(&window).isEmpty());
        window.hide();
        QVERIFY(visibleParts(&window).isEmpty());
    }

    void theWindowsToLeaveOutArePassedToTheGrab() {
        Rig r(*kit_);
        QList<QRect> seen;
        r.shots.grabScreens = [&](const QList<QRect>& covered) { seen = covered; return QList<QImage>{desktop_}; };
        QVERIFY(r.shots.captureScreens({QRect(10, 20, 300, 200)}));
        r.wait();
        QCOMPARE(seen, QList<QRect>{QRect(10, 20, 300, 200)});
    }

    void aPictureFileIsRead() {
        QTemporaryDir dir;
        const QString path = dir.filePath("my map.png");
        QVERIFY(ring2_.save(path));
        Rig r(*kit_);
        QVERIFY(r.shots.readFile(path));
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QCOMPARE(read.name, QString("my map.png"));
        QCOMPARE(read.source, ScreenRead::Source::File);
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
    }

    void theSamplePicturesOfTheManualTestAreReadAsItsChecklistSays() {
        // docs/samples holds made-up screenshots for trying the upload without the game; tests/samples.cpp paints them
        const QString folder = QStringLiteral(RP_SOURCE_DIR "/docs/samples/");
        struct Sample { const char* file; const char* map; QList<int> rings; };
        for (const Sample& sample : {Sample{"e-district-ring-2.jpg", "E-DISTRICT", {1, 2}},
                                     Sample{"storm-point-rings-2-and-3.jpg", "STORM POINT", {2, 3}}}) {
            Rig r(*kit_);
            QVERIFY2(r.shots.readFile(folder + sample.file), sample.file);
            const ScreenRead read = r.wait();
            QVERIFY2(read.opened, sample.file);
            QVERIFY2(read.found(), sample.file);
            QCOMPARE(read.mapIndex, kit_->map(sample.map));
            QVERIFY2(mapConfidence(read.strength) == Confidence::High, sample.file);
            QList<int> rings;
            for (const DetectedRing& ring : read.rings) rings << ring.n;
            QCOMPARE(rings, sample.rings);
        }
        Rig r(*kit_);
        QVERIFY(r.shots.readFile(folder + "no-map.jpg"));
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QVERIFY(!read.found());
    }

    void aPictureInAFormatQtHasNoReaderForIsStillOpened() {
        // a Sun raster file: OpenCV reads it, Qt does not. The same road takes a WebP file where Qt has no WebP reader.
        QTemporaryDir dir;
        const QString path = dir.filePath("map.ras");
        const QImage bgr = ring2_.convertToFormat(QImage::Format_BGR888);
        const cv::Mat picture(bgr.height(), bgr.width(), CV_8UC3, const_cast<uchar*>(bgr.constBits()), size_t(bgr.bytesPerLine()));
        QVERIFY(cv::imwrite(path.toStdString(), picture));
        QVERIFY(QImage(path).isNull());                              // Qt alone cannot
        Rig r(*kit_);
        QVERIFY(r.shots.readFile(path));
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QVERIFY(read.found());
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
    }

    void aFileThatIsNotAPictureSaysSo() {
        QTemporaryDir dir;
        const QString path = dir.filePath("notes.txt");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("not a picture");
        f.close();
        Rig r(*kit_);
        QVERIFY(r.shots.readFile(path));
        ScreenRead read = r.wait();
        QVERIFY(!read.opened);
        QCOMPARE(read.name, QString("notes.txt"));
        QVERIFY(r.shots.readFile(dir.filePath("missing.png")));
        read = r.wait();
        QVERIFY(!read.opened);
    }

    void thePictureCanBeReadAgainAsAMapTheUserNames() {
        Rig r(*kit_);
        QVERIFY(!r.shots.canReread());
        QVERIFY(!r.shots.rereadAs(kit_->map("OLYMPUS")));            // nothing has been read yet
        QVERIFY(r.shots.readImage(ring2_, "shot"));
        QCOMPARE(r.wait().mapIndex, kit_->map("E-DISTRICT"));
        QVERIFY(r.shots.canReread());

        QVERIFY(r.shots.rereadAs(kit_->map("OLYMPUS")));             // it is not OLYMPUS, and the reader says so
        ScreenRead read = r.wait();
        QCOMPARE(read.askedMap, kit_->map("OLYMPUS"));
        QVERIFY(!read.found());
        QCOMPARE(read.name, QString("shot"));

        QVERIFY(r.shots.rereadAs(kit_->map("E-DISTRICT")));
        read = r.wait();
        QCOMPARE(read.askedMap, kit_->map("E-DISTRICT"));
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
        QVERIFY(ringNumber(read, 2));

        QVERIFY(!r.shots.rereadAs(99));
        r.shots.forget();
        QVERIFY(!r.shots.canReread());
    }

    void newDataIsWhatTheNextPictureIsComparedWith() {
        Rig r(*kit_);
        DataSet fewer = *kit_->data;
        fewer.maps.erase(fewer.maps.begin() + kit_->map("E-DISTRICT"));
        r.shots.setData(std::make_shared<const DataSet>(fewer));
        QVERIFY(r.shots.readImage(ring2_));
        QVERIFY(!r.wait().found());                                  // E-DISTRICT is no longer among the maps
        r.shots.setData(kit_->data);
        QVERIFY(r.shots.readImage(ring2_));
        QVERIFY(r.wait().found());
    }

    void aChangeOfDataWhileAPictureIsReadStillNamesTheRightMap() {
        Rig r(*kit_);
        auto turned = std::make_shared<DataSet>(*kit_->data);
        std::reverse(turned->maps.begin(), turned->maps.end());
        QVERIFY(turned->mapIndex("E-DISTRICT") != kit_->map("E-DISTRICT"));
        QVERIFY(r.shots.readImage(ring2_));
        r.shots.setData(turned);                                     // the files changed while the picture was read
        const ScreenRead read = r.wait();
        QVERIFY(read.found());
        QCOMPARE(read.mapIndex, turned->mapIndex("E-DISTRICT"));     // the number the map has now

        auto without = std::make_shared<DataSet>(*kit_->data);
        without->maps.erase(without->maps.begin() + kit_->map("E-DISTRICT"));
        r.shots.setData(kit_->data);
        r.shots.forget();
        QVERIFY(r.shots.readImage(ring2_));
        r.shots.setData(without);                                    // the map is gone from the data
        const ScreenRead gone = r.wait();
        QVERIFY(gone.opened);
        QVERIFY(!gone.found());
        QVERIFY(gone.rings.empty());
        QVERIFY(!r.shots.canReread());
    }

    void closingDownWhileAPictureIsBeingReadIsSafe() {
        auto rig = std::make_unique<Rig>(*kit_);
        QVERIFY(rig->shots.readImage(ring2_));
        rig.reset();                                                 // waits for the reader, then goes
        QVERIFY(true);
    }
};

QTEST_MAIN(TestCapture)
#include "tst_capture.moc"
