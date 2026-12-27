#include "HomePage.h"

#include <QButtonGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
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
const int kSmallestMap = 280;      // beside the answer the map is never smaller than this; else the column again
const int kMapUnderHeader = 480;   // and a header may not press it below this
const int kMargin = 24, kGap = 16;
const int kBetween = 28;           // from the map to the answer
const int kColumn = 760;           // widest the single column gets
const int kConsole = 860;          // widest the answer's column gets: lines stay readable
const int kLeastConsole = 440;
const int kHeaderGap = 18;         // under the header
const int kBetweenActions = 40;    // from the headline to the buttons beside it
const int kHeadline = 44, kSmallHeadline = 34;
const int kUnderHeadline = 4;
const int kGauge = 164, kAlternative = 170;
const int kMostForAName = 160;     // on a map's button: a longer name is cut short there

const QString kHeadlineText = QStringLiteral("CALL THE LAST RING BEFORE IT CLOSES");


// The headline as big as one line of this width allows. Where not even the smallest fits it takes two.
QFont headlineFor(int width) {
    for (int pixels = kHeadline; pixels >= kSmallHeadline; pixels--)
        if (QFontMetrics(Theme::display(pixels)).horizontalAdvance(kHeadlineText) + 2 <= width) return Theme::display(pixels);
    return Theme::display(kSmallHeadline);
}

} // namespace

HomePage::HomePage(GameState* state, MapPictures* pictures, QWidget* parent) : QWidget(parent), state_(state) {
    map_ = new MapRenderer(state, pictures);
    hero_ = buildHero();
    cards_ = buildCards();
    stageTop_ = buildStageTop();
    stageBottom_ = buildStageBottom();
    results_ = buildResults();
    hotkeyTrouble_ = new Notice;
    status_ = new Notice;
    warning_ = new WarningPanel;
    confirm_ = new QWidget;
    confirmSlot_ = stacked(confirm_);
    confirm_->hide();                                            // until a screenshot has been read

    // wide: a place for the header, and under it the map's column beside a column that scrolls
    QWidget* wide = new QWidget;
    QVBoxLayout* page = stacked(wide);
    headerBox_ = new QVBoxLayout;
    beside_ = new QHBoxLayout;
    beside_->setSpacing(0);
    page->addLayout(headerBox_);
    page->addLayout(beside_, 1);
    stageColumn_ = new QWidget;
    stageBox_ = stacked(stageColumn_, kGap);
    stageBox_->addStretch(1);
    QWidget* holder = new QWidget;
    consoleHolder_ = new QHBoxLayout(holder);
    console_ = new QWidget;
    consoleBox_ = stacked(console_, kGap);
    consoleBox_->addStretch(1);
    consoleHolder_->addWidget(console_);
    consoleScroll_ = scroller(holder);
    beside_->addWidget(stageColumn_);
    beside_->addWidget(consoleScroll_, 1);

    // narrow: one column, in reading order
    column_ = new QWidget;
    columnBox_ = stacked(column_, 20);
    columnBox_->addStretch(1);
    columnScroll_ = columnScroller(column_, kColumn, 20, 28);

    stack_ = new QStackedLayout(this);
    stack_->setContentsMargins(0, 0, 0, 0);
    stack_->addWidget(wide);
    stack_->addWidget(columnScroll_);

    connect(state_, &GameState::changed, this, &HomePage::refresh);
    connect(map_, &MapRenderer::zoomChanged, this, &HomePage::refresh);
    refresh();
    fit();
}

// ---- The blocks

QWidget* HomePage::buildHero() {
    QWidget* w = new QWidget;
    heroBox_ = new QBoxLayout(QBoxLayout::TopToBottom, w);
    heroBox_->setContentsMargins(0, 0, 0, 0);

    QWidget* words = new QWidget;
    QVBoxLayout* down = stacked(words, kUnderHeadline);
    headline_ = makeHeading(kHeadlineText, kHeadline, Tone::Primary, true);
    subtext_ = makeHeading(QStringLiteral("UPLOAD A SCREENSHOT OF YOUR MAP, OR TAP THE MIDDLE OF YOUR NEWEST RING."), 15, Tone::Secondary, true);
    down->addWidget(headline_);
    down->addWidget(subtext_);
    down->addStretch(1);

    actions_ = new QWidget;
    actionsBox_ = stacked(actions_, 10);
    buttons_ = new QWidget;
    QHBoxLayout* row = new QHBoxLayout(buttons_);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(12);
    upload_ = new Button(QStringLiteral("UPLOAD SCREENSHOT"), Button::Filled);
    tap_ = new Button(QStringLiteral("TAP THE MAP"), Button::Outlined);
    row->addWidget(upload_);
    row->addWidget(tap_);
    keys_ = new KeyHints;
    keys_->hide();
    actionsBox_->addWidget(buttons_);
    actionsBox_->addWidget(keys_);
    actionsBox_->addStretch(1);

    heroBox_->addWidget(words, 1);
    heroBox_->addWidget(actions_);
    connect(upload_, &Button::clicked, this, &HomePage::uploadRequested);
    connect(tap_, &Button::clicked, this, &HomePage::tapTheMap);
    return w;
}

QWidget* HomePage::buildCards() {
    QWidget* w = new QWidget;
    QHBoxLayout* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(12);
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
    legend_ = makeLegend();
    v->addWidget(mapButtons_);
    v->addWidget(map_);
    v->addWidget(legend_);

    zoom_ = new Button(QStringLiteral("ZOOM OUT"), Button::OnMap, map_);
    zoom_->setCompact(true);
    zoom_->setFixedSize(zoom_->sizeHint());                      // wide enough for either wording
    zoom_->setText(QStringLiteral("ZOOM IN"));
    undo_ = new Button(QStringLiteral("UNDO"), Button::OnMap, map_);
    undo_->setCompact(true);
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
    instruction_ = makeHeading(QString(), 15, Tone::Primary, true);
    newGame_ = new Button(QStringLiteral("NEW GAME"), Button::Quiet);
    newGame_->setCompact(true);
    h->addWidget(instruction_, 1);
    h->addWidget(newGame_, 0, Qt::AlignVCenter);
    connect(newGame_, &Button::clicked, state_, &GameState::newGame);
    return w;
}

QWidget* HomePage::buildResults() {
    QWidget* w = new QWidget;
    QVBoxLayout* v = stacked(w, kGap);

    // the best spot: a ring that has closed as far as its odds, its name, and the two next best
    answer_ = new Card;
    spotBlock_ = new QWidget;
    QHBoxLayout* across = new QHBoxLayout(spotBlock_);
    across->setContentsMargins(0, 0, 0, 0);
    across->setSpacing(24);
    gauge_ = new RingGauge(kGauge);
    across->addWidget(gauge_, 0, Qt::AlignTop);
    QVBoxLayout* words = new QVBoxLayout;
    words->setSpacing(0);
    QHBoxLayout* name = new QHBoxLayout;
    name->setSpacing(12);
    place_ = makeHeading(QString(), 30, Tone::Primary, true);
    name->addWidget(new Badge(1, 30), 0, Qt::AlignVCenter);
    name->addWidget(place_, 1);
    offset_ = makeHeading(QString(), 16, Tone::Secondary, true);
    words->addStretch(1);
    words->addLayout(name);
    words->addSpacing(2);
    words->addWidget(offset_);

    alternatives_ = new QWidget;
    QVBoxLayout* next = stacked(alternatives_, 14);
    next->setContentsMargins(0, 14, 0, 0);
    next->addWidget(new Rule);
    QWidget* pairOfSpots = new QWidget;
    ColumnsLayout* others = new ColumnsLayout(pairOfSpots, kAlternative, 20, 12);
    for (int i = 0; i < 2; i++) {
        Alternative& a = alternative_[size_t(i)];
        a.box = new QWidget;
        QHBoxLayout* h = new QHBoxLayout(a.box);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(10);
        h->addWidget(new Badge(i + 2, 22), 0, Qt::AlignTop);
        QVBoxLayout* lines = new QVBoxLayout;
        lines->setSpacing(1);
        a.line = makeHeading(QString(), 17, Tone::Primary, true);
        a.offset = makeHeading(QString(), 13, Tone::Secondary, true);
        lines->addWidget(a.line);
        lines->addWidget(a.offset);
        lines->addStretch(1);
        h->addLayout(lines, 1);
        others->addWidget(a.box);
    }
    next->addWidget(pairOfSpots);
    words->addWidget(alternatives_);
    words->addStretch(1);
    across->addLayout(words, 1);

    why_ = makeLabel(QString(), 15, false, Tone::Primary, true);
    basis_ = makeHeading(QString(), 13, Tone::Secondary, true);
    answer_->inside()->setSpacing(0);
    answer_->inside()->addWidget(spotBlock_);
    answer_->inside()->addWidget(why_);
    answer_->inside()->addWidget(basis_);
    v->addWidget(answer_);

    // the odds by location, and beside them how far the predictor can be trusted
    QWidget* pair = new QWidget;
    ColumnsLayout* columns = new ColumnsLayout(pair, 300, kGap, kGap);
    columns->setMostColumns(2);
    odds_ = new Card(QStringLiteral("ODDS BY LOCATION"));
    chart_ = new BarChart;
    odds_->inside()->addWidget(chart_);
    accuracy_ = new Card;
    meters_ = new MeterList;
    accuracyNote_ = makeLabel(QString(), 13, false, Tone::Secondary, true);
    accuracy_->inside()->setSpacing(14);
    accuracy_->inside()->addWidget(meters_);
    accuracy_->inside()->addWidget(accuracyNote_);
    for (Card* card : {odds_, accuracy_}) {
        card->inside()->addStretch(1);                           // side by side they are equally tall
        columns->addWidget(card);
    }
    v->addWidget(pair);
    return w;
}

void HomePage::rebuildMapButtons(const QStringList& names) {
    mapNames_ = names;
    QVBoxLayout* rows = static_cast<QVBoxLayout*>(mapButtons_->layout());
    for (QAbstractButton* old : mapGroup_->buttons()) { mapGroup_->removeButton(old); delete old; }
    while (QLayoutItem* item = rows->takeAt(0)) delete item;
    // two rows: three and two for the five maps. With more than eight maps there are more rows.
    const int count = int(names.size()), inARow = std::clamp((count + 1) / 2, 3, 4);
    QHBoxLayout* row = nullptr;
    for (int i = 0; i < count; i++) {
        if (i % inARow == 0) {
            row = new QHBoxLayout;
            row->setSpacing(8);
            rows->addLayout(row);
        }
        Button* button = new Button(names[i], Button::Choice);
        button->setCompact(true);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);                     // all equally wide,
        button->setMinimumWidth(std::min(button->minimumSizeHint().width(), kMostForAName));  // but none too narrow for its name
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
    // the answer's column is never narrower than the three ring cards side by side
    const int leastConsole = std::max(kLeastConsole, cards_->minimumSizeHint().width() + consoleScroll_->verticalScrollBar()->sizeHint().width());
    const int most = std::min(int(width() * .56), width() - 2 * kMargin - kBetween - leastConsole);
    const int least = std::max(kSmallestMap, mapButtons_->minimumSizeHint().width());      // nor the map's narrower than its buttons
    // how big the map can be under something of this height, all of it on screen with its buttons and legend
    const auto mapUnder = [&](int top) {
        int side = most;
        for (int pass = 0; pass < 3 && side > 0; pass++) {
            const int around = mapButtons_->sizeHint().height() + legend_->heightForWidth(side) + stageBottom_->heightForWidth(side) + 3 * kGap + kMargin;
            side = std::min(most, height() - top - around);
        }
        return side;
    };
    // the header: the headline on one line, and the buttons and hotkeys beside it on theirs
    const int beside = std::max(buttons_->sizeHint().width(), keys_->isHidden() ? 0 : keys_->sizeHint().width());
    const int left = std::min(width() - 2 * kMargin, most + kBetween + kConsole) - kBetweenActions - beside;
    const QFont across = headlineFor(left);
    const int words = QFontMetrics(across).height() + kUnderHeadline + subtext_->heightForWidth(std::max(1, left));
    const int header = kMargin + std::max(words, actions_->sizeHint().height()) + kHeaderGap;

    Layout layout = Layout::Column;
    int side = 0;
    if (width() >= kWideFrom) {
        side = mapUnder(kMargin);
        if (side >= least) layout = Layout::Beside;
        if (QFontMetrics(across).horizontalAdvance(kHeadlineText) <= left && mapUnder(header) >= std::max(kMapUnderHeader, least)) {
            layout = Layout::Header;
            side = mapUnder(header);
        }
    }
    if (layout != layout_ || !arranged_) arrange(layout);

    int forHeadline = left;
    if (layout_ != Layout::Column) {
        // on a very wide window all of it stands in the middle
        const int content = std::min(width() - 2 * kMargin, side + kBetween + kConsole), margin = (width() - content) / 2;
        const bool under = layout_ == Layout::Header;
        headerBox_->setContentsMargins(under ? margin : 0, under ? kMargin : 0, under ? margin : 0, under ? kHeaderGap : 0);
        beside_->setContentsMargins(margin, 0, 0, 0);
        stageBox_->setContentsMargins(0, under ? 0 : kMargin, 0, kMargin);
        consoleHolder_->setContentsMargins(kBetween, under ? 0 : kMargin, margin, kMargin);
        stageColumn_->setFixedWidth(side);
        map_->setFixedSize(side, side);
        if (!under) forHeadline = content - side - kBetween - consoleScroll_->verticalScrollBar()->sizeHint().width();
    } else {
        forHeadline = std::min(kColumn, width() - 32) - columnScroll_->verticalScrollBar()->sizeHint().width();
    }
    // the ring cards are at least as tall as the rows of maps they stand beside
    cards_->setMinimumHeight(layout_ == Layout::Column ? 0 : mapButtons_->sizeHint().height());
    const QFont headline = headlineFor(forHeadline);
    if (headline_->font() != headline) headline_->setFont(headline);
    placeMapControls();
}

void HomePage::arrange(Layout layout) {
    layout_ = layout;
    arranged_ = true;
    const bool wide = layout != Layout::Column, across = layout == Layout::Header;

    heroBox_->setDirection(across ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    heroBox_->setSpacing(across ? kBetweenActions : 18);
    const Qt::Alignment edge = across ? Qt::AlignRight : Qt::AlignLeft;
    actionsBox_->setAlignment(buttons_, edge);
    actionsBox_->setAlignment(keys_, across ? edge : Qt::Alignment());

    const QList<QWidget*> notices{hotkeyTrouble_, status_};
    QList<QWidget*> order;
    QVBoxLayout* into = wide ? consoleBox_ : columnBox_;
    if (wide) {
        stageBox_->insertWidget(0, stageTop_);
        stageBox_->insertWidget(1, stageBottom_);
        if (across) headerBox_->addWidget(hero_);
        else order << hero_;
        order << notices << cards_ << confirm_ << warning_ << results_;
    } else {
        stageColumn_->setMinimumWidth(0);
        stageColumn_->setMaximumWidth(QWIDGETSIZE_MAX);
        map_->setMinimumSize(0, 0);
        map_->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        order << hero_ << notices << cards_ << confirm_ << stageTop_ << warning_ << stageBottom_ << results_;
    }
    for (int i = 0; i < order.size(); i++) into->insertWidget(i, order[i]);
    // moving a block to another parent hides it; the notices, the warning and the screenshot card decide for themselves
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
    const int inset = 16;
    zoom_->move(inset, map_->height() - inset - zoom_->height());
    undo_->move(map_->width() - inset - undo_->width(), map_->height() - inset - undo_->height());
    QList<QRectF> covered;
    for (const Button* b : {zoom_, undo_}) if (!b->isHidden()) covered << QRectF(b->geometry()).adjusted(-6, -6, 6, 6);
    map_->setCoveredAreas(covered);
}

void HomePage::setConfirmCard(QWidget* card) {
    const QLayoutItem* there = confirmSlot_->itemAt(0);
    if (!there || there->widget() != card) {
        while (QLayoutItem* item = confirmSlot_->takeAt(0)) {
            if (QWidget* old = item->widget()) { old->hide(); old->setParent(nullptr); }
            delete item;
        }
        if (card) {
            confirmSlot_->addWidget(card);
            card->show();                          // a card that was taken off before comes back hidden
        }
    }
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
        gauge_->setShare(best.p, best.percent);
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
    why_->setContentsMargins(0, odds ? 16 : 0, 0, 0);
    why_->setVisible(!r.explanation.isEmpty());
    basis_->setText(r.basis);
    basis_->setContentsMargins(0, 8, 0, 0);
    basis_->setVisible(!r.basis.isEmpty());
    answer_->setVisible(odds || !r.explanation.isEmpty());
    chart_->setBars(odds ? r.histogram : QList<Bar>());
    odds_->setVisible(odds && !r.histogram.isEmpty());
    accuracy_->setVisible(!none);
    accuracy_->setHeading(r.accuracyHeading);
    meters_->setMeters(r.accuracy, 2);                           // the third figure is the one to beat: guessing the middle
    meters_->setVisible(!r.accuracy.isEmpty());
    accuracyNote_->setText(r.accuracyNote);
}

void HomePage::tapTheMap() {
    const bool keys = window()->testAttribute(Qt::WA_KeyboardFocusChange);
    if (!isWide()) columnScroll_->ensureWidgetVisible(map_, 0, 24);
    map_->setFocus(keys ? Qt::ShortcutFocusReason : Qt::OtherFocusReason);
    map_->pulse();
}

// ---- What the page has to say

QString HomePage::status() const { return status_->text(); }

void HomePage::setStatus(const QString& text, bool problem) { status_->say(text, problem); }

void HomePage::setHotkeyHints(const QString& lead, const QList<KeyHint>& hints, const QString& trouble) {
    keys_->setHints(lead, hints);
    keys_->setVisible(!hints.isEmpty());
    hotkeyTrouble_->say(trouble, true);
    fit();                                                       // the header is as wide as the hints
}

void HomePage::setBusy(bool busy) { upload_->setEnabled(!busy); }

} // namespace rp
