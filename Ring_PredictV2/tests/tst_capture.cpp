// Reading a picture for the map and its rings: from a file, from a pasted picture, from the screens.
// The reading runs on a worker thread; only one runs at a time.
#include <QtTest>

#include <QApplication>
#include <QTemporaryDir>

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

    void aPictureWithoutAMapIsNotFound() {
        Rig r(*kit_);
        QVERIFY(r.shots.readImage(desktop_));
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QVERIFY(!read.found());
        QCOMPARE(read.mapIndex, -1);
        QVERIFY(read.rings.empty());
        QVERIFY(read.panel.isNull());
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
        r.shots.grabScreens = [&] { grabs++; return QList<QImage>{desktop_, ring2_}; };
        QVERIFY(r.shots.captureScreens());
        const ScreenRead read = r.wait();
        QCOMPARE(grabs, 1);
        QCOMPARE(read.source, ScreenRead::Source::Screen);
        QVERIFY(read.found());
        QCOMPARE(read.screen, 1);
        QCOMPARE(read.mapIndex, kit_->map("E-DISTRICT"));
    }

    void screensWithoutAMapAreNotFound() {
        Rig r(*kit_);
        r.shots.grabScreens = [&] { return QList<QImage>{desktop_, kit_->desktop(5)}; };
        QVERIFY(r.shots.captureScreens());
        const ScreenRead read = r.wait();
        QVERIFY(read.opened);
        QVERIFY(!read.found());
        QCOMPARE(read.source, ScreenRead::Source::Screen);
    }

    void aScreenThatCannotBeGrabbedSaysSo() {
        Rig r(*kit_);
        r.shots.grabScreens = [] { return QList<QImage>{QImage()}; };
        QVERIFY(r.shots.captureScreens());
        const ScreenRead read = r.wait();
        QVERIFY(!read.opened);
        QVERIFY(!read.found());
        QCOMPARE(read.source, ScreenRead::Source::Screen);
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

    void closingDownWhileAPictureIsBeingReadIsSafe() {
        auto rig = std::make_unique<Rig>(*kit_);
        QVERIFY(rig->shots.readImage(ring2_));
        rig.reset();                                                 // waits for the reader, then goes
        QVERIFY(true);
    }
};

QTEST_MAIN(TestCapture)
#include "tst_capture.moc"
