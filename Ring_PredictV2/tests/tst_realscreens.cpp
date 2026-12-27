// The reader on real screenshots of the game: Season 31, December 2026. The picture is stretched, so that the map on it
// is a third wider than it is tall, as when a game that renders 4 to 3 fills a 16 to 9 screen. The positions to be found
// were measured by hand on the pictures. The plate with the player's name is painted over.
#include <QtTest>
#include <QFile>

#include <cmath>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "DataModels.h"
#include "MapDetector.h"

using namespace rp;

namespace {

std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}

struct Circle { int n; RingKind kind; double u, v; };      // the middle on the map, 0 to 1
struct Screen {
    const char* file;
    const char* map;
    cv::Rect2d square;                                     // the whole map as it lies on the screen, in pixels
    std::vector<Circle> rings;
};
// The panel is 712 by 534 pixels on all of them and starts at x = 364. On the last two the map is zoomed in: the panel
// shows two thirds of it each way.
const std::vector<Screen> kScreens{
    {"storm-point-1", "STORM POINT", {363.6, 53.7, 712.5, 534.3}, {{1, RingKind::Next, .6181, .5405}}},
    {"storm-point-1-scanned", "STORM POINT", {363.6, 54.7, 712.5, 534.3}, {{1, RingKind::Next, .6180, .5405}, {2, RingKind::Revealed, .5720, .4560}}},
    {"worlds-edge", "WORLD'S EDGE", {363.9, 51.0, 712.3, 534.2}, {{1, RingKind::Next, .4155, .4356}}},
    {"storm-point-2", "STORM POINT", {363.6, 50.7, 712.5, 534.3}, {{1, RingKind::Next, .5252, .3546}}},
    {"storm-point-2-closing", "STORM POINT", {363.6, 50.7, 712.4, 534.3}, {{1, RingKind::Next, .5251, .3547}, {2, RingKind::Revealed, .5811, .2091}}},
    {"storm-point-2-zoomed", "STORM POINT", {229.8, 16.7, 1068.4, 801.4}, {{1, RingKind::Next, .5242, .3552}, {2, RingKind::Revealed, .5811, .2089}}},
    {"storm-point-2-zoomed-left", "STORM POINT", {40.8, 50.7, 1068.6, 801.3}, {{1, RingKind::Next, .5242, .3552}, {2, RingKind::Revealed, .5811, .2089}}},
};

} // namespace

class TestRealScreens : public QObject {
    Q_OBJECT

    DataSet data_;
    std::unique_ptr<MapDetector> detector_;

    static cv::Mat picture(const char* file) { return cv::imread(std::string(RP_FIXTURES_DIR "/screens/") + file + ".webp", cv::IMREAD_COLOR); }
    static QString listed(const Detection& d) {
        QStringList out;
        for (const DetectedRing& r : d.rings) out << QString("Ring %1 at %2, %3 (kind %4, score %5)").arg(r.n).arg(r.u, 0, 'f', 4).arg(r.v, 0, 'f', 4).arg(int(r.kind)).arg(r.score, 0, 'f', 1);
        return out.isEmpty() ? QString("no rings") : out.join("; ");
    }
    // What the screen shows was read from `shot`, the screen's picture shrunk or grown by kx and ky and moved by (dx, dy)
    void check(const Screen& s, const cv::Mat& shot, double kx, double ky, double dx = 0, double dy = 0) {
        const Detection d = detector_->detect(shot);
        QVERIFY2(d.found(), qPrintable(QString("no map, best strength %1").arg(d.strength)));
        QCOMPARE(d.mapIndex, data_.mapIndex(s.map));
        QVERIFY2(mapConfidence(d.strength) == Confidence::High, qPrintable(QString::number(d.strength)));

        const cv::Rect2d want(s.square.x * kx + dx, s.square.y * ky + dy, s.square.width * kx, s.square.height * ky);
        const double off = std::max({std::abs(d.map.x - want.x), std::abs(d.map.y - want.y), std::abs(d.map.br().x - want.br().x), std::abs(d.map.br().y - want.br().y)});
        QVERIFY2(off < .005 * want.width, qPrintable(QString("the map is at %1, %2 with %3 by %4 pixels").arg(d.map.x).arg(d.map.y).arg(d.map.width).arg(d.map.height)));
        const cv::Rect2d panel(364 * kx + dx, std::max(s.square.y, 51.) * ky + dy, 712 * kx, 534 * ky);
        const double edges = std::max({std::abs(d.panel.x - panel.x), std::abs(d.panel.y - panel.y), std::abs(d.panel.br().x - panel.br().x), std::abs(d.panel.br().y - panel.br().y)});
        QVERIFY2(edges < .03 * panel.width, qPrintable(QString("the panel is at %1, %2 with %3 by %4 pixels").arg(d.panel.x).arg(d.panel.y).arg(d.panel.width).arg(d.panel.height)));
        QCOMPARE(d.hidden, 0.0);

        QVERIFY2(d.rings.size() == s.rings.size(), qPrintable(listed(d)));
        const MapInfo& map = data_.maps[size_t(d.mapIndex)];
        for (size_t i = 0; i < s.rings.size(); i++) {
            const DetectedRing& r = d.rings[i];
            QCOMPARE(r.n, s.rings[i].n);
            QCOMPARE(r.kind, s.rings[i].kind);
            const double meters = std::hypot(r.u - s.rings[i].u, r.v - s.rings[i].v) * map.sizeMeters;
            QVERIFY2(meters < 12, qPrintable(QString("Ring %1 is %2 m off").arg(r.n).arg(meters, 0, 'f', 1)));
            QVERIFY2(std::abs(r.r * map.sizeMeters - map.ringRadii[size_t(r.n - 1)]) < 1, qPrintable(QString::number(r.r)));
            QVERIFY2(ringConfidence(r.score) != Confidence::Low, qPrintable(listed(d)));
        }
    }
    void eachScreen() {
        QTest::addColumn<int>("at");
        for (size_t i = 0; i < kScreens.size(); i++) QTest::newRow(kScreens[i].file) << int(i);
    }

private slots:
    void initTestCase() {
        data_ = parseDataSet(readFile(RP_DATA_DIR "/maps.json"), readFile(RP_DATA_DIR "/zoneStats.json"), "");
        detector_ = std::make_unique<MapDetector>(mapReferences(data_, [](const std::string& file) { return cv::imread(std::string(RP_IMAGES_DIR "/") + file, cv::IMREAD_COLOR); }));
        for (const Screen& s : kScreens) QVERIFY2(!picture(s.file).empty(), s.file);
    }

    void theMapAndItsRingsAreRead_data() { eachScreen(); }
    void theMapAndItsRingsAreRead() {
        QFETCH(int, at);
        check(kScreens[size_t(at)], picture(kScreens[size_t(at)].file), 1, 1);
    }

    // What a capture gives when the game sets the screen to 4 to 3 itself: the same picture, not stretched
    void theyAreReadWhenThePictureIsNotStretched_data() { eachScreen(); }
    void theyAreReadWhenThePictureIsNotStretched() {
        QFETCH(int, at);
        const cv::Mat shot = picture(kScreens[size_t(at)].file);
        cv::Mat narrow;
        const int width = int(std::lround(shot.cols * .75));
        cv::resize(shot, narrow, cv::Size(width, shot.rows), 0, 0, cv::INTER_AREA);
        check(kScreens[size_t(at)], narrow, double(width) / shot.cols, 1);
    }

    // The game in a window on a bigger screen
    void theyAreReadInAWindow_data() { eachScreen(); }
    void theyAreReadInAWindow() {
        QFETCH(int, at);
        const cv::Mat shot = picture(kScreens[size_t(at)].file);
        cv::Mat screen(1440, 2560, CV_8UC3, cv::Scalar(150, 110, 60));
        cv::rectangle(screen, cv::Rect(60, 700, 900, 640), cv::Scalar(245, 245, 245), cv::FILLED);
        for (int y = 730; y < 1320; y += 22) cv::line(screen, {90, y}, {300 + (y * 37) % 560, y}, cv::Scalar(70, 60, 60), 3);
        shot.copyTo(screen(cv::Rect(1000, 90, shot.cols, shot.rows)));
        check(kScreens[size_t(at)], screen, 1, 1, 1000, 90);
    }
};

QTEST_GUILESS_MAIN(TestRealScreens)
#include "tst_realscreens.moc"
