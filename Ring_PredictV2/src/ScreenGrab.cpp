#include "ScreenGrab.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QTransform>

#include "DesktopDuplication.h"

namespace rp {

namespace {

int farthestApart(QRgb a, QRgb b) { return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))}); }

// How bright an ordinary picture is, 0 to 255, where a share of the most light it can give comes from it
const std::array<uchar, 4096>& brightness() {
    static const std::array<uchar, 4096> table = [] {
        std::array<uchar, 4096> out;
        for (size_t i = 0; i < out.size(); i++) {
            const double root = double(i) / double(out.size() - 1), light = root * root;      // steps of the square root: finer in the dark
            const double v = light <= .0031308 ? light * 12.92 : 1.055 * std::pow(light, 1 / 2.4) - .055;
            out[i] = uchar(std::clamp(std::lround(v * 255), 0l, 255l));
        }
        return out;
    }();
    return table;
}

} // namespace

// ---- What a picture is worth

bool isOneColor(const QImage& picture) {
    if (picture.isNull()) return false;
    const QImage image = picture.format() == QImage::Format_RGB32 || picture.format() == QImage::Format_ARGB32 ? picture : picture.convertToFormat(QImage::Format_ARGB32);
    const bool holes = image.format() == QImage::Format_ARGB32;
    bool any = false;
    QRgb first = 0;
    for (int y = 0; y < image.height(); y++) {
        const QRgb* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); x++) {
            if (holes && qAlpha(line[x]) == 0) continue;
            if (!any) { first = line[x]; any = true; }
            else if (farthestApart(first, line[x]) > 2) return false;
        }
    }
    return any;
}

bool looksTheSame(const QImage& a, const QImage& b) {
    if (a.isNull() || b.isNull() || a.size() != b.size()) return false;
    const QImage p = a.convertToFormat(QImage::Format_RGB32), q = b.convertToFormat(QImage::Format_RGB32);
    const int step = std::max(1, a.width() / 240);
    int all = 0, apart = 0;
    for (int y = step / 2; y < p.height(); y += step) {
        const QRgb *pl = reinterpret_cast<const QRgb*>(p.constScanLine(y)), *ql = reinterpret_cast<const QRgb*>(q.constScanLine(y));
        for (int x = step / 2; x < p.width(); x += step) {
            all++;
            apart += farthestApart(pl[x], ql[x]) > 12;
        }
    }
    return apart * 100 <= all;                     // a clock, a cursor
}

// ---- What a monitor hands over

QImage turned(const QImage& picture, int quarters) {
    return quarters % 4 == 0 ? picture : picture.transformed(QTransform().rotate(90 * quarters));
}

QImage fromLight(const qfloat16* pixels, QSize size, qsizetype bytesPerLine, double white) {
    QImage out(size, QImage::Format_RGB32);
    if (out.isNull()) return out;
    const auto row = [&](int y) { return reinterpret_cast<const qfloat16*>(reinterpret_cast<const char*>(pixels) + y * bytesPerLine); };
    std::vector<float> line(size_t(size.width()) * 4);

    if (white <= 0) {
        // The words and frames of a game's map are white, and little is brighter: the light that all but one in a
        // thousand pixels stay under. Never less than an ordinary screen's white, or a dark picture would be lit up.
        std::vector<float> brightest;
        const int step = std::max(1, size.width() / 480);
        for (int y = 0; y < size.height(); y += step) {
            qFloatFromFloat16(line.data(), row(y), qsizetype(line.size()));
            for (int x = 0; x < size.width(); x += step) {
                const float most = std::max({line[size_t(x) * 4], line[size_t(x) * 4 + 1], line[size_t(x) * 4 + 2]});
                if (std::isfinite(most)) brightest.push_back(most);
            }
        }
        white = 1;
        if (!brightest.empty()) {
            const auto nth = brightest.begin() + qsizetype(brightest.size() - 1 - brightest.size() / 1000);
            std::nth_element(brightest.begin(), nth, brightest.end());
            white = std::max(1.0, double(*nth));
        }
    }

    const std::array<uchar, 4096>& table = brightness();
    const auto channel = [&](float light) -> int {
        if (!(light > 0)) return 0;                // also for what is no number
        return table[size_t(std::lround(std::sqrt(std::min(1.0, light / white)) * double(table.size() - 1)))];
    };
    for (int y = 0; y < size.height(); y++) {
        qFloatFromFloat16(line.data(), row(y), qsizetype(line.size()));
        QRgb* to = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < size.width(); x++) to[x] = qRgb(channel(line[size_t(x) * 4]), channel(line[size_t(x) * 4 + 1]), channel(line[size_t(x) * 4 + 2]));
    }
    return out;
}

QImage blankOut(const QImage& picture, const QRect& screen, double ratio, const QList<QRect>& covered) {
    if (picture.isNull() || covered.isEmpty()) return picture;
    QImage out = picture.convertToFormat(QImage::Format_ARGB32);
    QPainter painter(&out);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    for (const QRect& window : covered) {
        const QRect shared = window.intersected(screen);
        if (!shared.isValid()) continue;
        const QRectF pixels((shared.x() - screen.x()) * ratio, (shared.y() - screen.y()) * ratio, shared.width() * ratio, shared.height() * ratio);
        painter.fillRect(pixels, Qt::transparent);
    }
    return out;
}

// ---- Both ways together

ScreenGrab chooseFrom(const QList<ScreenShots>& screens, const QList<QRect>& covered) {
    ScreenGrab out;
    bool more = false;
    for (const ScreenShots& s : screens) {
        const auto cut = [&](const QImage& picture) {
            return picture.isNull() || s.place.width() <= 0 ? picture : blankOut(picture, s.place, double(picture.width()) / s.place.width(), covered);
        };
        const bool shown = !s.shown.isNull() && !isOneColor(s.shown), copied = !s.copied.isNull() && !isOneColor(s.copied);
        out.pictures << cut(shown || (!copied && s.copied.isNull()) ? s.shown : s.copied);
        const bool second = shown && copied && !looksTheSame(s.shown, s.copied);
        out.others << (second ? cut(s.copied) : QImage());
        more = more || second;
    }
    if (!more) out.others.clear();
    return out;
}

ScreenGrabber::ScreenGrabber() = default;
ScreenGrabber::~ScreenGrabber() = default;

ScreenGrab ScreenGrabber::grab(const QList<QRect>& covered) {
    // The copy first: it is there at once, and the map may be closed again in a moment
    QList<ScreenShots> shots;
    for (QScreen* screen : QGuiApplication::screens()) {
        QImage copy = screen->grabWindow(0).toImage().convertToFormat(QImage::Format_RGB32);     // no transparency but our own
        copy.setDevicePixelRatio(1);
        shots << ScreenShots{screen->geometry(), QImage(), copy};
    }
    // Only Qt's "windows" platform shows its windows on the real desktop; the tests run on the "offscreen" one
    if (QGuiApplication::platformName() == QLatin1String("windows")) {
        if (!duplication_) duplication_ = std::make_unique<DesktopDuplication>();
        for (const DesktopDuplication::Frame& frame : duplication_->frames())
            for (ScreenShots& s : shots)
                if (s.place.topLeft() == frame.corner) s.shown = frame.picture;      // Qt keeps a screen's corner in the system's own units
    }
    return chooseFrom(shots, covered);
}

} // namespace rp
