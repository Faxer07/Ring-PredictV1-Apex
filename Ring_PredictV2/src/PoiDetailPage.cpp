#include "PoiDetailPage.h"

#include <algorithm>

#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStackedLayout>
#include <QVBoxLayout>

#include "GameState.h"
#include "MapRenderer.h"
#include "PoiCopy.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kWideFrom = 1040, kSmallestPicture = 340;
const int kMargin = 24, kGap = 16;
const int kBetween = 28;                                     // from the map to the figures
const int kColumn = 760, kConsole = 900, kLeastConsole = 440;
const int kPart = 300;                                       // two cards, or two halves of one, stand side by side from this width on

// A numbered spot: its badge, "43% — ENERGY BANK", and how far from the middle of the ring it is
QWidget* spotRow(int number, const SpotLine& spot) {
    QWidget* row = new QWidget;
    QHBoxLayout* across = new QHBoxLayout(row);
    across->setContentsMargins(0, 0, 0, 0);
    across->setSpacing(12);
    across->addWidget(new Badge(number, 26), 0, Qt::AlignTop);
    QVBoxLayout* words = new QVBoxLayout;
    words->setSpacing(1);
    words->addWidget(makeHeading(spot.line, 19, Tone::Primary, true));
    words->addWidget(makeHeading(spot.offset, 14, Tone::Secondary, true));
    across->addLayout(words, 1);
    return row;
}

BarChart* chart(const QString& name, const QList<Bar>& bars, const QString& unit, const QString& says, int comparison = -1) {
    BarChart* c = new BarChart;
    c->setObjectName(name);
    c->setBars(bars, comparison);
    c->setUnit(unit);
    c->setAccessibleName(says);
    return c;
}

QLabel* sentence(const QString& text) { return makeLabel(text, 15, false, Tone::Primary, true); }
QLabel* remark(const QString& text) { return makeLabel(text, 14, false, Tone::Secondary, true); }

// What stands in a card until its numbers have been measured
void addMissing(Card* card, const QString& reason) {
    card->inside()->addWidget(makeHeading(kNotMeasured, 22));
    card->inside()->addWidget(remark(reason));
}

void addFigure(Card* card, const PoiCopy::Figure& f) {
    if (f.placeholder) { addMissing(card, (QStringList{f.caption} + f.lines).join(QLatin1Char(' '))); return; }
    card->inside()->addWidget(makeHeading(f.figure, 32));
    card->inside()->addWidget(sentence(f.caption));
    for (const QString& line : f.lines) card->inside()->addWidget(remark(line));
}

// Two parts beside each other where there is room, else one under the other
QWidget* inHalves(const QList<QWidget*>& parts, int across, int down) {
    QWidget* w = new QWidget;
    ColumnsLayout* columns = new ColumnsLayout(w, kPart, across, down);
    columns->setMostColumns(2);
    for (QWidget* part : parts) columns->addWidget(part);
    return w;
}

} // namespace

PoiDetailPage::PoiDetailPage(std::shared_ptr<const DataSet> data, MapPictures* pictures, QWidget* parent) : QWidget(parent), data_(std::move(data)) {
    preview_ = std::make_unique<GameState>(data_);
    picture_ = new MapRenderer(preview_.get(), pictures);
    picture_->setInteractive(false);

    stage_ = new QWidget;
    QVBoxLayout* stage = stacked(stage_, kGap);
    stage->addWidget(picture_);
    legend_ = makeLegend();
    stage->addWidget(legend_);
    about_ = remark(QString());
    stage->addWidget(about_);

    header_ = new QWidget;
    headBox_ = new QBoxLayout(QBoxLayout::LeftToRight, header_);
    headBox_->setContentsMargins(0, 0, 0, 0);
    Button* back = new Button(QStringLiteral("BACK TO MAPS"), Button::Quiet);
    back->setCompact(true);
    connect(back, &Button::clicked, this, &PoiDetailPage::backRequested);
    title_ = makeHeading(QString(), 34, Tone::Primary, true);
    headBox_->addWidget(back, 0, Qt::AlignLeft | Qt::AlignVCenter);
    headBox_->addWidget(title_, 1);

    body_ = new QWidget;
    sections_ = stacked(body_, kGap);

    // wide: the title, and under it the picture's column beside a column that scrolls
    QWidget* wide = new QWidget;
    QVBoxLayout* page = stacked(wide);
    headerBox_ = new QVBoxLayout;
    page->addLayout(headerBox_);
    beside_ = new QHBoxLayout;
    beside_->setSpacing(0);
    page->addLayout(beside_, 1);
    stageColumn_ = new QWidget;
    stageBox_ = stacked(stageColumn_);
    stageBox_->setContentsMargins(0, 0, 0, kMargin);
    stageBox_->addStretch(1);
    QWidget* holder = new QWidget;
    consoleHolder_ = new QHBoxLayout(holder);
    QWidget* console = new QWidget;
    consoleBox_ = stacked(console);
    consoleBox_->addStretch(1);
    consoleHolder_->addWidget(console);
    beside_->addWidget(stageColumn_);
    beside_->addWidget(scroller(holder), 1);

    // narrow, or nothing to picture: one column
    QWidget* column = new QWidget;
    columnBox_ = stacked(column, 20);
    columnBox_->addStretch(1);

    stack_ = new QStackedLayout(this);
    stack_->setContentsMargins(0, 0, 0, 0);
    stack_->addWidget(wide);
    stack_->addWidget(columnScroller(column, kColumn, 20, 28));
    fill();
    fit();
}

PoiDetailPage::~PoiDetailPage() = default;

void PoiDetailPage::setData(std::shared_ptr<const DataSet> data) {
    data_ = std::move(data);
    preview_->setData(data_);
    if (!poi_.isEmpty()) showPoi(map_, poi_); else { fill(); fit(); }
}

bool PoiDetailPage::showPoi(const QString& map, const QString& poi) {
    map_ = map;
    poi_ = poi;
    const int mapIndex = data_ ? data_->mapIndex(map.toStdString()) : -1;
    const int poiIndex = mapIndex < 0 ? -1 : data_->maps[size_t(mapIndex)].poiIndex(poi.toStdString());
    hasPicture_ = false;
    if (poiIndex >= 0) {
        const Poi& p = data_->maps[size_t(mapIndex)].pois[size_t(poiIndex)];
        preview_->setMap(mapIndex);
        preview_->newGame();
        if (!p.isPlaceholder()) {
            preview_->placeRing(2, p.x, p.y);
            picture_->setZoomedIn(true);
            hasPicture_ = true;
        }
    }
    fill();
    fit();
    return poiIndex >= 0;
}

void PoiDetailPage::fill() {
    while (QLayoutItem* item = sections_->takeAt(0)) {
        if (QWidget* w = item->widget()) { w->hide(); w->deleteLater(); }
        delete item;
    }
    const int mapIndex = data_ ? data_->mapIndex(map_.toStdString()) : -1;
    const int poiIndex = mapIndex < 0 ? -1 : data_->maps[size_t(mapIndex)].poiIndex(poi_.toStdString());
    const PoiCopy copy = data_ ? poiCopy(*data_, mapIndex, poiIndex) : PoiCopy();
    if (!copy.exists) {
        title_->setText(poi_.isEmpty() ? QStringLiteral("No location chosen") : QStringLiteral("%1 (on %2)").arg(poi_, map_));
        sections_->addWidget(makeLabel(poi_.isEmpty() ? QStringLiteral("Pick a location on the Maps page.")
                                                      : QStringLiteral("%1 is not in the data files any more. Go back to Maps for the locations that are.").arg(poi_),
                                       16, false, Tone::Primary, true));
        return;
    }
    title_->setText(copy.title);
    const Results& r = preview_->results();
    about_->setText(QStringLiteral("The white circle is Ring 2, centered on %1.").arg(poi_) + (r.hasPrediction ? QStringLiteral(" The numbers mark the likeliest spots.") : QString()));
    legend_->setVisible(r.hasPrediction);
    const QString games = QStringLiteral("of the games");

    Card* zones = new Card(QStringLiteral("COMMON ENDING ZONES"));
    if (!copy.zonesMissing.isEmpty()) {
        addMissing(zones, copy.zonesMissing);
    } else if (r.hasPrediction) {
        zones->inside()->addWidget(sentence(copy.zonesLead));
        QWidget* spots = new QWidget;
        QVBoxLayout* down = stacked(spots, 12);
        for (int i = 0; i < r.spots.size(); i++) down->addWidget(spotRow(i + 1, r.spots[i]));
        down->addStretch(1);
        zones->inside()->addSpacing(4);
        zones->inside()->addWidget(inHalves({spots, chart(QStringLiteral("zones"), r.histogram, QStringLiteral("of the odds"), QStringLiteral("Where the last ring closes, by location"))}, 28, 18));
        zones->inside()->addSpacing(4);
        zones->inside()->addWidget(makeHeading(r.basis, 13, Tone::Secondary, true));
        if (!r.warning.isEmpty()) zones->inside()->addWidget(remark(QStringLiteral("A Ring 2 hardly ever lands centered here, so these odds rest on few games.")));
    } else if (preview_->prediction().gamesOnMap == 0) {
        addMissing(zones, r.warning);                            // no recorded games and no measured shares to go by
    } else {
        zones->inside()->addWidget(sentence(QStringLiteral("No recorded game on %1 ended where a Ring 2 centered on %2 can still close, so there are no odds to show.").arg(GameState::mapInWords(map_), poi_)));
    }

    Card* frequency = new Card(QStringLiteral("APPEARANCE FREQUENCY"));
    addFigure(frequency, copy.frequency);
    if (!copy.frequencyBars.isEmpty()) {
        frequency->inside()->addSpacing(4);
        frequency->inside()->addWidget(chart(QStringLiteral("frequency"), copy.frequencyBars, games, QStringLiteral("Share of games that end here, beside an even split"), copy.frequencyBars.size() > 1 ? 1 : -1));
    }
    Card* pull = new Card(QStringLiteral("PULL CENTER RELATION"));
    addFigure(pull, copy.pull);

    Card* transitions = new Card(QStringLiteral("RING TRANSITIONS"));
    if (!copy.transitionsMissing.isEmpty()) {
        addMissing(transitions, copy.transitionsMissing);
    } else {
        QList<QWidget*> steps;
        for (int i = 0; i < copy.steps.size(); i++) {
            const PoiCopy::Step& s = copy.steps[i];
            QWidget* step = new QWidget;
            QVBoxLayout* down = stacked(step, 8);
            down->addWidget(makeLabel(s.heading, 15, true, Tone::Primary, true));
            down->addWidget(remark(s.lead));
            if (!s.bars.isEmpty()) down->addWidget(chart(QStringLiteral("step%1").arg(i + 1), s.bars, games, s.heading));
            if (!s.note.isEmpty()) down->addWidget(remark(s.note));
            down->addStretch(1);
            steps << step;
        }
        transitions->inside()->addWidget(inHalves(steps, 28, 22));
    }

    for (Card* card : {zones, frequency, pull, transitions}) card->inside()->addStretch(1);      // side by side they are equally tall
    sections_->addWidget(zones);
    sections_->addWidget(inHalves({frequency, pull}, kGap, kGap));
    sections_->addWidget(transitions);
}

void PoiDetailPage::fit() {
    // how big can the picture be beside the figures, all of it on screen with its legend?
    const int inner = width() - 2 * kMargin;
    const int header = kMargin + std::max(title_->heightForWidth(inner - 180), 40) + 18;
    int side = 0;
    if (hasPicture_ && width() >= kWideFrom) {
        const int most = std::min(int(width() * .42), inner - kBetween - kLeastConsole);
        side = most;
        for (int pass = 0; pass < 3 && side > 0; pass++) {
            int around = header + kMargin;
            for (int i = 1; i < stage_->layout()->count(); i++) {
                const QLayoutItem* item = stage_->layout()->itemAt(i);
                if (item->isEmpty()) continue;                   // no odds, no legend
                around += kGap + (item->hasHeightForWidth() ? item->heightForWidth(side) : item->sizeHint().height());
            }
            side = std::min(most, height() - around);
        }
    }
    const bool wide = side >= kSmallestPicture;
    if (wide != wide_ || !arranged_) arrange(wide);
    if (wide_) {
        // on a very wide window all of it stands in the middle
        const int margin = (width() - std::min(inner, side + kBetween + kConsole)) / 2;
        headerBox_->setContentsMargins(margin, kMargin, margin, 18);
        beside_->setContentsMargins(margin, 0, 0, 0);
        consoleHolder_->setContentsMargins(kBetween, 0, margin, kMargin);
        stageColumn_->setFixedWidth(side);
        picture_->setFixedSize(side, side);
    }
    stage_->setVisible(hasPicture_);
}

void PoiDetailPage::arrange(bool wide) {
    wide_ = wide;
    arranged_ = true;
    headBox_->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    headBox_->setSpacing(wide ? 20 : 12);
    if (wide) {
        headerBox_->addWidget(header_);
        stageBox_->insertWidget(0, stage_);
        consoleBox_->insertWidget(0, body_);
    } else {
        picture_->setMinimumSize(0, 0);
        picture_->setMaximumSize(520, 520);
        columnBox_->insertWidget(0, header_);
        columnBox_->insertWidget(1, stage_);
        columnBox_->insertWidget(2, body_);
    }
    header_->show();
    body_->show();
    stack_->setCurrentIndex(wide ? 0 : 1);
}

void PoiDetailPage::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    fit();
}

} // namespace rp
