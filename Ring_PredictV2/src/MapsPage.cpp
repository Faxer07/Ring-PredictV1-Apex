#include "MapsPage.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QVBoxLayout>

#include "GameState.h"
#include "MapPictures.h"
#include "PoiCopy.h"
#include "PoiStats.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kHeader = 88, kThumb = 60, kInset = 16, kChevron = 14;
const int kRowHeight = 48, kRowInset = 12, kRowBar = 4, kRowGap = 14;
const QString kNoLocations = QStringLiteral("This map has no locations yet. Add them under \"pois\" in maps.json in the data folder; data/README.md says how.");

// The top of a card. Pressing it anywhere opens or closes the card; the corner at its right end shows which.
class CardHeader : public QAbstractButton {
public:
    CardHeader(const QString& name, const QString& summary, int locations, const QPixmap& thumbnail)
        : summary_(summary), locations_(locations), thumbnail_(thumbnail) {
        setText(name);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(this, &QAbstractButton::toggled, this, [this] { describe(); });
        describe();
    }
    void setThumbnailShown(bool on) { showThumbnail_ = on; update(); }
    QSize sizeHint() const override { return {420, kHeader}; }
    QSize minimumSizeHint() const override { return {260, kHeader}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const ThemeColors& t = colors();
        // inside the card's line; over an open list only the upper corners are round, the lower ones lie outside
        if (underMouse() || isDown()) paintPanel(p, QRectF(rect()).adjusted(1, 1, -1, isChecked() ? kCardRadius : -1), kCardRadius - 1, t.raised);

        const QRect thumb(kInset, (kHeader - kThumb) / 2, kThumb, kThumb);
        if (showThumbnail_ && !thumbnail_.isNull()) p.drawPixmap(thumb.topLeft(), thumbnail_);
        else paintPanel(p, thumb, kControlRadius, t.raisedHover);

        const double left = thumb.right() + 1 + kInset, right = width() - kInset - kChevron - 16, middle = kHeader / 2.0;
        p.setPen(t.text);
        p.setFont(Theme::display(23));
        paintLine(p, QRectF(left, middle - 27, right - left, 30), text(), Qt::AlignLeft);
        p.setPen(t.textSecondary);
        p.setFont(Theme::font(15));
        paintLine(p, QRectF(left, middle + 4, right - left, 20), summary_, Qt::AlignLeft);
        paintChevron(p, QPointF(width() - kInset - kChevron / 2.0, middle), kChevron, isChecked(), underMouse() ? t.text : t.textSecondary);

        if (showsKeyboardFocus(this)) paintFocusFrame(p, QRectF(rect()), kCardRadius);
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { click(); return; }
        QAbstractButton::keyPressEvent(e);
    }
    void mousePressEvent(QMouseEvent* e) override {
        window()->setAttribute(Qt::WA_KeyboardFocusChange, false);
        QAbstractButton::mousePressEvent(e);
    }

private:
    void describe() {
        setAccessibleName(QStringLiteral("%1. %2 %3. %4.").arg(text()).arg(locations_).arg(locations_ == 1 ? QStringLiteral("location") : QStringLiteral("locations"),
                                                               isChecked() ? QStringLiteral("Open") : QStringLiteral("Closed")));
    }
    QString summary_;
    int locations_;
    QPixmap thumbnail_;
    bool showThumbnail_ = true;
};

QFont nameFont() { return Theme::font(16); }
QFont figureFont() { return Theme::display(15); }

} // namespace

// ---- PoiRow

PoiRow::PoiRow(const QString& name, const QString& figure, double fill, QWidget* parent) : QAbstractButton(parent), figure_(figure), fill_(fill) {
    setText(name);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(fill < 0 ? QStringLiteral("%1. Not measured yet, a placeholder.").arg(name)
                               : QStringLiteral("%1. %2 of recorded games end here.").arg(name, figure));
}

QRectF PoiRow::trackRect() const { return {double(kRowInset), double(height() - 9 - kRowBar), double(std::max(0, width() - 2 * kRowInset)), double(kRowBar)}; }
QRectF PoiRow::barRect() const {
    if (fill_ < 0) return {};
    QRectF bar = trackRect();
    bar.setWidth(std::max(2.0, bar.width() * std::min(1.0, fill_)));
    return bar;
}
QSize PoiRow::sizeHint() const { return {std::max(280, minimumSizeHint().width()), kRowHeight}; }
QSize PoiRow::minimumSizeHint() const {
    const double needs = QFontMetricsF(nameFont()).horizontalAdvance(text()) + kRowGap + QFontMetricsF(figureFont()).horizontalAdvance(figure_) + 2 * kRowInset;
    return {std::min(420, int(std::ceil(needs)) + 1), kRowHeight};
}

void PoiRow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    if (underMouse() || isDown()) paintPanel(p, rect(), kControlRadius, t.raised);
    const QRectF words(kRowInset, 6, width() - 2 * kRowInset, 26);
    p.setFont(figureFont());
    p.setPen(fill_ < 0 ? t.textSecondary : t.text);
    paintLine(p, words, figure_, Qt::AlignRight);
    const double figure = QFontMetricsF(p.font()).horizontalAdvance(figure_);
    p.setFont(nameFont());
    p.setPen(t.text);
    paintLine(p, words.adjusted(0, 0, -figure - kRowGap, 0), text(), Qt::AlignLeft);
    paintBar(p, trackRect(), fill_ < 0 ? t.raisedHover : trackColor());
    if (fill_ >= 0) paintBar(p, barRect(), t.accent);
    if (showsKeyboardFocus(this)) paintFocusFrame(p, QRectF(rect()));
}
void PoiRow::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { click(); return; }
    QAbstractButton::keyPressEvent(e);
}
void PoiRow::mousePressEvent(QMouseEvent* e) {
    window()->setAttribute(Qt::WA_KeyboardFocusChange, false);
    QAbstractButton::mousePressEvent(e);
}

// ---- MapCard

MapCard::MapCard(const DataSet& data, int mapIndex, MapPictures* pictures, QWidget* parent) : QWidget(parent) {
    const MapInfo& map = data.maps[size_t(mapIndex)];
    name_ = QString::fromStdString(map.name);
    const GameSet* games = data.gamesFor(map.name);
    const int recorded = games ? int(games->games.size()) : 0, locations = int(map.pois.size());
    summary_ = QStringLiteral("%1 %2, %3").arg(locations).arg(locations == 1 ? QStringLiteral("location") : QStringLiteral("locations"),
        recorded ? QStringLiteral("%1 recorded %2").arg(GameState::numberText(recorded), recorded == 1 ? QStringLiteral("game") : QStringLiteral("games")) : QStringLiteral("no recorded games"));
    if (map.geometryPlaceholder) summary_ += QStringLiteral(", placeholder geometry");
    const double ratio = std::max(1.0, devicePixelRatioF());
    const QImage picture = pictures ? pictures->thumbnail(map, int(kThumb * ratio)) : QImage();
    header_ = new CardHeader(name_, summary_, locations, picture.isNull() ? QPixmap() : roundedPicture(picture, {kThumb, kThumb}, ratio));

    // the list, in alphabetical order; each bar is measured against the map's most frequent location
    struct Entry { QString name; const ZoneStat* stat; };
    QList<Entry> entries;
    double most = 0;
    for (const Poi& poi : map.pois) {
        const ZoneStat* stat = measuredStat(data, map, poi);
        if (stat) most = std::max(most, stat->probability);
        entries.push_back({QString::fromStdString(poi.name), stat});
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    int least = 250;                                             // a column holds its longest line
    for (const Entry& e : entries) {
        PoiRow* row = e.stat ? new PoiRow(e.name, shareText(e.stat->probability), most > 0 ? e.stat->probability / most : 0)
                             : new PoiRow(e.name, kNotMeasured, -1);
        connect(row, &PoiRow::clicked, this, [this, name = e.name] { emit poiChosen(name); });
        least = std::max(least, row->minimumSizeHint().width());
        rows_ << row;
    }

    body_ = new QWidget;
    QVBoxLayout* inside = stacked(body_, 6);
    const int edge = kInset - kRowInset;                         // the lines' text stands under the picture's edge
    inside->setContentsMargins(edge, 14, edge, kInset - 4);
    QLabel* caption = makeLabel(rows_.isEmpty() ? kNoLocations : QStringLiteral("How often recorded games ended on each location:"), 15, false, Tone::Secondary, true);
    caption->setContentsMargins(kRowInset, 0, kRowInset, rows_.isEmpty() ? kRowInset : 0);
    inside->addWidget(caption);
    QWidget* list = new QWidget;
    ColumnsLayout* columns = new ColumnsLayout(list, least, 12, 2);
    columns->setDownwards(true);
    for (PoiRow* row : rows_) columns->addWidget(row);
    inside->addWidget(list);
    list->setVisible(!rows_.isEmpty());
    body_->hide();

    QVBoxLayout* down = stacked(this);
    down->addWidget(header_);
    down->addWidget(body_);
    connect(header_, &QAbstractButton::toggled, this, [this](bool open) { body_->setVisible(open); update(); });
}

bool MapCard::isExpanded() const { return header_->isChecked(); }
void MapCard::setExpanded(bool on) { header_->setChecked(on); }
void MapCard::setThumbnailShown(bool on) { static_cast<CardHeader*>(header_)->setThumbnailShown(on); }

void MapCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    paintPanel(p, rect(), kCardRadius, colors().surface, colors().line);
    if (isExpanded()) p.fillRect(QRect(kInset, kHeader, width() - 2 * kInset, 1), colors().line);
}

// ---- MapsPage

MapsPage::MapsPage(std::shared_ptr<const DataSet> data, MapPictures* pictures, QWidget* parent) : QWidget(parent), data_(std::move(data)), pictures_(pictures) {
    QVBoxLayout* down = startPage(this, QStringLiteral("MAPS"), QStringLiteral("Open a map for its locations. Pick a location to see where games end around it."));
    empty_ = makeLabel(QStringLiteral("There are no maps in the data files. \"Reset Data to Defaults\" on the Settings page puts the five maps back."), 16, false, Tone::Primary, true);
    down->addWidget(empty_);
    list_ = new QVBoxLayout;
    list_->setSpacing(12);
    down->addLayout(list_);
    down->addStretch(1);
    rebuild();
}

void MapsPage::setData(std::shared_ptr<const DataSet> data) {
    data_ = std::move(data);
    rebuild();
}

MapCard* MapsPage::card(const QString& map) const {
    for (MapCard* c : cards_) if (c->mapName() == map) return c;
    return nullptr;
}

void MapsPage::setThumbnailsShown(bool on) {
    thumbnails_ = on;
    for (MapCard* c : cards_) c->setThumbnailShown(on);
}

void MapsPage::rebuild() {
    const QList<MapCard*> old = cards_;
    QStringList open;
    for (MapCard* c : old) if (c->isExpanded()) open << c->mapName();
    // The keyboard stays on the line it is on. It is taken off the old cards before they go: each of them would hand
    // it on to the next one, and the page would scroll along to the last.
    QString onMap, onPoi;
    for (MapCard* c : old) {
        QWidget* focused = QApplication::focusWidget();
        if (!focused || !c->isAncestorOf(focused)) continue;
        onMap = c->mapName();
        if (const PoiRow* row = qobject_cast<PoiRow*>(focused)) onPoi = row->text();
        focused->clearFocus();
    }
    // The old cards leave the layout first, so that the new ones take their final places, and are hidden after that.
    // Hidden earlier, the page would be short for a moment and lose its place, and Qt would light the wrong line under
    // the mouse.
    for (MapCard* c : old) list_->removeWidget(c);
    cards_.clear();
    for (int i = 0; data_ && i < int(data_->maps.size()); i++) {
        MapCard* c = new MapCard(*data_, i, pictures_);
        c->setThumbnailShown(thumbnails_);
        c->setExpanded(open.contains(c->mapName()));
        connect(c, &MapCard::poiChosen, this, [this, c](const QString& poi) { emit poiChosen(c->mapName(), poi); });
        list_->addWidget(c);
        c->show();
        cards_ << c;
    }
    for (MapCard* c : old) {
        c->hide();
        c->deleteLater();
    }
    empty_->setVisible(cards_.isEmpty());
    if (MapCard* c = card(onMap)) {
        QWidget* line = c->header();
        for (PoiRow* row : c->rows()) if (row->text() == onPoi) line = row;
        line->setFocus(Qt::OtherFocusReason);
    }
}

} // namespace rp
