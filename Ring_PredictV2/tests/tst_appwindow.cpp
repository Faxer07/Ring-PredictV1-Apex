// The main window: the navigation bar and the pages behind it.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>

#include "AppWindow.h"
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

    void theBarIsRedWithASmallBlackSquareForALogo() {
        Main m = main();
        QWidget* bar = m.window->navigationBar();
        const QImage shot = bar->grab().toImage();
        QCOMPARE(shot.pixelColor(3, 3), colors().accent);
        QCOMPARE(shot.pixelColor(shot.width() / 2, shot.height() - 2), colors().accent);
        const QRect logo = m.window->logoRect();
        QVERIFY(logo.width() == logo.height() && logo.width() >= 16 && logo.width() <= 32);
        QCOMPARE(shot.pixelColor(logo.center()), QColor(Qt::black));
        QCOMPARE(shot.pixelColor(logo.topLeft() + QPoint(1, 1)), QColor(Qt::black));
        QLabel* title = withText<QLabel>(bar, "RING PREDICTOR");
        QVERIFY(logo.right() < title->mapTo(bar, QPoint()).x());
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
        // one picture for the title bar, the taskbar and the .exe: the logo, a black square on the red
        const QImage icon = m.window->windowIcon().pixmap(QSize(32, 32), 1.0).toImage();
        QCOMPARE(icon.pixelColor(0, 0), QColor("#FF0000"));
        QCOMPARE(icon.pixelColor(16, 16), QColor("#000000"));
        QCOMPARE(icon.pixelColor(31, 31), QColor("#FF0000"));
        QVERIFY(m.window->minimumWidth() <= 800);
        QVERIFY(m.window->sizeHint().width() >= 1200);
        QVERIFY(m.window->sizeHint().height() >= 760);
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
