// The reader on photos of a screen, as a phone takes them. tools/make_photos.py makes them out of screenshots;
// fixtures/photos/photos.json says what is on them.
#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>

#include <opencv2/imgproc.hpp>

#include "MapKit.h"
#include "RealScreens.h"

using namespace rp;

namespace {

struct Circle { int n; RingKind kind; double u, v; };
struct Photo {
    QString file, what, map;                       // `map` is empty where there is none to be found
    std::vector<cv::Point2d> corners;              // of the whole map in the photo
    std::vector<Circle> rings;
    double leastHidden() const { return file.endsWith("on-the-ring.jpg") ? .08 : 0; }
};

std::vector<Photo> photos() {
    std::vector<Photo> out;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(mapkit::readFile(RP_FIXTURES_DIR "/photos/photos.json")));
    for (const QJsonValue& v : doc.array()) {
        Photo p{v["file"].toString(), v["what"].toString(), v["map"].toString(), {}, {}};
        for (const QJsonValue& c : v["corners"].toArray()) p.corners.push_back({c[0].toDouble(), c[1].toDouble()});
        for (const QJsonValue& r : v["rings"].toArray()) {
            const QString kind = r["kind"].toString();
            p.rings.push_back({r["n"].toInt(), kind == "closed" ? RingKind::Closed : kind == "next" ? RingKind::Next : RingKind::Revealed, r["u"].toDouble(), r["v"].toDouble()});
        }
        out.push_back(p);
    }
    return out;
}

} // namespace

class TestPhotos : public QObject {
    Q_OBJECT

    mapkit::Kit kit_;
    std::vector<Photo> photos_ = photos();

    static cv::Mat picture(const Photo& p) { return cv::imread((RP_FIXTURES_DIR "/photos/" + p.file).toStdString(), cv::IMREAD_COLOR); }
    void each(bool withMapOnly) {
        QTest::addColumn<int>("at");
        for (size_t i = 0; i < photos_.size(); i++) if (!withMapOnly || !photos_[i].map.isEmpty()) QTest::newRow(qPrintable(photos_[i].file.section('.', 0, 0))) << int(i);
    }
    // `turned`: where a place in the photo lies in the picture that was read
    void check(const Photo& p, const Detection& d, const std::function<cv::Point2d(cv::Point2d)>& turned = {}) {
        QVERIFY(d.photo);
        if (p.map.isEmpty()) { QVERIFY2(!d.found(), qPrintable(QString("map %1, strength %2").arg(d.mapIndex).arg(d.strength))); return; }
        QVERIFY2(d.found(), qPrintable(QString("no map, best strength %1").arg(d.strength)));
        QCOMPARE(QString::fromStdString(kit_.data.maps[size_t(d.mapIndex)].name), p.map);
        QVERIFY2(mapConfidence(d.strength) == Confidence::High, qPrintable(QString::number(d.strength)));
        const double side = (cv::norm(p.corners[1] - p.corners[0]) + cv::norm(p.corners[2] - p.corners[1])) / 2;
        for (size_t i = 0; i < 4; i++) {
            const cv::Point2d want = turned ? turned(p.corners[i]) : p.corners[i];
            QVERIFY2(cv::norm(d.corners[i] - want) < .03 * side, qPrintable(QString("corner %1 is at %2, %3").arg(i).arg(d.corners[i].x).arg(d.corners[i].y)));
        }
        QVERIFY2(d.hidden >= p.leastHidden() && d.hidden < .5, qPrintable(QString::number(d.hidden)));
        QVERIFY2(d.rings.size() == p.rings.size(), qPrintable(mapkit::listed(d)));     // a ring that cannot be seen is not guessed
        for (size_t i = 0; i < p.rings.size(); i++) {
            const DetectedRing& r = d.rings[i];
            QCOMPARE(r.n, p.rings[i].n);
            QCOMPARE(r.kind, p.rings[i].kind);
            const double meters = kit_.meters(d.mapIndex, r.u - p.rings[i].u, r.v - p.rings[i].v);
            QVERIFY2(meters < 15, qPrintable(QString("Ring %1 is %2 m off").arg(r.n).arg(meters, 0, 'f', 1)));
            QVERIFY2(ringConfidence(r.score) != Confidence::Low, qPrintable(mapkit::listed(d)));
        }
    }

private slots:
    void initTestCase() {
        QVERIFY(photos_.size() >= 11);
        for (const Photo& p : photos_) QVERIFY2(!picture(p).empty(), qPrintable(p.file));
    }

    void theMapAndItsRingsAreRead_data() { each(false); }
    void theMapAndItsRingsAreRead() {
        QFETCH(int, at);
        check(photos_[size_t(at)], kit_.detector.detectInPhoto(picture(photos_[size_t(at)])));
    }

    // A frame of a running camera is looked at once and smaller, so that the next one can follow soon
    void aGlanceAtAFrameIsEnough_data() { each(false); }
    void aGlanceAtAFrameIsEnough() {
        QFETCH(int, at);
        const Photo& p = photos_[size_t(at)];
        const cv::Mat photo = picture(p);
        const double k = 1280.0 / std::max(photo.cols, photo.rows);
        cv::Mat frame;
        cv::resize(photo, frame, {}, k, k, cv::INTER_AREA);
        check(p, kit_.detector.detectInPhoto(frame, PhotoLook::Glance), [k](cv::Point2d c) { return c * k; });
    }

    // Some phones store a photo the way the camera was held and leave no note of it
    void aPhotoLyingOnItsSideIsRead_data() {
        QTest::addColumn<int>("way");
        QTest::newRow("to the right") << int(cv::ROTATE_90_CLOCKWISE);
        QTest::newRow("to the left") << int(cv::ROTATE_90_COUNTERCLOCKWISE);
        QTest::newRow("upside down") << int(cv::ROTATE_180);
    }
    void aPhotoLyingOnItsSideIsRead() {
        QFETCH(int, way);
        const Photo& p = photos_[1];
        const cv::Mat photo = picture(p);
        cv::Mat turned;
        cv::rotate(photo, turned, way);
        const double w = photo.cols, h = photo.rows;
        check(p, kit_.detector.detectInPhoto(turned), [=](cv::Point2d c) {
            return way == cv::ROTATE_90_CLOCKWISE ? cv::Point2d(h - c.y, c.x) : way == cv::ROTATE_90_COUNTERCLOCKWISE ? cv::Point2d(c.y, w - c.x) : cv::Point2d(w - c.x, h - c.y);
        });
    }

    // A phone's library holds both, and nothing says which is which
    void photosAndScreenshotsAreToldApart_data() {
        QTest::addColumn<bool>("photo");
        QTest::addColumn<int>("at");
        for (size_t i = 0; i < photos_.size(); i++) if (!photos_[i].map.isEmpty()) QTest::newRow(qPrintable("photo " + photos_[i].file.section('.', 0, 0))) << true << int(i);
        for (size_t i = 0; i < realscreens::kScreens.size(); i++) QTest::newRow(qPrintable(QString("screenshot %1").arg(realscreens::kScreens[i].file))) << false << int(i);
    }
    void photosAndScreenshotsAreToldApart() {
        QFETCH(bool, photo);
        QFETCH(int, at);
        if (photo) { check(photos_[size_t(at)], kit_.detector.detectInEither(picture(photos_[size_t(at)]))); return; }
        const realscreens::Screen& s = realscreens::kScreens[size_t(at)];
        const cv::Mat shot = cv::imread(std::string(RP_FIXTURES_DIR "/screens/") + s.file + ".webp", cv::IMREAD_COLOR);
        const Detection d = kit_.detector.detectInEither(shot), same = kit_.detector.detect(shot);
        QVERIFY(!d.photo);
        QCOMPARE(d.mapIndex, kit_.map(s.map));
        QCOMPARE(mapkit::listed(d), mapkit::listed(same));
        QCOMPARE(d.rings.size(), s.rings.size());
    }

    // What the app shows of a photo is the map laid flat, as it lies on the map's own picture
    void theMapIsHandedOverFlat() {
        const Photo& p = photos_[2];
        const Detection d = kit_.detector.detectInPhoto(picture(p));
        QVERIFY(d.found());
        QCOMPARE(d.flat.type(), CV_8UC3);
        QCOMPARE(d.flat.cols, cvRound(d.shown.width * kSheetSide));
        QCOMPARE(d.flat.rows, cvRound(d.shown.height * kSheetSide));
        cv::Mat mine, map, fit;
        cv::cvtColor(d.flat, mine, cv::COLOR_BGR2GRAY);
        const cv::Rect part(cvRound(d.shown.x * kSheetSide), cvRound(d.shown.y * kSheetSide), d.flat.cols, d.flat.rows);
        cv::cvtColor(kit_.references[size_t(d.mapIndex)].pictures[0](part), map, cv::COLOR_BGR2GRAY);
        const cv::Rect inner(100, 100, mine.cols - 200, mine.rows - 200);
        cv::matchTemplate(mine, map(inner), fit, cv::TM_CCOEFF_NORMED);
        cv::Point best;
        double most = 0;
        cv::minMaxLoc(fit, nullptr, &most, nullptr, &best);
        QVERIFY2(std::abs(best.x - 100) <= 2 && std::abs(best.y - 100) <= 2, qPrintable(QString("%1, %2").arg(best.x).arg(best.y)));
    }
};

QTEST_GUILESS_MAIN(TestPhotos)
#include "tst_photos.moc"
