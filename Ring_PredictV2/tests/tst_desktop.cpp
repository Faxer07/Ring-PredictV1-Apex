// Taking a picture of the real desktop: what is painted on the screen has to be in the picture, whichever way it is
// taken. Needs a desktop, so CTest runs it on Windows only, and on the "windows" platform instead of the "offscreen" one.
#include <QtTest>

#include <cmath>
#include <random>

#include <QGuiApplication>
#include <QPainter>
#include <QRasterWindow>
#include <QScreen>

#include "DesktopDuplication.h"
#include "ScreenGrab.h"

using namespace rp;

namespace {

// Something with shapes in it, different for every number
QImage scene(int number, QSize size) {
    QImage out(size, QImage::Format_RGB32);
    out.fill(QColor(24, 30, 36));
    QPainter p(&out);
    std::mt19937 random{unsigned(number)};
    const auto upTo = [&](int n) { return int(random() % unsigned(n)); };
    for (int i = 0; i < 80; i++) p.fillRect(upTo(size.width()), upTo(size.height()), 40 + upTo(200), 30 + upTo(120), QColor(upTo(256), upTo(256), upTo(256)));
    return out;
}

// The share of two pictures that agrees
double agreement(const QImage& a, const QImage& b) {
    if (a.size() != b.size()) return 0;
    int same = 0, all = 0;
    for (int y = 0; y < a.height(); y += 5) for (int x = 0; x < a.width(); x += 5) {
        const QColor p = a.pixelColor(x, y), q = b.pixelColor(x, y);
        same += std::abs(p.red() - q.red()) <= 8 && std::abs(p.green() - q.green()) <= 8 && std::abs(p.blue() - q.blue()) <= 8;
        all++;
    }
    return double(same) / all;
}

class Picture : public QRasterWindow {
public:
    QImage image;
    int paints = 0;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.drawImage(QRect(QPoint(), size()), image);
        paints++;
    }
};

} // namespace

class TestDesktop : public QObject {
    Q_OBJECT

    // A picture that fills the first screen, in front of everything. A taskbar or a notice may still lie over a part.
    struct Stage {
        Picture window;
        QScreen* screen = QGuiApplication::primaryScreen();
        const QSize pixels = (QSizeF(screen->size()) * screen->devicePixelRatio()).toSize();
        const int here = int(QGuiApplication::screens().indexOf(screen));

        Stage() {
            window.setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
            window.setGeometry(screen->geometry());
            window.image = scene(1, pixels);
            window.show();
            [&] { QVERIFY(QTest::qWaitForWindowExposed(&window)); }();
            show(1);
        }
        void show(int number) {
            window.image = scene(number, pixels);
            const int before = window.paints;
            window.update();
            [&] { QTRY_VERIFY(window.paints > before); }();
            QTest::qWait(400);                       // painted, and on the monitor
        }
    };

private slots:
    void whatIsOnTheScreenIsInThePicture() {
        Stage stage;
        ScreenGrabber grabber;
        ScreenGrab grab = grabber.grab({});
        QCOMPARE(grab.pictures.size(), QGuiApplication::screens().size());
        double share = agreement(grab.pictures[stage.here], stage.window.image);
        QVERIFY2(share > .9, qPrintable(QString::number(share)));

        // The next picture shows what is there by then, and leaves out what it is told to
        stage.show(2);
        grab = grabber.grab({QRect(stage.screen->geometry().topLeft(), QSize(200, 100))});
        share = agreement(grab.pictures[stage.here], stage.window.image);
        QVERIFY2(share > .85, qPrintable(QString::number(share)));
        QCOMPARE(grab.pictures[stage.here].pixelColor(50, 50).alpha(), 0);

        // Nothing has changed since: the picture is as good as before
        grab = grabber.grab({});
        share = agreement(grab.pictures[stage.here], stage.window.image);
        QVERIFY2(share > .9, qPrintable(QString::number(share)));
    }

    void theFrameOfTheGraphicsCardShowsTheScreen() {
        Stage stage;
        DesktopDuplication duplication;
        for (const int number : {3, 4}) {
            stage.show(number);
            const QList<DesktopDuplication::Frame> frames = duplication.frames();
            qInfo().noquote() << "Desktop Duplication:" << frames.size() << "of" << QGuiApplication::screens().size() << "screens." << duplication.trouble();
            // A PC may have no such frames; then the other way is all there is, and the test above speaks for it
            for (const DesktopDuplication::Frame& frame : frames) {
                if (frame.corner != stage.screen->geometry().topLeft()) continue;
                const double share = agreement(frame.picture, stage.window.image);
                QVERIFY2(share > .9, qPrintable(QString::number(share)));
            }
        }
    }
};

QTEST_MAIN(TestDesktop)
#include "tst_desktop.moc"
