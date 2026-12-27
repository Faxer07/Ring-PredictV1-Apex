// Taking a picture of the real desktop: what is painted on the screen has to be in the picture, whichever way it is
// taken. Needs a desktop, so CTest runs it on Windows only, and on the "windows" platform instead of the "offscreen" one.
#include <QtTest>

#include <array>
#include <cmath>
#include <random>

#include <QElapsedTimer>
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

// The share of a picture that agrees with what was painted. Where that is little, the log gets a map of it.
double agreement(const char* what, const QImage& got, const QImage& painted) {
    const int across = 48, down = 18;
    std::array<int, across * down> same{}, all{};
    int agreeing = 0, looked = 0;
    if (got.size() == painted.size()) {
        for (int y = 0; y < got.height(); y += 5) for (int x = 0; x < got.width(); x += 5) {
            const QColor p = got.pixelColor(x, y), q = painted.pixelColor(x, y);
            const bool agrees = std::abs(p.red() - q.red()) <= 8 && std::abs(p.green() - q.green()) <= 8 && std::abs(p.blue() - q.blue()) <= 8;
            const size_t cell = size_t(y * down / got.height() * across + x * across / got.width());
            same[cell] += agrees; all[cell]++;
            agreeing += agrees; looked++;
        }
    }
    const double share = looked ? double(agreeing) / looked : 0;
    if (share > .9) return share;
    qInfo().noquote() << what << "agrees by" << share << "| picture" << got.size() << (isOneColor(got) ? "in one color" : "with shapes in it") << "| painted" << painted.size();
    for (int y = 0; looked && y < down; y++) {
        QString line;
        for (int x = 0; x < across; x++) {
            const size_t cell = size_t(y * across + x);
            line += same[cell] * 10 >= all[cell] * 9 ? '#' : same[cell] * 10 >= all[cell] * 2 ? '+' : '.';
        }
        qInfo().noquote() << "   " << line;
    }
    return share;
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
        QString describe() const {
            QStringList screens;
            for (const QScreen* s : QGuiApplication::screens()) {
                const QRect r = s->geometry();
                screens << QStringLiteral("%1 %2x%3 at %4,%5 ratio %6").arg(s->name()).arg(r.width()).arg(r.height()).arg(r.x()).arg(r.y()).arg(s->devicePixelRatio());
            }
            return screens.join(QStringLiteral("; "));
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
        qInfo().noquote() << "Screens:" << stage.describe();
        ScreenGrabber grabber;
        ScreenGrab grab = grabber.grab({});
        QCOMPARE(grab.pictures.size(), QGuiApplication::screens().size());
        double share = agreement("The first picture", grab.pictures[stage.here], stage.window.image);
        QVERIFY2(share > .9, qPrintable(QString::number(share)));

        // The next picture shows what is there by then, and leaves out what it is told to
        stage.show(2);
        grab = grabber.grab({QRect(stage.screen->geometry().topLeft(), QSize(200, 100))});
        share = agreement("The picture after a change", grab.pictures[stage.here], stage.window.image);
        QVERIFY2(share > .85, qPrintable(QString::number(share)));
        QCOMPARE(grab.pictures[stage.here].pixelColor(50, 50).alpha(), 0);

        // Nothing has changed since: the picture is as good as before
        grab = grabber.grab({});
        share = agreement("The picture of an unchanged screen", grab.pictures[stage.here], stage.window.image);
        QVERIFY2(share > .9, qPrintable(QString::number(share)));
    }

    void theFrameOfTheGraphicsCardShowsTheScreen() {
        Stage stage;
        DesktopDuplication duplication;
        const auto look = [&](const char* what) {
            QElapsedTimer took;
            took.start();
            const QList<DesktopDuplication::Frame> frames = duplication.frames();
            qInfo().noquote() << what << "| Desktop Duplication:" << frames.size() << "of" << QGuiApplication::screens().size() << "screens in" << took.elapsed() << "ms." << duplication.trouble();
            // A PC may have no such frames; then the other way is all there is, and the test above speaks for it
            for (const DesktopDuplication::Frame& frame : frames) {
                if (frame.corner != stage.screen->geometry().topLeft()) continue;
                const double share = agreement(what, frame.picture, stage.window.image);
                QVERIFY2(share > .9, qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(what)).arg(share)));
            }
        };
        stage.show(3);
        look("The first frame");
        stage.show(4);
        look("After a change");
        look("Unchanged since");
        stage.show(5);
        look("After the next change");
    }
};

QTEST_MAIN(TestDesktop)
#include "tst_desktop.moc"
