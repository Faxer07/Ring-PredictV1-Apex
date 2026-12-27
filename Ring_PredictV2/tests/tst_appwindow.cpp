// The main window: the navigation bar and the pages behind it.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QPointer>

#include "AppWindow.h"
#include "Crowded.h"
#include "GameState.h"
#include "HomePage.h"
#include "MapRenderer.h"
#include "MapPictures.h"
#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {
std::string readText(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll().toStdString();
}
template <typename T> T* withText(QWidget* root, const QString& text) {
    for (T* w : root->findChildren<T*>()) if (w->text() == text) return w;
    return nullptr;
}
} // namespace

class TestAppWindow : public QObject {
    Q_OBJECT

    std::shared_ptr<const DataSet> data_;
    struct Main {
        std::unique_ptr<GameState> state;
        std::unique_ptr<MapPictures> pictures;
        std::unique_ptr<AppWindow> window;
    };
    Main main(QSize size = {1360, 840}) {
        Main m;
        m.state = std::make_unique<GameState>(data_);
        m.pictures = std::make_unique<MapPictures>();
        m.window = std::make_unique<AppWindow>(m.state.get(), m.pictures.get());
        m.window->resize(size);
        m.window->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(m.window.get())); }();
        return m;
    }

private slots:
    void initTestCase() {
        Theme::install(*qApp);
        data_ = std::make_shared<const DataSet>(parseDataSet(readText(RP_DATA_DIR "/maps.json"), readText(RP_DATA_DIR "/zoneStats.json"), readText(RP_DATA_DIR "/recordedGames.json")));
    }

    void theBarHasALogoTheTitleThreePagesAndUpload() {
        Main m = main();
        QWidget* w = m.window.get();
        QWidget* bar = m.window->navigationBar();
        QVERIFY(bar->isVisible());
        QCOMPARE(bar->mapTo(w, QPoint()).y(), 0);
        QCOMPARE(bar->width(), w->width());
        QLabel* title = withText<QLabel>(bar, "RING PREDICTOR");
        QVERIFY(title && title->isVisible());
        QList<int> across;
        for (const char* name : {"Home", "Maps", "Settings"}) {
            QAbstractButton* b = withText<QAbstractButton>(bar, name);
            QVERIFY2(b && b->isVisible(), name);
            across << b->mapTo(w, QPoint()).x();
        }
        QVERIFY(across[0] < across[1] && across[1] < across[2]);
        QVERIFY(title->mapTo(w, QPoint()).x() < across[0]);
        QAbstractButton* upload = withText<QAbstractButton>(bar, "UPLOAD");
        QVERIFY(upload && upload->isVisible());
        QVERIFY(upload->mapTo(w, QPoint()).x() > across[2]);
        QVERIFY(upload->mapTo(w, QPoint()).x() + upload->width() >= w->width() - 40);    // at the right end
    }

    // The logo is a small black square; on a black bar it lies on a red tile, as in the program's icon
    void theBarIsBlackWithASmallBlackSquareOnRedForALogo() {
        Main m = main();
        QWidget* bar = m.window->navigationBar();
        const QImage shot = bar->grab().toImage();
        QCOMPARE(shot.pixelColor(3, 3), colors().background);
        QCOMPARE(shot.pixelColor(shot.width() / 2, shot.height() - 1), colors().line);          // a hairline sets it off from the page
        const QRect logo = m.window->logoRect();
        QVERIFY(logo.width() == logo.height() && logo.width() >= 8 && logo.width() <= 24);
        for (const QPoint& inside : {logo.center(), logo.topLeft(), logo.bottomRight()}) QCOMPARE(shot.pixelColor(inside), QColor(Qt::black));
        for (const QPoint& around : {logo.topLeft() - QPoint(2, 2), logo.bottomRight() + QPoint(2, 2)}) QCOMPARE(shot.pixelColor(around), colors().accent);
        QLabel* title = withText<QLabel>(bar, "RING PREDICTOR");
        QVERIFY(logo.right() < title->mapTo(bar, QPoint()).x());
    }

    // The mark of the open page lies on the bar's lower edge, and only there
    void theOpenPageHasARedMarkOnTheBarsEdge() {
        Main m = main();
        QWidget* bar = m.window->navigationBar();
        const auto marked = [&](const char* name) {
            const QAbstractButton* b = withText<QAbstractButton>(bar, name);
            return bar->grab().toImage().pixelColor(b->mapTo(bar, b->rect().center()).x(), bar->height() - 1) == colors().accent;
        };
        QVERIFY(marked("Home") && !marked("Maps") && !marked("Settings"));
        m.window->showPage(AppWindow::Settings);
        QVERIFY(!marked("Home") && !marked("Maps") && marked("Settings"));
        m.window->showPage(AppWindow::Detail);
        QVERIFY(marked("Maps"));
    }

    void itOpensOnHome() {
        Main m = main();
        QCOMPARE(m.window->currentPage(), AppWindow::Home);
        QVERIFY(m.window->home()->isVisible());
        QVERIFY(withText<QAbstractButton>(m.window->navigationBar(), "Home")->isChecked());
        QVERIFY(!withText<QAbstractButton>(m.window->navigationBar(), "Maps")->isChecked());
        QVERIFY(withText<QLabel>(m.window.get(), "CALL THE LAST RING BEFORE IT CLOSES")->isVisible());
    }

    void theLabelsOpenTheirPages() {
        Main m = main();
        QWidget* bar = m.window->navigationBar();
        QWidget* maps = new QWidget;
        QWidget* settings = new QWidget;
        m.window->setPage(AppWindow::Maps, maps);
        m.window->setPage(AppWindow::Settings, settings);
        QSignalSpy opened(m.window.get(), &AppWindow::pageChanged);
        withText<QAbstractButton>(bar, "Maps")->click();
        QCOMPARE(m.window->currentPage(), AppWindow::Maps);
        QVERIFY(maps->isVisible());
        QVERIFY(!m.window->home()->isVisible());
        QVERIFY(withText<QAbstractButton>(bar, "Maps")->isChecked());
        QVERIFY(!withText<QAbstractButton>(bar, "Home")->isChecked());
        withText<QAbstractButton>(bar, "Settings")->click();
        QVERIFY(settings->isVisible());
        withText<QAbstractButton>(bar, "Home")->click();
        QVERIFY(m.window->home()->isVisible());
        QCOMPARE(opened.count(), 3);
        withText<QAbstractButton>(bar, "Home")->click();                 // the open page's label stays lit
        QVERIFY(withText<QAbstractButton>(bar, "Home")->isChecked());
        QCOMPARE(opened.count(), 3);
    }

    void aPageBehindMapsKeepsMapsLit() {
        Main m = main();
        QWidget* detail = new QWidget;
        m.window->setPage(AppWindow::Maps, new QWidget);
        m.window->setPage(AppWindow::Detail, detail);
        m.window->showPage(AppWindow::Detail);
        QVERIFY(detail->isVisible());
        QVERIFY(withText<QAbstractButton>(m.window->navigationBar(), "Maps")->isChecked());
        QTest::keyClick(m.window.get(), Qt::Key_Escape);                 // Escape goes back to the list
        QCOMPARE(m.window->currentPage(), AppWindow::Maps);
        for (AppWindow::Page page : {AppWindow::Home, AppWindow::Settings}) {        // there is nothing to go back to from these
            m.window->showPage(page);
            QTest::keyClick(m.window.get(), Qt::Key_Escape);
            QCOMPARE(m.window->currentPage(), page);
        }
    }

    void aPagePutInPlaceOfTheOpenOneIsShown() {
        Main m = main();
        QPointer<QWidget> first = new QWidget;
        QWidget* second = new QWidget;
        m.window->setPage(AppWindow::Maps, first);
        m.window->showPage(AppWindow::Maps);
        QVERIFY(first->isVisible());
        m.window->setPage(AppWindow::Maps, second);
        QCOMPARE(m.window->currentPage(), AppWindow::Maps);
        QVERIFY(second->isVisible());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(first.isNull());                                         // and the old one does not stay behind
    }

    void closingIsToldBeforeTheWindowGoes() {
        Main m = main();
        bool there = false;
        connect(m.window.get(), &AppWindow::closing, this, [&] { there = m.window->isVisible(); });
        QVERIFY(m.window->close());
        QVERIFY(there);
        QVERIFY(!m.window->isVisible());
    }

    void uploadAsksForAPictureFromAnyPage() {
        Main m = main();
        QSignalSpy asked(m.window.get(), &AppWindow::uploadRequested);
        withText<QAbstractButton>(m.window->navigationBar(), "UPLOAD")->click();
        QCOMPARE(asked.count(), 1);
        withText<QAbstractButton>(m.window.get(), "UPLOAD SCREENSHOT")->click();
        QCOMPARE(asked.count(), 2);
        m.window->setBusy(true);
        QVERIFY(!withText<QAbstractButton>(m.window->navigationBar(), "UPLOAD")->isEnabled());
        QVERIFY(!withText<QAbstractButton>(m.window.get(), "UPLOAD SCREENSHOT")->isEnabled());
        m.window->setBusy(false);
        QVERIFY(withText<QAbstractButton>(m.window->navigationBar(), "UPLOAD")->isEnabled());
    }

    void theWindowHasANameAndARoomyStartSize() {
        Main m = main();
        QCOMPARE(m.window->windowTitle(), QString("Ring Predictor V2"));
        QVERIFY(!m.window->windowIcon().isNull());
        // one picture for the title bar, the taskbar and the .exe: the logo, a black square on a red tile
        const QImage icon = m.window->windowIcon().pixmap(QSize(32, 32), 1.0).toImage();
        QCOMPARE(icon.pixelColor(16, 1), QColor("#FF0000"));
        QCOMPARE(icon.pixelColor(16, 16), QColor("#000000"));
        QCOMPARE(icon.pixelColor(30, 16), QColor("#FF0000"));
        QVERIFY(m.window->minimumWidth() <= 800);
        m.window->resize(200, 200);                                      // no smaller than its pages can be read
        QCOMPARE(m.window->size(), QSize(760, 560));
        QCOMPARE(m.window->sizeHint(), QSize(1440, 940));                // the Home page shows all of itself in it: see tst_home
    }

    // On Windows, and only there, Qt raises a window that has a height to go with its width: see tst_desktopapp
    void theWindowLeavesItsHeightToTheUser() {
        Main m = main();
        for (const AppWindow::Page page : {AppWindow::Home, AppWindow::Maps, AppWindow::Detail, AppWindow::Settings}) {
            m.window->showPage(page);
            QVERIFY(!m.window->hasHeightForWidth());
        }
    }

    // Left to itself Qt opens a window no bigger than two thirds of the screen, 1280 by 720 on an ordinary monitor,
    // and that is too small for the Home page
    void theWindowOpensAsBigAsItLikesWhereThereIsRoom() {
        const QRect ordinary(0, 0, 1920, 1032);                          // a monitor of 1920 by 1080 with a taskbar
        const QRect place = AppWindow::startPlace(ordinary);
        QCOMPARE(place.size(), QSize(1440, 940));
        QVERIFY(std::abs(place.center().x() - ordinary.center().x()) <= 1);
        QCOMPARE(AppWindow::startPlace(QRect(0, 0, 3840, 2112)).size(), QSize(1440, 940));
        // smaller monitors, one with its picture enlarged to 125%, and one to the left of the first
        const int title = 32;
        for (const QRect& room : {ordinary, QRect(0, 0, 1536, 816), QRect(0, 0, 1366, 720), QRect(-1280, 200, 1280, 976), QRect(0, 48, 1280, 672)}) {
            const QRect here = AppWindow::startPlace(room);
            QVERIFY2(room.adjusted(0, title, 0, 0).contains(here), qPrintable(QString("%1x%2").arg(room.width()).arg(room.height())));
            QVERIFY(here.width() >= std::min(1440, room.width() - 40));
            QVERIFY(here.height() >= std::min(940, room.height() - title - 40));
        }
        // too small a screen: the title bar stays within reach
        const QRect tiny = AppWindow::startPlace(QRect(0, 0, 640, 480));
        QVERIFY(tiny.top() >= title && tiny.left() >= 0);
    }

    // Qt needs a round of events for every layout that lies in another one and paints in between, so new text would show
    // cut, or on top of the next line, for a moment: each time a ring is placed, and all along while one is dragged
    void newTextIsNotPaintedBeforeItHasItsPlace() {
        Main m = main({1440, 940});
        struct Watch : QObject {
            QWidget* page = nullptr;
            int paints = 0;
            QStringList found;
            bool eventFilter(QObject* o, QEvent* e) override {
                if (e->type() != QEvent::Paint || !o->isWidgetType()) return false;
                paints++;
                if (const QString now = crowded::trouble(page); !now.isEmpty()) found << now;
                return false;
            }
        } watch;
        watch.page = m.window->home();
        m.window->home()->map()->setAnimated(false);
        qApp->installEventFilter(&watch);
        for (const char* map : {"WORLD'S EDGE", "OLYMPUS", "E-DISTRICT"}) {
            m.state->setMapByName(map);
            m.state->placeRing(2, 1534.6, 947.1);
            for (int i = 0; i < 10; i++) QApplication::processEvents();
        }
        qApp->removeEventFilter(&watch);
        QVERIFY(watch.paints > 20);
        QVERIFY2(watch.found.isEmpty(), qPrintable(QString("%1 of %2 paints, first: %3").arg(watch.found.size()).arg(watch.paints).arg(watch.found.value(0))));
    }

    void nothingIsYellowAndTheAccentIsRed() {
        Main m = main();
        m.window->home()->map()->setPicturesShown(false);
        const QImage shot = m.window->grab().toImage();
        int yellow = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) yellow += Theme::isYellow(shot.pixelColor(x, y));
        QCOMPARE(yellow, 0);
    }
};

QTEST_MAIN(TestAppWindow)
#include "tst_appwindow.moc"
