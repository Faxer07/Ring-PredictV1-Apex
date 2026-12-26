#include "MapsPage.h"

#include <algorithm>

#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

#include "GameState.h"
#include "MapPictures.h"
#include "PoiCopy.h"
#include "PoiStats.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kHeader = 80, kThumb = 56, kInset = 16, kExpand = 34;
const int kRowHeight = 46, kRowInset = 10, kRowBar = 3;
const int kPageWidth = 1180;

QColor trackColor() { return blend(colors().textSecondary, .28, colors().background); }

// The top of a card. Pressing it anywhere opens or closes the card; the box at its right end shows which.
class CardHeader : public QAbstractButton {
public:
    CardHeader(const QString& name, const QString& summary, int locations, const QImage& thumbnail, const QColor& ground)
        : summary_(summary), locations_(locations), thumbnail_(thumbnail), ground_(ground) {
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
        if (underMouse() || isDown()) p.fillRect(rect(), t.raised);

        const QRect thumb(kInset, (kHeader - kThumb) / 2, kThumb, kThumb);
        p.fillRect(thumb, ground_);
        if (showThumbnail_ && !thumbnail_.isNull()) p.drawImage(thumb, thumbnail_);
        p.setPen(QPen(t.accentInactive, 1));
        p.drawRect(QRectF(thumb).adjusted(.5, .5, -.5, -.5));

        const QRectF box(width() - kInset - kExpand, (kHeader - kExpand) / 2.0, kExpand, kExpand);
        const int left = thumb.right() + 1 + kInset;
        const QRectF words(left, 0, box.left() - 12 - left, kHeader);
        p.setPen(t.text);
        p.setFont(Theme::font(22, true));
        p.drawText(words.adjusted(0, 15, 0, -kHeader / 2.0), Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(text(), Qt::ElideRight, words.width()));
        p.setPen(t.textSecondary);
        p.setFont(Theme::font(13));
        p.drawText(words.adjusted(0, kHeader / 2.0 + 2, 0, -14), Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(summary_, Qt::ElideRight, words.width()));

        // the expand control: a plus when closed, a minus when open
        p.setPen(QPen(underMouse() ? t.accentHover : t.accent, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box.adjusted(1, 1, -1, -1));
        p.setPen(QPen(t.text, 2));
        const QPointF c = box.center();
        p.drawLine(QPointF(c.x() - 7, c.y()), QPointF(c.x() + 7, c.y()));
        if (!isChecked()) p.drawLine(QPointF(c.x(), c.y() - 7), QPointF(c.x(), c.y() + 7));

        if (showsKeyboardFocus(this)) paintFocusFrame(p, QRectF(rect()));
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
    QImage thumbnail_;
    QColor ground_;
    bool showThumbnail_ = true;
};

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

QRectF PoiRow::trackRect() const { return {double(kRowInset), double(height() - 8 - kRowBar), double(std::max(0, width() - 2 * kRowInset)), double(kRowBar)}; }
QRectF PoiRow::barRect() const {
    if (fill_ < 0) return {};
    QRectF bar = trackRect();
    bar.setWidth(std::max(2.0, bar.width() * std::min(1.0, fill_)));
    return bar;
}
QSize PoiRow::sizeHint() const { return {280, kRowHeight}; }
QSize PoiRow::minimumSizeHint() const { return {200, kRowHeight}; }

void PoiRow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const ThemeColors& t = colors();
    const bool lit = underMouse() || isDown();
    if (lit) p.fillRect(rect(), t.raised);
    const QRectF words(kRowInset, 4, width() - 2 * kRowInset, height() - 4 - 8 - kRowBar - 2);
    p.setFont(Theme::font(13));
    const double figureWidth = QFontMetricsF(p.font()).horizontalAdvance(figure_);
    p.setPen(t.textSecondary);
    p.drawText(words, Qt::AlignRight | Qt::AlignVCenter, figure_);
    p.setFont(Theme::font(15));
    p.setPen(t.text);
    p.drawText(words, Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(text(), Qt::ElideRight, words.width() - figureWidth - 10));
    p.fillRect(trackRect(), trackColor());
    if (fill_ >= 0) p.fillRect(barRect(), t.accent);
    if (lit) {
        p.setPen(QPen(t.accent, 1));
        p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
    }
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
    QString summary = QStringLiteral("%1 %2, %3").arg(locations).arg(locations == 1 ? QStringLiteral("LOCATION") : QStringLiteral("LOCATIONS"),
        recorded ? QStringLiteral("%1 RECORDED %2").arg(GameState::numberText(recorded), recorded == 1 ? QStringLiteral("GAME") : QStringLiteral("GAMES")) : QStringLiteral("NO RECORDED GAMES"));
    if (map.geometryPlaceholder) summary += QStringLiteral(", PLACEHOLDER GEOMETRY");
    const QImage thumbnail = pictures ? pictures->thumbnail(map, int(kThumb * std::max(1.0, devicePixelRatioF()))) : QImage();
    QColor ground(QString::fromStdString(map.background));
    if (!ground.isValid()) ground = colors().raised;
    header_ = new CardHeader(name_, summary, locations, thumbnail, ground);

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

    body_ = new QWidget;
    ColumnsLayout* columns = new ColumnsLayout(body_, 250, 12, 4);
    columns->setDownwards(true);
    columns->setContentsMargins(kInset - kRowInset, 8, kInset - kRowInset, kInset);
    for (const Entry& e : entries) {
        PoiRow* row = e.stat ? new PoiRow(e.name, shareText(e.stat->probability), most > 0 ? e.stat->probability / most : 0)
                             : new PoiRow(e.name, kNotMeasured, -1);
        connect(row, &PoiRow::clicked, this, [this, name = e.name] { emit poiChosen(name); });
        columns->addWidget(row);
        rows_ << row;
    }
    if (rows_.isEmpty()) {
        QLabel* none = makeLabel(QStringLiteral("THIS MAP HAS NO LOCATIONS YET. ADD THEM UNDER \"pois\" IN MAPS.JSON IN THE DATA FOLDER; DATA/README.MD SAYS HOW."), 13, false, Tone::Secondary, true);
        none->setContentsMargins(kRowInset, 0, kRowInset, 0);
        columns->addWidget(none);
    }
    body_->hide();

    QVBoxLayout* down = new QVBoxLayout(this);
    down->setContentsMargins(1, 1, 1, 1);
    down->setSpacing(0);
    down->addWidget(header_);
    down->addWidget(body_);
    connect(header_, &QAbstractButton::toggled, this, [this](bool open) { body_->setVisible(open); update(); });
}

bool MapCard::isExpanded() const { return header_->isChecked(); }
void MapCard::setExpanded(bool on) { header_->setChecked(on); }
void MapCard::setThumbnailShown(bool on) { static_cast<CardHeader*>(header_)->setThumbnailShown(on); }

void MapCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setPen(QPen(colors().accentInactive, 1));
    p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
    if (isExpanded()) p.drawLine(QPointF(1, kHeader + 1.5), QPointF(width() - 1, kHeader + 1.5));
}

// ---- MapsPage

MapsPage::MapsPage(std::shared_ptr<const DataSet> data, MapPictures* pictures, QWidget* parent) : QWidget(parent), data_(std::move(data)), pictures_(pictures) {
    QWidget* holder = new QWidget;
    QHBoxLayout* hold = new QHBoxLayout(holder);
    hold->setContentsMargins(24, 24, 24, 32);
    QWidget* column = new QWidget;
    column->setMaximumWidth(kPageWidth);
    hold->addWidget(column, 100);
    hold->addStretch(1);

    QVBoxLayout* down = new QVBoxLayout(column);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(0);
    down->addWidget(makeLabel(QStringLiteral("MAPS"), 34, true));
    down->addSpacing(8);
    down->addWidget(makeLabel(QStringLiteral("OPEN A MAP FOR ITS LOCATIONS. PICK A LOCATION FOR WHERE GAMES END AROUND IT."), 15, false, Tone::Secondary, true));
    down->addSpacing(20);
    empty_ = makeLabel(QStringLiteral("THERE ARE NO MAPS IN THE DATA FILES. \"Reset Data to Defaults\" ON THE SETTINGS PAGE PUTS THE FIVE MAPS BACK."), 15, false, Tone::Primary, true);
    down->addWidget(empty_);
    list_ = new QVBoxLayout;
    list_->setSpacing(12);
    down->addLayout(list_);
    down->addStretch(1);

    QScrollArea* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidget(holder);
    QVBoxLayout* whole = new QVBoxLayout(this);
    whole->setContentsMargins(0, 0, 0, 0);
    whole->addWidget(scroll);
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
