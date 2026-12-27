#include "AppWindow.h"

#include <algorithm>

#include <QButtonGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "HomePage.h"
#include "Theme.h"
#include "Widgets.h"

namespace rp {

namespace {

const int kBarHeight = 56, kTile = 26, kSquare = 10, kBarInset = 24;
const QSize kSize(1440, 940), kLeast(760, 560);
const int kTitleBar = 36, kFrame = 10;                 // about what Windows puts around a window
const int kNested = 16;                                // layouts inside one another on a page: at most, with some to spare

// The strip along the top. The logo, a small black square, lies on a red tile: the app's icon.
class NavigationBar : public QWidget {
public:
    NavigationBar() { setFixedHeight(kBarHeight); }
    QRect tile() const { return {kBarInset, (kBarHeight - kTile) / 2, kTile, kTile}; }
    QRect logo() const { return tile().adjusted((kTile - kSquare) / 2, (kTile - kSquare) / 2, -(kTile - kSquare) / 2, -(kTile - kSquare) / 2); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const ThemeColors& t = colors();
        p.fillRect(rect(), t.background);
        p.fillRect(0, height() - 1, width(), 1, t.line);
        paintPanel(p, tile(), kTile * 7 / 32.0, t.accent);
        p.fillRect(logo(), t.background);
    }
};

} // namespace

AppWindow::AppWindow(GameState* state, MapPictures* pictures, QWidget* parent) : QWidget(parent) {
    setWindowTitle(QStringLiteral("Ring Predictor V2"));
    setWindowIcon(Theme::appIcon());                   // the logo: the same picture as the program's icon file
    setMinimumSize(kLeast);

    NavigationBar* bar = new NavigationBar;
    bar_ = bar;
    bar_->setAccessibleName(QStringLiteral("Navigation"));
    QHBoxLayout* across = new QHBoxLayout(bar_);
    across->setContentsMargins(kBarInset + kTile + 11, 0, kBarInset, 0);
    across->setSpacing(4);
    QLabel* title = makeHeading(QStringLiteral("RING PREDICTOR"), 19);
    across->addWidget(title);
    across->addSpacing(24);
    labels_ = new QButtonGroup(this);
    const struct { const char* text; Page page; } entries[] = {{"Home", Home}, {"Maps", Maps}, {"Settings", Settings}};
    for (const auto& entry : entries) {
        Button* label = new Button(QString::fromLatin1(entry.text), Button::Nav);
        labels_->addButton(label, entry.page);
        across->addWidget(label);
        connect(label, &Button::clicked, this, [this, page = entry.page] { showPage(page); });
    }
    across->addStretch(1);
    upload_ = new Button(QStringLiteral("UPLOAD"), Button::Quiet);
    upload_->setCompact(true);
    across->addWidget(upload_);

    pages_ = new QStackedWidget;
    home_ = new HomePage(state, pictures);
    for (int i = 0; i < 4; i++) {
        page_[size_t(i)] = i == Home ? static_cast<QWidget*>(home_) : new QWidget;
        pages_->addWidget(page_[size_t(i)]);
    }

    QVBoxLayout* down = new QVBoxLayout(this);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(0);
    down->addWidget(bar_);
    down->addWidget(pages_, 1);

    connect(upload_, &Button::clicked, this, &AppWindow::uploadRequested);
    connect(home_, &HomePage::uploadRequested, this, &AppWindow::uploadRequested);
    labels_->button(Home)->setChecked(true);
}

QSize AppWindow::sizeHint() const { return kSize; }

QRect AppWindow::startPlace(const QRect& room) {
    const QRect inside = room.adjusted(kFrame, kTitleBar, -kFrame, -kFrame);
    QRect place(QPoint(), kSize.boundedTo(inside.size()).expandedTo(kLeast));
    place.moveCenter(inside.center());
    place.moveTopLeft({std::max(place.left(), inside.left()), std::max(place.top(), inside.top())});
    return place;
}

QRect AppWindow::logoRect() const { return static_cast<NavigationBar*>(bar_)->logo(); }

void AppWindow::setPage(Page page, QWidget* widget) {
    if (page == Home || !widget) return;
    const bool current = pages_->currentIndex() == page;
    QWidget* old = page_[size_t(page)];
    pages_->removeWidget(old);
    old->deleteLater();
    page_[size_t(page)] = widget;
    pages_->insertWidget(page, widget);
    if (current) pages_->setCurrentIndex(page);
}

AppWindow::Page AppWindow::currentPage() const { return Page(pages_->currentIndex()); }

void AppWindow::showPage(Page page) {
    labels_->button(page == Detail ? Maps : page)->setChecked(true);
    if (pages_->currentIndex() == page) return;
    pages_->setCurrentIndex(page);
    emit pageChanged(page);
}

void AppWindow::setBusy(bool busy) {
    upload_->setEnabled(!busy);
    home_->setBusy(busy);
}

void AppWindow::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape && currentPage() == Detail) { showPage(Maps); return; }
    QWidget::keyPressEvent(e);
}

// Qt gives every layout that lies in another one a round of events of its own and paints in between, which would show new
// text cut, or on top of the next line, for a moment. So whatever is still to be laid out is, before the window is painted.
bool AppWindow::event(QEvent* e) {
    if (e->type() == QEvent::UpdateRequest)
        for (int level = 0; level < kNested; level++) QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    return QWidget::event(e);
}

void AppWindow::closeEvent(QCloseEvent* e) {
    emit closing();
    QWidget::closeEvent(e);
}

} // namespace rp
