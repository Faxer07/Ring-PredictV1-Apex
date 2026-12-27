// The Home page: the two ways in (upload a screenshot, tap the map), the ring and map choices, the map panel
// with its legend, and the answer: the best spot, two alternatives, why, the odds by location and how often
// the predictor is right.
//
// A wide window shows the map on the left, always whole, and the answer in a column beside it, which scrolls if it
// has to. The headline and the two buttons lie across the top; where that would leave the map small they go to the
// top of the answer's column. A narrow window is a single scrolling column in reading order.
#pragma once

#include <array>

#include <QList>
#include <QStringList>
#include <QWidget>

class QBoxLayout;
class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QScrollArea;
class QStackedLayout;
class QVBoxLayout;

namespace rp {

class BarChart;
class Button;
class Card;
class GameState;
class KeyHints;
class MapPictures;
class MapRenderer;
class MeterList;
class Notice;
class RingCard;
class RingGauge;
class WarningPanel;
struct KeyHint;

class HomePage : public QWidget {
    Q_OBJECT
public:
    HomePage(GameState* state, MapPictures* pictures, QWidget* parent = nullptr);

    MapRenderer* map() const { return map_; }
    bool isWide() const { return layout_ != Layout::Column; }    // the map stands beside the answer

    // One line about a screenshot being read, or about what was wrong with it. Empty hides it.
    QString status() const;
    void setStatus(const QString& text, bool problem = false);
    // The hotkeys that work, with `lead` saying when, and a sentence about those that do not
    void setHotkeyHints(const QString& lead, const QList<KeyHint>& hints, const QString& trouble = QString());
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
    enum class Layout { Column, Beside, Header };                // one column; map and answer; those under a header

    QWidget* buildHero();
    QWidget* buildCards();
    QWidget* buildStageTop();
    QWidget* buildStageBottom();
    QWidget* buildResults();
    void fit();
    void arrange(Layout layout);
    void refresh();
    void rebuildMapButtons(const QStringList& names);
    void placeMapControls();
    void tapTheMap();

    GameState* state_;
    MapRenderer* map_ = nullptr;
    Layout layout_ = Layout::Column;
    bool arranged_ = false;

    // the blocks, which the layouts order differently
    QWidget *hero_ = nullptr, *cards_ = nullptr, *confirm_ = nullptr, *stageTop_ = nullptr, *stageBottom_ = nullptr, *results_ = nullptr;
    Notice *hotkeyTrouble_ = nullptr, *status_ = nullptr;
    WarningPanel* warning_ = nullptr;
    QVBoxLayout* confirmSlot_ = nullptr;

    // where they go
    QStackedLayout* stack_ = nullptr;
    QWidget *stageColumn_ = nullptr, *console_ = nullptr, *column_ = nullptr;
    QVBoxLayout *headerBox_ = nullptr, *stageBox_ = nullptr, *consoleBox_ = nullptr, *columnBox_ = nullptr;
    QHBoxLayout *beside_ = nullptr, *consoleHolder_ = nullptr;
    QScrollArea *consoleScroll_ = nullptr, *columnScroll_ = nullptr;

    // hero: the headline and its line, and the two buttons and the hotkeys; side by side or one under the other
    QBoxLayout* heroBox_ = nullptr;
    QVBoxLayout* actionsBox_ = nullptr;
    QWidget *actions_ = nullptr, *buttons_ = nullptr;
    QLabel *headline_ = nullptr, *subtext_ = nullptr;
    KeyHints* keys_ = nullptr;
    Button *upload_ = nullptr, *tap_ = nullptr;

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
    Card *answer_ = nullptr, *odds_ = nullptr, *accuracy_ = nullptr;
    QWidget *spotBlock_ = nullptr, *alternatives_ = nullptr;
    RingGauge* gauge_ = nullptr;
    QLabel *place_ = nullptr, *offset_ = nullptr, *why_ = nullptr, *basis_ = nullptr, *accuracyNote_ = nullptr;
    struct Alternative { QWidget* box = nullptr; QLabel *line = nullptr, *offset = nullptr; };
    std::array<Alternative, 2> alternative_{};
    BarChart* chart_ = nullptr;
    MeterList* meters_ = nullptr;
};

} // namespace rp
