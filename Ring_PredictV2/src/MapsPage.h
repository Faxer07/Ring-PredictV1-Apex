// The Maps page: every map as a card that opens to the list of its locations. Picking a location asks for its page.
#pragma once

#include <memory>

#include <QAbstractButton>
#include <QImage>
#include <QList>
#include <QWidget>

#include "DataModels.h"

class QLabel;
class QVBoxLayout;

namespace rp {

class MapPictures;

// One location in a map's list: its name, how often games end there, and a thin bar as long as that share
class PoiRow : public QAbstractButton {
    Q_OBJECT
public:
    // fill: the bar's length as a part of its track, 0 to 1. Negative when nothing was measured.
    PoiRow(const QString& name, const QString& figure, double fill, QWidget* parent = nullptr);

    QString figure() const { return figure_; }         // "16.7%", or "N/A (PLACEHOLDER)"
    QRectF trackRect() const;
    QRectF barRect() const;                            // empty when nothing was measured

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;

private:
    QString figure_;
    double fill_;
};

class MapCard : public QWidget {
    Q_OBJECT
public:
    MapCard(const DataSet& data, int mapIndex, MapPictures* pictures, QWidget* parent = nullptr);

    QString mapName() const { return name_; }
    QString summary() const { return summary_; }       // "20 locations, 4,022 recorded games"
    // The top of the card: the map's name and the expand control, as one button
    QAbstractButton* header() const { return header_; }
    QList<PoiRow*> rows() const { return rows_; }      // in alphabetical order
    bool isExpanded() const;
    void setExpanded(bool on);
    void setThumbnailShown(bool on);

signals:
    void poiChosen(const QString& poi);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QString name_, summary_;
    QAbstractButton* header_;
    QWidget* body_;
    QList<PoiRow*> rows_;
};

class MapsPage : public QWidget {
    Q_OBJECT
public:
    MapsPage(std::shared_ptr<const DataSet> data, MapPictures* pictures, QWidget* parent = nullptr);

    // New data from disk: the cards are made again; those that were open stay open
    void setData(std::shared_ptr<const DataSet> data);
    QList<MapCard*> cards() const { return cards_; }
    MapCard* card(const QString& map) const;           // null when there is no such map
    void setThumbnailsShown(bool on);                  // off: no map art, for checking the app's own colors

signals:
    void poiChosen(const QString& map, const QString& poi);

private:
    void rebuild();

    std::shared_ptr<const DataSet> data_;
    MapPictures* pictures_;
    QVBoxLayout* list_;
    QLabel* empty_;
    QList<MapCard*> cards_;
    bool thumbnails_ = true;
};

} // namespace rp
