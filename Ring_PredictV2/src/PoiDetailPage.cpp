#include "PoiDetailPage.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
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

const int kWideFrom = 1040, kSmallestPicture = 320;
const int kMargin = 24, kGap = 12;
const int kColumn = 760, kConsole = 800;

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

// A thin line between two sections
class Rule : public QWidget {
public:
    Rule() { setFixedHeight(1); }
protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), colors().accentInactive); }
};

// A numbered spot: its badge, "43% — ENERGY BANK", and how far from the middle of the ring it is
QWidget* spotRow(int number, const SpotLine& spot) {
    QWidget* row = new QWidget;
    QHBoxLayout* across = new QHBoxLayout(row);
    across->setContentsMargins(0, 0, 0, 0);
    across->setSpacing(12);
    across->addWidget(new Badge(number, 28), 0, Qt::AlignTop);
    QVBoxLayout* words = new QVBoxLayout;
    words->setSpacing(2);
    words->addWidget(makeLabel(spot.line, 18, true, Tone::Primary, true));
    words->addWidget(makeLabel(spot.offset, 13, false, Tone::Secondary, true));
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

} // namespace

PoiDetailPage::PoiDetailPage(std::shared_ptr<const DataSet> data, MapPictures* pictures, QWidget* parent) : QWidget(parent), data_(std::move(data)) {
    preview_ = std::make_unique<GameState>(data_);
    picture_ = new MapRenderer(preview_.get(), pictures);
    picture_->setInteractive(false);

    stage_ = new QWidget;
    QVBoxLayout* stage = stacked(stage_, kGap);
    stage->addWidget(picture_);
    stage->addWidget(makeLegend());
    about_ = makeLabel(QString(), 13, false, Tone::Secondary, true);
    stage->addWidget(about_);

    header_ = new QWidget;
    QVBoxLayout* head = stacked(header_, 14);
    Button* back = new Button(QStringLiteral("BACK TO MAPS"), Button::Outlined);
    back->setCompact(true);
    connect(back, &Button::clicked, this, &PoiDetailPage::backRequested);
    head->addWidget(back, 0, Qt::AlignLeft);
    title_ = makeLabel(QString(), 40, true, Tone::Primary, true);
    head->addWidget(title_);

    body_ = new QWidget;
    sections_ = stacked(body_, 10);

    // wide: the picture's column, and beside it a column that scrolls
    QWidget* beside = new QWidget;
    QHBoxLayout* across = new QHBoxLayout(beside);
    across->setContentsMargins(kMargin, 0, 0, 0);
    across->setSpacing(0);
    stageColumn_ = new QWidget;
    stageBox_ = stacked(stageColumn_);
    stageBox_->setContentsMargins(0, kMargin, 0, kMargin);
    stageBox_->addStretch(1);
    QWidget* consoleHolder = new QWidget;
    QHBoxLayout* hold = new QHBoxLayout(consoleHolder);
    hold->setContentsMargins(32, kMargin, kMargin, kMargin + 8);
    QWidget* console = new QWidget;
    console->setMaximumWidth(kConsole);
    consoleBox_ = stacked(console, 22);
    consoleBox_->addStretch(1);
    hold->addWidget(console, 100);
    hold->addStretch(1);
    across->addWidget(stageColumn_);
    across->addWidget(scroller(consoleHolder), 1);

    // narrow, or nothing to picture: one column
    QWidget* columnHolder = new QWidget;
    QHBoxLayout* center = new QHBoxLayout(columnHolder);
    center->setContentsMargins(16, 20, 16, 28);
    QWidget* column = new QWidget;
    column->setMaximumWidth(kColumn);
    columnBox_ = stacked(column, 22);
    columnBox_->addStretch(1);
    center->addStretch(1);
    center->addWidget(column, 100);
    center->addStretch(1);

    stack_ = new QStackedLayout(this);
    stack_->setContentsMargins(0, 0, 0, 0);
    stack_->addWidget(beside);
    stack_->addWidget(scroller(columnHolder));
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

void PoiDetailPage::addHeading(const QString& text) {
    if (sections_->count()) {
        sections_->addSpacing(14);
        sections_->addWidget(new Rule);
        sections_->addSpacing(8);
    }
    sections_->addWidget(makeLabel(text, 20, true));
}

void PoiDetailPage::addMissing(const QString& reason) {
    sections_->addWidget(makeLabel(kNotMeasured, 22, true));
    sections_->addWidget(makeLabel(reason, 13, false, Tone::Secondary, true));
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
        title_->setText(poi_.isEmpty() ? QStringLiteral("NO LOCATION CHOSEN") : QStringLiteral("%1 (on %2)").arg(poi_, map_));
        sections_->addWidget(makeLabel(poi_.isEmpty() ? QStringLiteral("PICK A LOCATION ON THE MAPS PAGE.")
                                                      : QStringLiteral("%1 IS NOT IN THE DATA FILES ANY MORE. GO BACK TO MAPS FOR THE LOCATIONS THAT ARE.").arg(poi_.toUpper()),
                                       15, false, Tone::Primary, true));
        return;
    }
    title_->setText(copy.title);
    const QString name = poi_.toUpper();
    about_->setText(QStringLiteral("THE WHITE CIRCLE IS RING 2, CENTERED ON %1. THE NUMBERS MARK THE LIKELIEST SPOTS.").arg(name));
    const QString games = QStringLiteral("OF THE GAMES");

    addHeading(QStringLiteral("COMMON ENDING ZONES"));
    const Results& r = preview_->results();
    if (!copy.zonesMissing.isEmpty()) {
        addMissing(copy.zonesMissing);
    } else if (r.hasPrediction) {
        sections_->addWidget(makeLabel(copy.zonesLead, 15, false, Tone::Primary, true));
        sections_->addSpacing(4);
        for (int i = 0; i < r.spots.size(); i++) sections_->addWidget(spotRow(i + 1, r.spots[i]));
        sections_->addSpacing(6);
        sections_->addWidget(chart(QStringLiteral("zones"), r.histogram, QStringLiteral("OF THE ODDS"), QStringLiteral("Where the last ring closes, by location")));
        sections_->addWidget(makeLabel(r.basis, 13, false, Tone::Secondary, true));
        if (!r.warning.isEmpty())
            sections_->addWidget(makeLabel(QStringLiteral("A RING 2 HARDLY EVER LANDS CENTERED HERE, SO THESE ODDS REST ON FEW GAMES."), 13, false, Tone::Secondary, true));
    } else if (preview_->prediction().gamesOnMap == 0) {
        addMissing(r.warning);                                   // no recorded games and no measured shares to go by
    } else {
        sections_->addWidget(makeLabel(QStringLiteral("NO RECORDED GAME ON %1 ENDED WHERE A RING 2 CENTERED ON %2 CAN STILL CLOSE, SO THERE ARE NO ODDS TO SHOW.").arg(map_, name),
                                       15, false, Tone::Primary, true));
    }

    const auto figure = [this](const PoiCopy::Figure& f) {
        if (f.placeholder) { addMissing((QStringList{f.caption} + f.lines).join(QLatin1Char(' '))); return; }
        sections_->addWidget(makeLabel(f.figure, 40, true));
        sections_->addWidget(makeLabel(f.caption, 15, false, Tone::Primary, true));
        for (const QString& line : f.lines) sections_->addWidget(makeLabel(line, 13, false, Tone::Secondary, true));
    };

    addHeading(QStringLiteral("APPEARANCE FREQUENCY"));
    figure(copy.frequency);
    if (!copy.frequencyBars.isEmpty()) {
        sections_->addSpacing(4);
        sections_->addWidget(chart(QStringLiteral("frequency"), copy.frequencyBars, games, QStringLiteral("Share of games that end here, beside an even split"), copy.frequencyBars.size() > 1 ? 1 : -1));
    }

    addHeading(QStringLiteral("PULL CENTER RELATION"));
    figure(copy.pull);

    addHeading(QStringLiteral("RING TRANSITIONS"));
    if (!copy.transitionsMissing.isEmpty()) {
        addMissing(copy.transitionsMissing);
    } else {
        QWidget* steps = new QWidget;
        ColumnsLayout* columns = new ColumnsLayout(steps, 320, 28, 18);
        columns->setMostColumns(2);
        for (int i = 0; i < copy.steps.size(); i++) {
            const PoiCopy::Step& s = copy.steps[i];
            QWidget* step = new QWidget;
            QVBoxLayout* down = stacked(step, 8);
            down->addWidget(makeLabel(s.heading, 15, true));
            down->addWidget(makeLabel(s.lead, 13, false, Tone::Secondary, true));
            if (!s.bars.isEmpty()) down->addWidget(chart(QStringLiteral("step%1").arg(i + 1), s.bars, games, s.heading));
            if (!s.note.isEmpty()) down->addWidget(makeLabel(s.note, 13, false, Tone::Secondary, true));
            down->addStretch(1);
            columns->addWidget(step);
        }
        sections_->addSpacing(2);
        sections_->addWidget(steps);
    }
}

void PoiDetailPage::fit() {
    // how big can the picture be beside the figures, all of it on screen with its legend?
    int side = 0;
    if (hasPicture_ && width() >= kWideFrom) {
        const int most = std::min(int(width() * .46), width() - kMargin - 32 - kMargin - 440);
        side = most;
        for (int pass = 0; pass < 3 && side > 0; pass++) {
            int around = 2 * kMargin;
            for (int i = 1; i < stage_->layout()->count(); i++) {
                const QLayoutItem* item = stage_->layout()->itemAt(i);
                around += kGap + (item->hasHeightForWidth() ? item->heightForWidth(side) : item->sizeHint().height());
            }
            side = std::min(most, height() - around);
        }
    }
    const bool wide = side >= kSmallestPicture;
    if (wide != wide_ || !arranged_) arrange(wide);
    if (wide_) {
        stageColumn_->setFixedWidth(side);
        picture_->setFixedSize(side, side);
    }
    stage_->setVisible(hasPicture_);
}

void PoiDetailPage::arrange(bool wide) {
    wide_ = wide;
    arranged_ = true;
    if (wide) {
        stageBox_->insertWidget(0, stage_);
        consoleBox_->insertWidget(0, header_);
        consoleBox_->insertWidget(1, body_);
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
