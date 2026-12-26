// The Home page: the two ways in (upload a screenshot, tap the map), the ring and map choices, the map panel
// with its legend, and the answer: the best spot, two alternatives, why, the odds by location and how often
// the predictor is right.
//
// A window that is wide enough shows the map on the left, always whole, and everything else in a column that
// scrolls beside it. A narrower one is a single scrolling column in reading order.
#pragma once

#include <array>

#include <QList>
#include <QStringList>
#include <QWidget>

class QBoxLayout;
class QButtonGroup;
class QLabel;
class QScrollArea;
class QStackedLayout;
class QVBoxLayout;

namespace rp {

class Badge;
class BarChart;
class Button;
class GameState;
class MapPictures;
class MapRenderer;
class MeterRow;
class RingCard;
class WarningPanel;

class HomePage : public QWidget {
    Q_OBJECT
public:
    HomePage(GameState* state, MapPictures* pictures, QWidget* parent = nullptr);

    MapRenderer* map() const { return map_; }
    bool isWide() const { return wide_; }

    // One line under the two buttons about a screenshot being read, or about what was wrong with it. Empty hides it.
    QString status() const;
    void setStatus(const QString& text, bool problem = false);
    // One line of small print that names the hotkeys. Empty hides it.
    void setHotkeyHint(const QString& hint);
    // While a screenshot is being read the upload button waits
    void setBusy(bool busy);
    // The card that asks whether a screenshot was read correctly: shown between the ring cards and the answer.
    // The page does not own it. Null takes the card off the page.
    void setConfirmCard(QWidget* card);
    void scrollToTop();
    QSize minimumSizeHint() const override;

signals:
    void uploadRequested();

protected:
    void resizeEvent(QResizeEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;

private:
    QWidget* buildHero();
    QWidget* buildCards();
    QWidget* buildStageTop();
    QWidget* buildStageBottom();
    QWidget* buildResults();
    void fit();
    void arrange(bool wide);
    void refresh();
    void rebuildMapButtons(const QStringList& names);
    void placeMapControls();
    void tapTheMap();

    GameState* state_;
    MapRenderer* map_ = nullptr;
    bool wide_ = false, arranged_ = false;

    // the blocks, which the two layouts order differently
    QWidget *hero_ = nullptr, *cards_ = nullptr, *confirm_ = nullptr, *stageTop_ = nullptr, *stageBottom_ = nullptr, *results_ = nullptr;
    WarningPanel* warning_ = nullptr;
    QVBoxLayout* confirmSlot_ = nullptr;

    // the two layouts
    QStackedLayout* stack_ = nullptr;
    QWidget *stageColumn_ = nullptr, *console_ = nullptr, *column_ = nullptr;
    QVBoxLayout *stageBox_ = nullptr, *consoleBox_ = nullptr, *columnBox_ = nullptr;
    QScrollArea *consoleScroll_ = nullptr, *columnScroll_ = nullptr;

    // hero
    QLabel *headline_ = nullptr, *statusText_ = nullptr, *hint_ = nullptr;
    QWidget* status_ = nullptr;
    Button *upload_ = nullptr, *tap_ = nullptr;
    bool statusProblem_ = false;

    // choices
    std::array<RingCard*, 3> ringCards_{};
    QButtonGroup *ringGroup_ = nullptr, *mapGroup_ = nullptr;
    QWidget* mapButtons_ = nullptr;
    QStringList mapNames_;

    // stage
    Button *zoom_ = nullptr, *undo_ = nullptr, *newGame_ = nullptr;
    QWidget* legend_ = nullptr;
    QLabel* instruction_ = nullptr;

    // the answer
    QWidget *spotBlock_ = nullptr, *alternatives_ = nullptr, *chartBlock_ = nullptr, *accuracyBlock_ = nullptr;
    QLabel *figure_ = nullptr, *place_ = nullptr, *offset_ = nullptr, *why_ = nullptr, *basis_ = nullptr, *accuracyTitle_ = nullptr, *accuracyNote_ = nullptr;
    struct Alternative { QWidget* box = nullptr; QLabel *line = nullptr, *offset = nullptr; };
    std::array<Alternative, 2> alternative_{};
    BarChart* chart_ = nullptr;
    MeterRow* meters_ = nullptr;
};

} // namespace rp
