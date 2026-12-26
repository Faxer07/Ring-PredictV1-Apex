#include "HomePage.h"

#include <QAccessible>
#include <QButtonGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedLayout>
#include <QVBoxLayout>

#include "GameState.h"
#include "MapRenderer.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kWideFrom = 1040;        // a narrower window is one scrolling column
const int kSmallestMap = 360;      // beside the answer the map is never smaller than this; else the column again
const int kMargin = 24, kGap = 12;
const int kColumn = 760;           // widest the single column gets
const int kConsole = 780;          // widest the answer's column gets: lines stay readable

QVBoxLayout* stacked(QWidget* w, int spacing = 0) {
    QVBoxLayout* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(spacing);
    return v;
}
QScrollArea* scroller(QWidget* content) {
    QScrollArea* area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy(Qt::NoFocus);
    area->setWidget(content);
    return area;
}
QWidget* legendEntry(Swatch::Kind kind, const QString& text) {
    QWidget* w = new QWidget;
    QHBoxLayout* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(7);
    h->addWidget(new Swatch(kind));
    h->addWidget(makeLabel(text, 13));
    return w;
}

// A line about a screenshot. A problem gets a red bar in front of it.
class StatusLine : public QWidget {
public:
    StatusLine() : text(makeLabel(QString(), 15, false, Tone::Primary, true)) {
        layout_ = new QHBoxLayout(this);
        layout_->addWidget(text);
        setProblem(false);
    }
    void setProblem(bool on) {
        problem_ = on;
        layout_->setContentsMargins(on ? 14 : 0, 16, 0, 0);
        update();
    }
    QLabel* text;

protected:
    void paintEvent(QPaintEvent*) override {
        if (problem_) QPainter(this).fillRect(QRect(0, 16, 4, height() - 16), colors().accent);
    }

private:
    QHBoxLayout* layout_;
    bool problem_ = false;
};

} // namespace

HomePage::HomePage(GameState* state, MapPictures* pictures, QWidget* parent) : QWidget(parent), state_(state) {
    map_ = new MapRenderer(state, pictures);
    hero_ = buildHero();
    cards_ = buildCards();
    stageTop_ = buildStageTop();
    stageBottom_ = buildStageBottom();
    results_ = buildResults();
    warning_ = new WarningPanel;
    confirm_ = new QWidget;
    confirmSlot_ = stacked(confirm_);
    confirm_->hide();                                            // until a screenshot has been read

    // wide: the map's column, and beside it a column that scrolls
    QWidget* beside = new QWidget;
    QHBoxLayout* across = new QHBoxLayout(beside);
    across->setContentsMargins(kMargin, 0, 0, 0);
    across->setSpacing(0);
    stageColumn_ = new QWidget;
    stageBox_ = stacked(stageColumn_, kGap);
    stageBox_->setContentsMargins(0, kMargin, 0, kMargin);
    stageBox_->addStretch(1);
    QWidget* consoleHolder = new QWidget;
    QHBoxLayout* hold = new QHBoxLayout(consoleHolder);
    hold->setContentsMargins(32, kMargin, kMargin, kMargin + 8);
    console_ = new QWidget;
    console_->setMaximumWidth(kConsole);
    consoleBox_ = stacked(console_, 24);
    consoleBox_->addStretch(1);
    hold->addWidget(console_, 100);
    hold->addStretch(1);
    consoleScroll_ = scroller(consoleHolder);
    across->addWidget(stageColumn_);
    across->addWidget(consoleScroll_, 1);

    // narrow: one column, in reading order
    QWidget* columnHolder = new QWidget;
    QHBoxLayout* center = new QHBoxLayout(columnHolder);
    center->setContentsMargins(16, 20, 16, 28);
    column_ = new QWidget;
    column_->setMaximumWidth(kColumn);
    columnBox_ = stacked(column_, 24);
    columnBox_->addStretch(1);
    center->addStretch(1);
    center->addWidget(column_, 100);
    center->addStretch(1);
    columnScroll_ = scroller(columnHolder);

    stack_ = new QStackedLayout(this);
    stack_->setContentsMargins(0, 0, 0, 0);
    stack_->addWidget(beside);
    stack_->addWidget(columnScroll_);

    connect(state_, &GameState::changed, this, &HomePage::refresh);
    connect(map_, &MapRenderer::zoomChanged, this, &HomePage::refresh);
    refresh();
    fit();
}

// ---- The blocks

QWidget* HomePage::buildHero() {
    QWidget* w = new QWidget;
    QVBoxLayout* v = stacked(w);
    headline_ = makeLabel(QStringLiteral("CALL THE LAST RING BEFORE IT CLOSES"), 44, true, Tone::Primary, true);
    headline_->setMaximumWidth(560);
    QLabel* subtext = makeLabel(QStringLiteral("UPLOAD A SCREENSHOT OF YOUR MAP, OR TAP THE MIDDLE OF YOUR NEWEST RING."), 15, false, Tone::Secondary, true);
    subtext->setMaximumWidth(640);
    upload_ = new Button(QStringLiteral("UPLOAD SCREENSHOT"), Button::Filled);
    tap_ = new Button(QStringLiteral("TAP THE MAP"), Button::Outlined);
    QHBoxLayout* row = new QHBoxLayout;
    row->setSpacing(kGap);
    row->addWidget(upload_);
    row->addWidget(tap_);
    row->addStretch(1);
    StatusLine* line = new StatusLine;
    status_ = line;
    statusText_ = line->text;
    status_->hide();
    hint_ = makeLabel(QString(), 13, false, Tone::Secondary, true);
    hint_->setContentsMargins(0, 14, 0, 0);
    hint_->setMaximumWidth(640);
    hint_->hide();
    v->addWidget(headline_);
    v->addSpacing(12);
    v->addWidget(subtext);
    v->addSpacing(22);
    v->addLayout(row);
    v->addWidget(status_);
    v->addWidget(hint_);
    connect(upload_, &Button::clicked, this, &HomePage::uploadRequested);
    connect(tap_, &Button::clicked, this, &HomePage::tapTheMap);
    return w;
}

QWidget* HomePage::buildCards() {
    QWidget* w = new QWidget;
    QHBoxLayout* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(kGap);
    ringGroup_ = new QButtonGroup(this);
    for (int n = 2; n <= 4; n++) {
        RingCard* card = new RingCard(n);
        ringCards_[size_t(n) - 2] = card;
        ringGroup_->addButton(card, n);
        h->addWidget(card, 1);
        connect(card, &RingCard::clicked, this, [this, n] { state_->setStage(n); });
    }
    w->setAccessibleName(QStringLiteral("Which ring you are placing"));
    return w;
}

QWidget* HomePage::buildStageTop() {
    QWidget* w = new QWidget;
    QVBoxLayout* v = stacked(w, kGap);
    mapButtons_ = new QWidget;
    mapButtons_->setAccessibleName(QStringLiteral("Map"));
    stacked(mapButtons_, 8);
    mapGroup_ = new QButtonGroup(this);
    legend_ = new QWidget;
    FlowLayout* flow = new FlowLayout(legend_, 18, 6);
    flow->addWidget(makeLabel(QStringLiteral("WHERE IT SHOULD END"), 13, true));
    flow->addWidget(legendEntry(Swatch::Half, QStringLiteral("HALF OF GAMES END HERE")));
    flow->addWidget(legendEntry(Swatch::Most, QStringLiteral("8 IN 10 END IN HERE")));
    v->addWidget(mapButtons_);
    v->addWidget(map_);
    v->addWidget(legend_);

    zoom_ = new Button(QStringLiteral("ZOOM OUT"), Button::OnMap, map_);
    zoom_->setFixedSize(zoom_->sizeHint());                      // wide enough for either wording
    zoom_->setText(QStringLiteral("ZOOM IN"));
    undo_ = new Button(QStringLiteral("UNDO"), Button::OnMap, map_);
    undo_->setFixedSize(undo_->sizeHint());
    map_->installEventFilter(this);
    connect(zoom_, &Button::clicked, map_, &MapRenderer::toggleZoom);
    connect(undo_, &Button::clicked, state_, &GameState::undo);
    return w;
}

QWidget* HomePage::buildStageBottom() {
    QWidget* w = new QWidget;
    QHBoxLayout* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(16);
    instruction_ = makeLabel(QString(), 15, false, Tone::Primary, true);
    newGame_ = new Button(QStringLiteral("NEW GAME"), Button::Outlined);
    h->addWidget(instruction_, 1);
    h->addWidget(newGame_, 0, Qt::AlignTop);
    connect(newGame_, &Button::clicked, state_, &GameState::newGame);
    return w;
}

QWidget* HomePage::buildResults() {
    QWidget* w = new QWidget;
    QVBoxLayout* v = stacked(w);

    // the best spot: its odds, as big as anything on the page gets
    spotBlock_ = new QWidget;
    QVBoxLayout* spot = stacked(spotBlock_);
    QHBoxLayout* top = new QHBoxLayout;
    top->setSpacing(18);
    figure_ = makeLabel(QString(), 96, true);
    top->addWidget(figure_);
    top->addWidget(new Badge(1, 40), 0, Qt::AlignVCenter);
    top->addStretch(1);
    place_ = makeLabel(QString(), 34, true, Tone::Primary, true);
    offset_ = makeLabel(QString(), 15, false, Tone::Primary, true);
    spot->addLayout(top);
    spot->addWidget(place_);
    spot->addSpacing(8);
    spot->addWidget(offset_);

    // the two next best
    alternatives_ = new QWidget;
    QHBoxLayout* others = new QHBoxLayout(alternatives_);
    others->setContentsMargins(0, 24, 0, 0);
    others->setSpacing(24);
    for (int i = 0; i < 2; i++) {
        Alternative& a = alternative_[size_t(i)];
        a.box = new QWidget;
        QHBoxLayout* h = new QHBoxLayout(a.box);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(12);
        h->addWidget(new Badge(i + 2, 28), 0, Qt::AlignTop);
        QVBoxLayout* words = new QVBoxLayout;
        words->setSpacing(4);
        a.line = makeLabel(QString(), 18, true, Tone::Primary, true);
        a.offset = makeLabel(QString(), 13, false, Tone::Secondary, true);
        words->addWidget(a.line);
        words->addWidget(a.offset);
        words->addStretch(1);
        h->addLayout(words, 1);
        others->addWidget(a.box, 1);
    }
    spot->addWidget(alternatives_);
    v->addWidget(spotBlock_);

    why_ = makeLabel(QString(), 15, false, Tone::Primary, true);
    why_->setContentsMargins(0, 24, 0, 0);
    why_->setMaximumWidth(660);
    basis_ = makeLabel(QString(), 13, false, Tone::Secondary, true);
    basis_->setContentsMargins(0, 10, 0, 0);
    basis_->setMaximumWidth(700);
    v->addWidget(why_);
    v->addWidget(basis_);

    chartBlock_ = new QWidget;
    QVBoxLayout* odds = stacked(chartBlock_, 8);
    odds->setContentsMargins(0, 32, 0, 0);
    odds->addWidget(makeLabel(QStringLiteral("ODDS BY LOCATION"), 13, true));
    chart_ = new BarChart;
    odds->addWidget(chart_);
    v->addWidget(chartBlock_);

    accuracyBlock_ = new QWidget;
    QVBoxLayout* record = stacked(accuracyBlock_);
    record->setContentsMargins(0, 36, 0, 0);
    accuracyTitle_ = makeLabel(QString(), 24, true, Tone::Primary, true);
    meters_ = new MeterRow;
    accuracyNote_ = makeLabel(QString(), 13, false, Tone::Secondary, true);
    accuracyNote_->setMaximumWidth(700);
    record->addWidget(accuracyTitle_);
    record->addSpacing(18);
    record->addWidget(meters_);
    record->addSpacing(14);
    record->addWidget(accuracyNote_);
    v->addWidget(accuracyBlock_);
    return w;
}

void HomePage::rebuildMapButtons(const QStringList& names) {
    mapNames_ = names;
    QVBoxLayout* rows = static_cast<QVBoxLayout*>(mapButtons_->layout());
    for (QAbstractButton* old : mapGroup_->buttons()) { mapGroup_->removeButton(old); delete old; }
    while (QLayoutItem* item = rows->takeAt(0)) delete item;
    // two rows: three and two for the five maps
    const int count = int(names.size()), first = std::max(3, (count + 1) / 2);
    QHBoxLayout* row = nullptr;
    for (int i = 0; i < count; i++) {
        if (i == 0 || i == first) {
            row = new QHBoxLayout;
            row->setSpacing(8);
            rows->addLayout(row);
        }
        Button* button = new Button(names[i], Button::Choice);
        button->setCompact(true);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        mapGroup_->addButton(button, i);
        row->addWidget(button, 1);
        connect(button, &Button::clicked, this, [this, i] { state_->setMap(i); });
    }
    mapButtons_->setVisible(count > 0);
}

// ---- Layout

void HomePage::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    fit();
}

void HomePage::fit() {
    // how big can the map be beside the answer, all of it on screen with its buttons and legend?
    int side = 0;
    if (width() >= kWideFrom) {
        const int most = std::min(int(width() * .56), width() - kMargin - 32 - kMargin - 440);
        side = most;
        for (int pass = 0; pass < 3 && side > 0; pass++) {
            const int around = mapButtons_->sizeHint().height() + legend_->heightForWidth(side) + stageBottom_->heightForWidth(side) + 3 * kGap + 2 * kMargin;
            side = std::min(most, height() - around);
        }
    }
    const bool wide = side >= kSmallestMap;
    if (wide != wide_ || !arranged_) arrange(wide);
    if (wide_) {
        stageColumn_->setFixedWidth(side);
        map_->setFixedSize(side, side);
    }
    const QFont headline = Theme::font(width() < 640 ? 34 : 44, true);
    if (headline_->font() != headline) headline_->setFont(headline);
    placeMapControls();
}

void HomePage::arrange(bool wide) {
    wide_ = wide;
    arranged_ = true;
    QList<QWidget*> shown;
    if (wide) {
        stageBox_->insertWidget(0, stageTop_);
        stageBox_->insertWidget(1, stageBottom_);
        int i = 0;
        for (QWidget* w : {hero_, cards_, confirm_, static_cast<QWidget*>(warning_), results_}) consoleBox_->insertWidget(i++, w);
    } else {
        stageColumn_->setMinimumWidth(0);
        stageColumn_->setMaximumWidth(QWIDGETSIZE_MAX);
        map_->setMinimumSize(0, 0);
        map_->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        int i = 0;
        for (QWidget* w : {hero_, cards_, confirm_, stageTop_, static_cast<QWidget*>(warning_), stageBottom_, results_}) columnBox_->insertWidget(i++, w);
    }
    // moving a block to another parent hides it; the warning and the screenshot card decide for themselves
    for (QWidget* w : {hero_, cards_, stageTop_, stageBottom_, results_}) w->show();
    map_->setWheelZooms(wide);                                   // in the column the wheel scrolls the page
    stack_->setCurrentIndex(wide ? 0 : 1);
}

QSize HomePage::minimumSizeHint() const { return {640, 480}; }

bool HomePage::eventFilter(QObject* watched, QEvent* e) {
    if (watched == map_ && e->type() == QEvent::Resize) placeMapControls();
    return QWidget::eventFilter(watched, e);
}

void HomePage::placeMapControls() {
    const int inset = 20;
    zoom_->move(inset, map_->height() - inset - zoom_->height());
    undo_->move(map_->width() - inset - undo_->width(), map_->height() - inset - undo_->height());
    QList<QRectF> covered;
    for (const Button* b : {zoom_, undo_}) if (!b->isHidden()) covered << QRectF(b->geometry()).adjusted(-6, -6, 6, 6);
    map_->setCoveredAreas(covered);
}

void HomePage::setConfirmCard(QWidget* card) {
    while (QLayoutItem* item = confirmSlot_->takeAt(0)) { if (item->widget()) item->widget()->setParent(nullptr); delete item; }
    if (card) confirmSlot_->addWidget(card);
    confirm_->setVisible(card != nullptr);
    if (card) scrollToTop();
}

void HomePage::scrollToTop() {
    consoleScroll_->verticalScrollBar()->setValue(0);
    columnScroll_->verticalScrollBar()->setValue(0);
}

// ---- Following the session

void HomePage::refresh() {
    const std::shared_ptr<const DataSet> data = state_->data();
    QStringList names;
    for (const MapInfo& m : data->maps) names << QString::fromStdString(m.name).toUpper();
    if (names != mapNames_ || mapGroup_->buttons().size() != names.size()) rebuildMapButtons(names);
    if (QAbstractButton* chosen = mapGroup_->button(state_->mapIndex())) chosen->setChecked(true);

    const bool none = !state_->map();
    for (RingCard* card : ringCards_) {
        const int n = card->ring();
        if (n == state_->stage()) card->setChecked(true);
        card->setCaption(state_->ringCaption(n));
        card->setPlaced(state_->ring(n).has_value());
        card->setEnabled(!none);
    }

    const bool near = map_->isZoomedIn();
    zoom_->setVisible(map_->canZoom());
    zoom_->setText(near ? QStringLiteral("ZOOM OUT") : QStringLiteral("ZOOM IN"));
    undo_->setVisible(state_->canUndo());
    placeMapControls();
    newGame_->setEnabled(state_->hasPlacedRings());
    instruction_->setText(state_->instruction(near));
    legend_->setVisible(!none);

    const Results& r = state_->results();
    warning_->setText(r.warning);
    const bool odds = r.hasPrediction && !r.spots.isEmpty();
    spotBlock_->setVisible(odds);
    if (odds) {
        const SpotLine& best = r.spots.first();
        figure_->setText(best.percent);
        place_->setText(best.location);
        offset_->setText(best.offset);
        QStringList said{QStringLiteral("Spot 1: %1, %2, %3").arg(best.percent, best.location, best.offset)};
        for (int i = 0; i < 2; i++) {
            const Alternative& a = alternative_[size_t(i)];
            const bool has = r.spots.size() > i + 1;
            a.box->setVisible(has);
            if (!has) continue;
            const SpotLine& s = r.spots[i + 1];
            a.line->setText(s.line);
            a.offset->setText(s.offset);
            said << QStringLiteral("Spot %1: %2, %3, %4").arg(i + 2).arg(s.percent, s.location, s.offset);
        }
        alternatives_->setVisible(r.spots.size() > 1);
        spotBlock_->setAccessibleName(said.join(QStringLiteral(". ")));
    }
    why_->setText(r.explanation);
    why_->setVisible(!r.explanation.isEmpty());
    basis_->setText(r.basis);
    basis_->setVisible(!r.basis.isEmpty());
    chart_->setBars(odds ? r.histogram : QList<Bar>());
    chartBlock_->setVisible(odds && !r.histogram.isEmpty());
    accuracyBlock_->setVisible(!none);
    accuracyTitle_->setText(r.accuracyHeading);
    meters_->setMeters(r.accuracy, 2);                           // the third figure is the one to beat: guessing the middle
    meters_->setVisible(!r.accuracy.isEmpty());
    accuracyNote_->setText(r.accuracyNote);
}

void HomePage::tapTheMap() {
    const bool keys = window()->testAttribute(Qt::WA_KeyboardFocusChange);
    if (!wide_) columnScroll_->ensureWidgetVisible(map_, 0, 24);
    map_->setFocus(keys ? Qt::ShortcutFocusReason : Qt::OtherFocusReason);
    map_->pulse();
}

// ---- The line under the two buttons

QString HomePage::status() const { return statusText_->text(); }

void HomePage::setStatus(const QString& text, bool problem) {
    const bool differs = text != statusText_->text();
    statusText_->setText(text);
    static_cast<StatusLine*>(status_)->setProblem(problem);
    status_->setVisible(!text.isEmpty());
    statusProblem_ = problem;
    if (differs && !text.isEmpty()) {
        QAccessibleEvent said(statusText_, QAccessible::Alert);
        QAccessible::updateAccessibility(&said);
    }
}

void HomePage::setHotkeyHint(const QString& hint) {
    hint_->setText(hint);
    hint_->setVisible(!hint.isEmpty());
}

void HomePage::setBusy(bool busy) { upload_->setEnabled(!busy); }

} // namespace rp
