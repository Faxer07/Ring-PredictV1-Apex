// The page for one location: "[Name] (on [MAP])", then COMMON ENDING ZONES, APPEARANCE FREQUENCY,
// PULL CENTER RELATION and RING TRANSITIONS, a card each. A wide window keeps a close-up of the map beside them.
#pragma once

#include <memory>

#include <QWidget>

#include "DataModels.h"

class QBoxLayout;
class QHBoxLayout;
class QLabel;
class QStackedLayout;
class QVBoxLayout;

namespace rp {

class Button;
class GameState;
class MapPictures;
class MapRenderer;
struct PoiCopy;

class PoiDetailPage : public QWidget {
    Q_OBJECT
public:
    PoiDetailPage(std::shared_ptr<const DataSet> data, MapPictures* pictures, QWidget* parent = nullptr);
    ~PoiDetailPage() override;

    // New data from disk: the location on show stays on show if it is still there
    void setData(std::shared_ptr<const DataSet> data);
    // False when there is no such location; the page then says so
    bool showPoi(const QString& map, const QString& poi);
    QString mapName() const { return map_; }
    QString poiName() const { return poi_; }

    // The predictor's answer for a Ring 2 centered on the location, and the picture of it
    const GameState* preview() const { return preview_.get(); }
    MapRenderer* map() const { return picture_; }
    bool isWide() const { return wide_; }

    QSize minimumSizeHint() const override { return {640, 480}; }

signals:
    void backRequested();

protected:
    void resizeEvent(QResizeEvent*) override;

private:
    void fill();
    void fit();
    void arrange(bool wide);

    std::shared_ptr<const DataSet> data_;
    std::unique_ptr<GameState> preview_;
    QString map_, poi_;
    bool wide_ = false, arranged_ = false, hasPicture_ = false;

    MapRenderer* picture_;
    QWidget* stage_;                   // the picture, its legend and a line about it
    QWidget* legend_;
    QLabel* about_;
    QWidget* header_;                  // BACK TO MAPS and the title
    QBoxLayout* headBox_;
    QLabel* title_;
    QWidget* body_;                    // the four sections, a card each
    QVBoxLayout* sections_;

    QStackedLayout* stack_;
    QVBoxLayout* headerBox_;           // where the header goes in a wide window
    QHBoxLayout *beside_, *consoleHolder_;
    QWidget* stageColumn_;
    QVBoxLayout *stageBox_, *consoleBox_, *columnBox_;
};

} // namespace rp
