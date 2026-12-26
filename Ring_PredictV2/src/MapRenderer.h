// The map panel: the game's map picture with the player's rings on it, where the last ring is likely to close,
// the three numbered spots, place names, a scale bar and corner brackets. Taps, drags and keys place and move the
// ring being placed; it zooms between the whole map and a close view of that ring.
//
// The drawing and the handling are Ring Predictor V1's (the canvas code in index.html), in red.
#pragma once

#include <optional>

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>

#include "GameState.h"

namespace rp {

class MapPictures;

class MapRenderer : public QWidget {
    Q_OBJECT
public:
    // The part of the map on show: its middle, and how many meters fit across the panel's shorter side
    struct View {
        double x = 0, y = 0, span = 1;
        bool operator==(const View&) const = default;
    };

    MapRenderer(GameState* state, MapPictures* pictures, QWidget* parent = nullptr);

    View view() const { return view_; }
    QPointF toWidget(double x, double y) const;        // meters on the map -> pixels in the panel
    Point toMap(const QPointF& p) const;               // and back

    // Zoomed in means: close up on the ring being placed, which then stays in the middle while the map is dragged
    bool canZoom() const;
    bool isZoomedIn() const { return near_; }
    void setZoomedIn(bool on);
    void toggleZoom() { setZoomedIn(!near_); }

    QString scaleLabel() const;                        // "250 M" on the whole map
    static int scaleUnit(double span);                 // meters the scale bar stands for at a view this wide
    static QStringList splitName(const QString& name); // a long place name on two lines

    // Off: the panel is a picture. It takes no clicks, keys or keyboard focus, and the wheel scrolls the page behind it.
    void setInteractive(bool on);
    void pulse();                                      // a short flash of the frame, to show where to tap
    void setAnimated(bool on) { animated_ = on; }      // off: views change at once
    void setPicturesShown(bool on);                    // off: the map is drawn from its locations' outlines alone
    void setWheelZooms(bool on) { wheelZooms_ = on; }  // off where the panel sits in a page that scrolls
    // Parts of the panel that buttons cover, so that no place name is written under them
    void setCoveredAreas(const QList<QRectF>& areas);

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return w; }
    QSize sizeHint() const override { return {640, 640}; }
    QSize minimumSizeHint() const override { return {260, 260}; }

signals:
    void zoomChanged(bool zoomedIn);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void focusInEvent(QFocusEvent*) override;
    void focusOutEvent(QFocusEvent*) override;

private:
    View home() const;
    void glideTo(const View& to);
    void onStateChanged();
    void applyDrag();
    void describe();
    void pointer();
    double side() const { return std::max(1, std::min(width(), height())); }
    const QPainterPath& lettering(const QString& text, int pixels, bool bold);

    GameState* state_;
    MapPictures* pictures_;
    View view_, from_, to_;
    QVariantAnimation glide_, pulse_;
    bool near_ = false, announced_ = false, wasExample_ = true, animated_ = true, picturesShown_ = true, wheelZooms_ = true, interactive_ = true;
    QString shownMap_;

    struct Grab {
        bool active = false, drags = false, moved = false;
        QPointF press, last;
        Point from;
        int ring = 2;
    } grab_;
    bool dragWaiting_ = false;
    QTimer dragTimer_;
    QElapsedTimer sinceDrag_, sinceTap_, sinceKey_;
    std::optional<GameState::Ring> nudged_;            // where the arrow keys last left the ring

    QPainterPath most_, half_;                         // where 8 in 10 and half of the games end, in meters
    QList<QRectF> covered_;
    QHash<QString, QPainterPath> letters_;
};

} // namespace rp
