// The reader on real screenshots of the game. What is on them stands in RealScreens.h.
#include <QtTest>
#include <QFile>

#include <cmath>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "DataModels.h"
#include "MapDetector.h"
#include "RealScreens.h"

using namespace rp;
using realscreens::kScreens;
using realscreens::Screen;

namespace {

std::string readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    return f.readAll().toStdString();
}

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
