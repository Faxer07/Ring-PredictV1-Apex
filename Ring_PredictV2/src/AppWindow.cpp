#include "AppWindow.h"

#include <QButtonGroup>
#include <QCloseEvent>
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

const int kBarHeight = 56, kLogo = 22, kBarInset = 24;

// The red strip along the top, with a small black square for a logo
class NavigationBar : public QWidget {
public:
    NavigationBar() { setFixedHeight(kBarHeight); }
    QRect logo() const { return {kBarInset, (kBarHeight - kLogo) / 2, kLogo, kLogo}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), colors().accent);
        p.fillRect(logo(), colors().onAccent);
    }
};

// The window's icon: Ring Predictor's ring, red on black
QIcon ringIcon() {
    QIcon icon;
    for (int side : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pixmap(side, side);
        pixmap.fill(colors().background);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(colors().accent, std::max(1.5, side * .11)));
        p.drawEllipse(QRectF(side * .16, side * .16, side * .68, side * .68));
        p.setPen(Qt::NoPen);
        p.setBrush(colors().text);
        p.drawRect(QRectF(side * .43, side * .43, side * .14, side * .14));
        p.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

} // namespace

AppWindow::AppWindow(GameState* state, MapPictures* pictures, QWidget* parent) : QWidget(parent) {
    setWindowTitle(QStringLiteral("Ring Predictor V2"));
    setWindowIcon(ringIcon());
    setMinimumSize(760, 560);

    NavigationBar* bar = new NavigationBar;
    bar_ = bar;
    bar_->setAccessibleName(QStringLiteral("Navigation"));
    QHBoxLayout* across = new QHBoxLayout(bar_);
    across->setContentsMargins(kBarInset + kLogo + 12, 0, 16, 0);
    across->setSpacing(4);
    QLabel* title = makeLabel(QStringLiteral("RING PREDICTOR"), 18, true, Tone::OnAccent);
    across->addWidget(title);
    across->addSpacing(28);
    labels_ = new QButtonGroup(this);
    const struct { const char* text; Page page; } entries[] = {{"Home", Home}, {"Maps", Maps}, {"Settings", Settings}};
    for (const auto& entry : entries) {
        Button* label = new Button(QString::fromLatin1(entry.text), Button::Nav);
        labels_->addButton(label, entry.page);
        across->addWidget(label);
        connect(label, &Button::clicked, this, [this, page = entry.page] { showPage(page); });
    }
    across->addStretch(1);
    upload_ = new Button(QStringLiteral("UPLOAD"), Button::NavAction);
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

void AppWindow::closeEvent(QCloseEvent* e) {
    emit closing();
    QWidget::closeEvent(e);
}

} // namespace rp
