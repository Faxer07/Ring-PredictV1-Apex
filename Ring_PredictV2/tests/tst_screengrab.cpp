// Taking a picture of the screens: which of the two ways to take it is believed, and what becomes of the frame of a
// monitor that is turned or shows HDR. Whether the picture shows what is on the screen is tested in tst_desktop.cpp.
#include <QtTest>

#include <cmath>
#include <limits>
#include <random>

#include <QPainter>

#include "ScreenGrab.h"

using namespace rp;

namespace {

// Something with shapes in it, different for every number
QImage scene(int number, QSize size = {960, 540}) {
    QImage out(size, QImage::Format_RGB32);
    out.fill(QColor(24, 30, 36));
    QPainter p(&out);
    std::mt19937 random{unsigned(number)};
    const auto upTo = [&](int n) { return int(random() % unsigned(n)); };
    for (int i = 0; i < 60; i++) p.fillRect(upTo(size.width()), upTo(size.height()), 40 + upTo(160), 30 + upTo(90), QColor(upTo(256), upTo(256), upTo(256)));
    return out;
}
QImage plain(const QColor& color, QSize size = {960, 540}) {
    QImage out(size, QImage::Format_RGB32);
    out.fill(color);
    return out;
}
const QRect kScreen(0, 0, 960, 540);

} // namespace

class TestScreenGrab : public QObject {
    Q_OBJECT
private slots:

    // ---- Which of the two pictures of a screen is believed

    void theFrameFromTheGraphicsCardIsBelieved() {
        const ScreenGrab grab = chooseFrom({{kScreen, scene(1), scene(2)}}, {});
        QCOMPARE(grab.pictures, QList<QImage>{scene(1)});
        QCOMPARE(grab.others, QList<QImage>{scene(2)});              // an old frame of the game, perhaps; perhaps not
    }

    void aCopyThatShowsTheSameIsNotReadTwice() {
        QImage copy = scene(1);
        for (int y = 0; y < copy.height(); y++) for (int x = 0; x < copy.width(); x++) {
            const QColor c = copy.pixelColor(x, y);
            const int noise = (x * 7 + y * 13) % 5 - 2;
            copy.setPixelColor(x, y, QColor(std::clamp(c.red() + noise, 0, 255), std::clamp(c.green() + noise, 0, 255), std::clamp(c.blue() + noise, 0, 255)));
        }
        const ScreenGrab grab = chooseFrom({{kScreen, scene(1), copy}}, {});
        QCOMPARE(grab.pictures, QList<QImage>{scene(1)});
        QVERIFY(grab.others.isEmpty());
    }

    void withoutAFrameFromTheGraphicsCardTheCopyIsUsed() {
        const ScreenGrab none = chooseFrom({{kScreen, QImage(), scene(2)}}, {});
        QCOMPARE(none.pictures, QList<QImage>{scene(2)});
        QVERIFY(none.others.isEmpty());
        // a black frame is as good as none
        const ScreenGrab black = chooseFrom({{kScreen, plain(Qt::black), scene(2)}}, {});
        QCOMPARE(black.pictures, QList<QImage>{scene(2)});
        QVERIFY(black.others.isEmpty());
    }

    void aBlackCopyIsNoSecondPicture() {
        const ScreenGrab grab = chooseFrom({{kScreen, scene(1), plain(Qt::black)}}, {});
        QCOMPARE(grab.pictures, QList<QImage>{scene(1)});
        QVERIFY(grab.others.isEmpty());
    }

    void aScreenThatIsBlackBothWaysIsStillAPicture() {
        const ScreenGrab grab = chooseFrom({{kScreen, plain(Qt::black), plain(Qt::black)}}, {});
        QCOMPARE(grab.pictures, QList<QImage>{plain(Qt::black)});
        const ScreenGrab nothing = chooseFrom({{kScreen, QImage(), QImage()}}, {});
        QCOMPARE(nothing.pictures.size(), 1);
        QVERIFY(nothing.pictures[0].isNull());
    }

    void everyScreenIsJudgedByItself() {
        const QRect right(960, 0, 960, 540);
        const ScreenGrab grab = chooseFrom({{kScreen, scene(1), scene(1)}, {right, scene(3), scene(4)}}, {});
        QCOMPARE(grab.pictures, (QList<QImage>{scene(1), scene(3)}));
        QCOMPARE(grab.others.size(), 2);                             // in the order of the screens
        QVERIFY(grab.others[0].isNull());
        QCOMPARE(grab.others[1], scene(4));
    }

    void theAppsOwnWindowsAreCutOutOfBothPictures() {
        // a screen of 480 by 270 units at two pixels a unit, right of another one
        const ScreenGrab grab = chooseFrom({{QRect(1000, 0, 480, 270), scene(1), scene(2)}}, {QRect(1100, 50, 100, 60)});
        for (const QImage& picture : {grab.pictures[0], grab.others[0]}) {
            QCOMPARE(picture.pixelColor(205, 105).alpha(), 0);
            QCOMPARE(picture.pixelColor(399, 219).alpha(), 0);
            QCOMPARE(picture.pixelColor(195, 105).alpha(), 255);
            QCOMPARE(picture.pixelColor(405, 105).alpha(), 255);
        }
        // a black frame with a hole in it is still a black frame
        QCOMPARE(chooseFrom({{kScreen, plain(Qt::black), scene(2)}}, {QRect(100, 100, 50, 50)}).pictures[0].pixelColor(10, 10), scene(2).pixelColor(10, 10));
    }

    void oneSingleColorIsRecognized() {
        QVERIFY(isOneColor(plain(Qt::black)));
        QVERIFY(isOneColor(plain(QColor(12, 12, 12))));
        QVERIFY(isOneColor(blankOut(plain(Qt::black), kScreen, 1, {QRect(0, 0, 400, 400)})));     // what was cut out does not count
        QVERIFY(!isOneColor(scene(1)));
        QImage corner = plain(Qt::black);
        for (int y = 520; y < 540; y++) for (int x = 900; x < 960; x++) corner.setPixelColor(x, y, Qt::white);
        QVERIFY(!isOneColor(corner));
        QVERIFY(!isOneColor(QImage()));
        QVERIFY(!isOneColor(blankOut(scene(1), kScreen, 1, {kScreen})));      // nothing is left to judge by
    }

    void twoPicturesOfOneMomentAreRecognized() {
        QVERIFY(looksTheSame(scene(1), scene(1)));
        QVERIFY(!looksTheSame(scene(1), scene(2)));
        QVERIFY(!looksTheSame(scene(1), scene(1, {1920, 1080})));    // the other size may be the better picture
        QVERIFY(!looksTheSame(scene(1), QImage()));
        QImage panel = scene(1);                                     // a panel opened over a quarter of the screen
        QPainter(&panel).fillRect(240, 135, 480, 270, QColor(200, 190, 170));
        QVERIFY(!looksTheSame(scene(1), panel));
    }

    // ---- What a monitor hands over

    void aMonitorOnItsSideIsTurnedUpright() {
        QImage frame(4, 2, QImage::Format_RGB32);
        frame.fill(Qt::black);
        frame.setPixelColor(0, 0, Qt::red);
        QCOMPARE(turned(frame, 0), frame);
        const QImage right = turned(frame, 1), over = turned(frame, 2), left = turned(frame, 3);
        QCOMPARE(right.size(), QSize(2, 4));
        QCOMPARE(right.pixelColor(1, 0), QColor(Qt::red));           // the first pixel is at the top right
        QCOMPARE(over.size(), QSize(4, 2));
        QCOMPARE(over.pixelColor(3, 1), QColor(Qt::red));
        QCOMPARE(left.size(), QSize(2, 4));
        QCOMPARE(left.pixelColor(0, 3), QColor(Qt::red));
    }

    static std::vector<qfloat16> light(const QImage& picture, double white, int spare = 0) {
        const auto amount = [](int v) { const double s = v / 255.0; return s <= .04045 ? s / 12.92 : std::pow((s + .055) / 1.055, 2.4); };
        std::vector<qfloat16> out;
        for (int y = 0; y < picture.height(); y++) {
            for (int x = 0; x < picture.width(); x++) {
                const QColor c = picture.pixelColor(x, y);
                for (int v : {c.red(), c.green(), c.blue()}) out.push_back(qfloat16(float(amount(v) * white)));
                out.push_back(qfloat16(1.f));
            }
            for (int i = 0; i < 4 * spare; i++) out.push_back(qfloat16(9.f));     // the end of a row that is no part of the picture
        }
        return out;
    }
    static int farthest(const QImage& a, const QImage& b) {
        int most = 0;
        for (int y = 0; y < a.height(); y++) for (int x = 0; x < a.width(); x++) {
            const QColor p = a.pixelColor(x, y), q = b.pixelColor(x, y);
            most = std::max({most, std::abs(p.red() - q.red()), std::abs(p.green() - q.green()), std::abs(p.blue() - q.blue())});
        }
        return most;
    }

    void aFrameOfAnHdrScreenComesOutAsTheGamePaintedIt() {
        const QImage painted = scene(5, {320, 180});
        for (const double white : {1.0, 2.5, 6.0}) for (const int spare : {0, 7}) {
            const std::vector<qfloat16> frame = light(painted, white, spare);
            const QImage out = fromLight(frame.data(), painted.size(), (320 + spare) * 8, white);
            QCOMPARE(out.size(), painted.size());
            QVERIFY2(farthest(out, painted) <= 2, qPrintable(QString("white %1: %2").arg(white).arg(farthest(out, painted))));
        }
    }

    void theWhiteOfAnHdrScreenIsTakenFromThePictureWhenItIsNotKnown() {
        QImage painted = scene(5, {320, 180});
        QPainter(&painted).fillRect(0, 0, 60, 20, Qt::white);        // words, a frame: something on a map screen is white
        const std::vector<qfloat16> bright = light(painted, 3.2);
        QVERIFY(farthest(fromLight(bright.data(), painted.size(), 320 * 8), painted) <= 6);
        // a dark picture stays dark
        const QImage night = plain(QColor(30, 34, 40), {320, 180});
        const std::vector<qfloat16> dark = light(night, 1);
        QVERIFY(farthest(fromLight(dark.data(), night.size(), 320 * 8), night) <= 2);
    }

    void lightBeyondWhiteAndLightThatIsNoneAreHarmless() {
        const float nan = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
        const qfloat16 odd[] = {qfloat16(20.f), qfloat16(-1.f), qfloat16(.5f), qfloat16(1.f),  qfloat16(nan), qfloat16(endless), qfloat16(0.f), qfloat16(1.f)};
        const QImage out = fromLight(odd, {2, 1}, 16, 1);
        QCOMPARE(out.pixelColor(0, 0).red(), 255);
        QCOMPARE(out.pixelColor(0, 0).green(), 0);
        QCOMPARE(out.pixelColor(0, 0).blue(), 188);
        QCOMPARE(out.pixelColor(1, 0).red(), 0);
        QCOMPARE(out.pixelColor(1, 0).green(), 255);
        QCOMPARE(out.pixelColor(1, 0).blue(), 0);
    }
};

QTEST_MAIN(TestScreenGrab)
#include "tst_screengrab.moc"
