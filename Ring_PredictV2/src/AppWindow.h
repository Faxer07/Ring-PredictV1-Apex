// The main window: a navigation bar (logo, RING PREDICTOR, Home / Maps / Settings, UPLOAD) over the pages.
#pragma once

#include <array>

#include <QWidget>

class QButtonGroup;
class QStackedWidget;

namespace rp {

class Button;
class GameState;
class HomePage;
class MapPictures;

class AppWindow : public QWidget {
    Q_OBJECT
public:
    // Detail is the page for one location, reached from Maps; Maps stays lit in the bar while it shows
    enum Page { Home, Maps, Detail, Settings };

    AppWindow(GameState* state, MapPictures* pictures, QWidget* parent = nullptr);

    HomePage* home() const { return home_; }
    QWidget* navigationBar() const { return bar_; }
    QRect logoRect() const;                            // the black square of the logo, in the navigation bar

    // Puts a page behind its label. The window owns the page from then on.
    void setPage(Page page, QWidget* widget);
    Page currentPage() const;
    void showPage(Page page);
    // While a screenshot is being read, the upload buttons wait
    void setBusy(bool busy);

    // Where the window opens on a screen with this much room: in the middle, with its title bar and frame inside
    static QRect startPlace(const QRect& room);
    QSize sizeHint() const override;
    // Every page fits itself to the height it gets, or scrolls. Asked this, Qt would otherwise hold the window on Windows
    // to a height that goes with its width, up to one taller than the screen.
    bool hasHeightForWidth() const override { return false; }

signals:
    void pageChanged(rp::AppWindow::Page page);
    void uploadRequested();
    void closing();

protected:
    bool event(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    QWidget* bar_;
    QStackedWidget* pages_;
    HomePage* home_;
    QButtonGroup* labels_;
    Button* upload_;
    std::array<QWidget*, 4> page_{};
};

} // namespace rp
