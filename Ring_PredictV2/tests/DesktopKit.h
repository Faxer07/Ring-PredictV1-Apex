// For the tests on the real desktop: a window that shows a picture, and how well a picture of the screen agrees with
// what was painted there.
#pragma once

#include <array>
#include <cmath>
#include <functional>

#include <QColor>
#include <QDebug>
#include <QImage>
#include <QPainter>
#include <QRasterWindow>
#include <QScreen>

#include "ScreenGrab.h"

namespace desktopkit {

inline QSize pixelsOf(const QScreen* screen) { return (QSizeF(screen->size()) * screen->devicePixelRatio()).toSize(); }

class Picture : public QRasterWindow {
public:
    QImage image;
    int paints = 0;
    std::function<void()> painted;     // called after every painting
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.drawImage(QRect(QPoint(), size()), image);
        p.end();
        paints++;
        if (painted) painted();
    }
};

// The share of a picture that agrees with what was painted. Where that is little, the log gets a map of it.
inline double agreement(const char* what, const QImage& got, const QImage& painted) {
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
    qInfo().noquote() << what << "agrees by" << share << "| picture" << got.size() << (rp::isOneColor(got) ? "in one color" : "with shapes in it") << "| painted" << painted.size();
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

} // namespace desktopkit
