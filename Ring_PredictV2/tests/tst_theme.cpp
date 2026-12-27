// The theme: black, red and white, legible everywhere, and no yellow left over from V1.
#include <memory>

#include <QtTest>

#include <QApplication>
#include <QDirIterator>
#include <QFontInfo>
#include <QIcon>
#include <QImageReader>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProxyStyle>
#include <QRegularExpression>
#include <QToolTip>

#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {

// Stands in for what Windows brings along: a style that paints the chosen row of a list in the system's blue, no
// matter what color the app asked for
class SystemStyle : public QProxyStyle {
public:
    SystemStyle() : QProxyStyle(QStringLiteral("Windows")) {}
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override {
        if (element == PE_PanelItemViewItem && (option->state & State_Selected)) painter->fillRect(option->rect, QColor("#0F2F4E"));
        else QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
};

// ... and fonts of its own for menus and tips, which the font of the app does not replace
void bringSystemFonts() {
    for (const char* widget : {"QMenu", "QTipLabel", "QMessageBox"}) QApplication::setFont(QFont(QStringLiteral("DejaVu Serif"), 9), widget);
}

// ... and, on many Linux desktops, text smoothed with the red, green and blue stripes of the screen. Said before the
// application starts, because that is when Qt asks.
const bool colorStripes = qputenv("FONTCONFIG_FILE", RP_FIXTURES_DIR "/subpixel-fonts.conf");

} // namespace

class TestTheme : public QObject {
    Q_OBJECT
private slots:
    void theBuiltInStyleSheetIsSound() {
        const Theme theme;
        QVERIFY2(theme.problems().isEmpty(), qPrintable(theme.problems().join(' ')));
    }

    // The logo is a small black square (build specification, section 8). The icon is that square on the red.
    static void isTheLogo(const QImage& picture) {
        const QImage image = picture.convertToFormat(QImage::Format_ARGB32);
        const int side = image.width();
        QCOMPARE(image.height(), side);
        const int inset = qRound(side * 5 / 16.0);
        for (const QPoint& red : {QPoint(0, 0), QPoint(side - 1, side - 1), QPoint(inset - 1, inset - 1), QPoint(side - inset, side - inset)})
            QVERIFY2(image.pixelColor(red) == QColor("#FF0000"), qPrintable(QString("%1 px, at %2,%3").arg(side).arg(red.x()).arg(red.y())));
        for (const QPoint& black : {QPoint(inset, inset), QPoint(side / 2, side / 2), QPoint(side - inset - 1, side - inset - 1)})
            QVERIFY2(image.pixelColor(black) == QColor("#000000"), qPrintable(QString("%1 px, at %2,%3").arg(side).arg(black.x()).arg(black.y())));
    }

    void theAppIconIsTheLogoOnRed() {
        const QIcon icon = Theme::appIcon();
        QVERIFY(!icon.isNull());
        for (int side : {16, 24, 32, 48, 64, 256}) {
            const QImage image = icon.pixmap(QSize(side, side), 1.0).toImage();
            QCOMPARE(image.size(), QSize(side, side));
            isTheLogo(image);
        }
    }

    void theIconFileOfTheProgramShowsTheSameLogo() {
        // resources/app.ico is what Windows shows for the .exe in Explorer; tools/make_icon.py writes it
        QImageReader file(QStringLiteral(RP_SOURCE_DIR "/resources/app.ico"));
        QVERIFY2(file.canRead(), qPrintable(file.errorString()));
        QList<int> sides;
        for (int i = 0; i < file.imageCount(); i++) {
            QVERIFY(file.jumpToImage(i));
            const QImage image = file.read();
            QVERIFY2(!image.isNull(), qPrintable(file.errorString()));
            sides << image.width();
            isTheLogo(image);
        }
        QCOMPARE(sides, QList<int>({16, 24, 32, 48, 64, 256}));
    }

    void installingTheThemeGivesTheWindowsTheIcon() {
        Theme::install(*qobject_cast<QApplication*>(QCoreApplication::instance()));
        QVERIFY(!QApplication::windowIcon().isNull());
        isTheLogo(QApplication::windowIcon().pixmap(QSize(32, 32), 1.0).toImage());
    }

    void theColorsAreTheSpecifiedOnes() {
        const ThemeColors c = Theme().colors();
        QCOMPARE(c.background, QColor("#000000"));
        QCOMPARE(c.accent, QColor("#FF0000"));
        QCOMPARE(c.accentInactive, QColor("#800000"));
        QCOMPARE(c.text, QColor("#FFFFFF"));
        QCOMPARE(c.onAccent, QColor("#000000"));
        // secondary text is a gray: no hue of its own
        QCOMPARE(c.textSecondary.red(), c.textSecondary.green());
        QCOMPARE(c.textSecondary.green(), c.textSecondary.blue());
    }

    void contrastFollowsTheWcagFormula() {
        QCOMPARE(Theme::contrast(QColor("#FFFFFF"), QColor("#000000")), 21.0);
        QCOMPARE(Theme::contrast(QColor("#000000"), QColor("#FFFFFF")), 21.0);
        QVERIFY(std::abs(Theme::contrast(QColor("#FF0000"), QColor("#000000")) - 5.25) < 0.01);
        QVERIFY(std::abs(Theme::contrast(QColor("#FFFFFF"), QColor("#FF0000")) - 4.0) < 0.01);   // why text on red is black
        QCOMPARE(Theme::contrast(QColor("#777777"), QColor("#777777")), 1.0);
    }

    void everyPairOfTextAndBackgroundIsLegible() {
        const QList<TextPair> pairs = Theme().textPairs();
        QVERIFY(pairs.size() >= 8);
        for (const TextPair& p : pairs) {
            const double ratio = Theme::contrast(p.text, p.background);
            QVERIFY2(ratio >= 4.5, qPrintable(QString("%1: %2 on %3 is only %4 to 1")
                .arg(p.what, p.text.name(), p.background.name()).arg(ratio, 0, 'f', 2)));
        }
    }

    void yellowIsRecognized() {
        for (const char* hex : {"#ffd801", "#bda21c", "#fff3a8", "#ffe75a", "#4a3f00", "#FFFF00", "#E6C200"})
            QVERIFY2(Theme::isYellow(QColor(hex)), hex);
        for (const char* hex : {"#FF0000", "#800000", "#FFFFFF", "#000000", "#A6A6A6", "#FF4D4D", "#1F0000", "#1f2143", "#456b90", "#FF8A80", "#130f00"})
            QVERIFY2(!Theme::isYellow(QColor(hex)), hex);
    }

    void noColorOfTheThemeIsYellow() {
        const Theme theme;
        const ThemeColors c = theme.colors();
        for (const QColor& color : {c.background, c.raised, c.accent, c.accentHover, c.accentInactive, c.text, c.textSecondary, c.onAccent})
            QVERIFY2(!Theme::isYellow(color), qPrintable(color.name()));
        for (const TextPair& p : theme.textPairs()) { QVERIFY(!Theme::isYellow(p.text)); QVERIFY(!Theme::isYellow(p.background)); }
    }

    // Colors are written once, at the top of the style sheet, and nowhere else
    void theStyleSheetNamesNoColorOfItsOwn() {
        const QString sheet = Theme().styleSheet();
        QVERIFY(!sheet.isEmpty());
        QVERIFY2(!sheet.contains('@'), "a color name was left unresolved");
        QVERIFY(sheet.contains("#ff0000", Qt::CaseInsensitive));
        QVERIFY(sheet.contains("#000000"));

        QFile file(QStringLiteral(RP_SOURCE_DIR "/resources/stylesheets/theme.qss"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString raw = QString::fromUtf8(file.readAll());
        const qsizetype rules = raw.indexOf("*/");
        QVERIFY(rules > 0);
        const auto stray = QRegularExpression("#[0-9a-fA-F]{3,8}\\b|rgba?\\(").match(raw, rules);
        QVERIFY2(!stray.hasMatch(), qPrintable("a rule names a color directly: " + stray.captured()));
    }

    void aThemeFileCanChangeAColor() {
        QFile file(QStringLiteral(RP_SOURCE_DIR "/resources/stylesheets/theme.qss"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QString raw = QString::fromUtf8(file.readAll());
        QVERIFY(raw.contains("#FF0000"));
        raw.replace("#FF0000", "#FF1A1A");
        const Theme theme(raw);
        QVERIFY2(theme.problems().isEmpty(), qPrintable(theme.problems().join(' ')));
        QCOMPARE(theme.colors().accent, QColor("#FF1A1A"));
        QVERIFY(theme.styleSheet().contains("#ff1a1a", Qt::CaseInsensitive));
        QVERIFY(!theme.styleSheet().contains("#ff0000", Qt::CaseInsensitive));
    }

    void aDamagedThemeFileKeepsTheBuiltInColors() {
        const Theme theme(QStringLiteral("/* @accent: banana; @text: #FFFFFF; */ QWidget { color: @text; background: @background; }"));
        QCOMPARE(theme.colors().accent, QColor("#FF0000"));
        QCOMPARE(theme.colors().background, QColor("#000000"));
        QVERIFY(!theme.problems().isEmpty());
        QVERIFY(theme.problems().join(' ').contains("accent"));
        QVERIFY(!theme.styleSheet().contains('@'));

        const Theme empty{QString()};
        QCOMPARE(empty.colors().accent, QColor("#FF0000"));
    }

    // A theme file that would make text unreadable is reported, so the app can say so
    void aThemeFileWithUnreadableTextIsReported() {
        const Theme theme(QStringLiteral("/* @text-secondary: #333333; */"));
        QCOMPARE(theme.colors().textSecondary, QColor("#333333"));
        QVERIFY(theme.problems().join(' ').contains("4.5"));
    }

    void theFontIsCousine() {
        QVERIFY(Theme::loadFonts());
        const QFont regular = Theme::font(15);
        QCOMPARE(QFontInfo(regular).family(), QString("Cousine"));
        QCOMPARE(regular.pixelSize(), 15);
        QVERIFY(!regular.bold());
        QVERIFY(Theme::font(15, true).bold());
        QVERIFY(QFontInfo(regular).fixedPitch());
    }

    // Display sizes are tracked in, as in V1; body text is left alone
    void bigTypeIsSetTight() {
        QVERIFY(Theme::loadFonts());
        QFont loose = Theme::font(44);
        loose.setLetterSpacing(QFont::PercentageSpacing, 100);
        QVERIFY(QFontMetricsF(Theme::font(44)).horizontalAdvance("CALL THE LAST RING") < QFontMetricsF(loose).horizontalAdvance("CALL THE LAST RING") - 5);
        QCOMPARE(Theme::font(44).letterSpacingType(), QFont::PercentageSpacing);
        QVERIFY(Theme::font(44).letterSpacing() < 100);
        QVERIFY(Theme::font(15).letterSpacing() == 0 || Theme::font(15).letterSpacing() == 100);
    }

    // No source file, style sheet or data file carries one of V1's yellows
    // Smoothing with the stripes of the screen gives white letters yellow and blue edges. Qt does that on widgets only.
    void textIsSmoothedInGrayOnEverySystem() {
        QVERIFY(colorStripes);
        const auto colored = [](QWidget& w) {
            const QImage image = w.grab().toImage();
            int n = 0;
            for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) {
                const QColor c = image.pixelColor(x, y);
                n += c.red() != c.green() || c.green() != c.blue();
            }
            return n;
        };
        const auto label = [](const QFont& font) {
            auto l = std::make_unique<QLabel>(QStringLiteral("WHERE IT SHOULD END 25%"));
            l->setFont(font);
            l->setStyleSheet(QStringLiteral("background: #000000; color: #FFFFFF"));
            return l;
        };
        QFont system = Theme::font(15);
        system.setStyleStrategy(QFont::PreferDefault);
#if defined(Q_OS_LINUX)
        QVERIFY2(colored(*label(system)) > 0, "this machine does not smooth with stripes, so the test shows nothing");
#endif
        for (const bool bold : {false, true}) for (const int pixels : {12, 13, 15, 20, 44}) QCOMPARE(colored(*label(Theme::font(pixels, bold))), 0);
        Theme::install(*qApp);
        QCOMPARE(colored(*label(qApp->font())), 0);
    }

    void noSourceFileHoldsAYellow() {
        const QRegularExpression hex("#([0-9a-fA-F]{8}|[0-9a-fA-F]{6})\\b"), triple("(?:QColor|qRgba?|rgba?)\\(\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})");
        int files = 0, colors = 0;
        for (const char* folder : {"/src", "/resources/stylesheets", "/data"}) {
            QDirIterator it(QStringLiteral(RP_SOURCE_DIR) + folder, {"*.h", "*.cpp", "*.qss", "*.json"}, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                QFile file(it.next());
                QVERIFY(file.open(QIODevice::ReadOnly));
                const QString text = QString::fromUtf8(file.readAll());
                files++;
                for (auto m = hex.globalMatch(text); m.hasNext();) {
                    const QString found = m.next().captured(1);
                    const QColor color("#" + found.left(6));             // written #RRGGBB or #RRGGBBAA here
                    colors++;
                    QVERIFY2(!Theme::isYellow(color), qPrintable(file.fileName() + " holds the yellow #" + found));
                }
                for (auto m = triple.globalMatch(text); m.hasNext();) {
                    const auto found = m.next();
                    colors++;
                    QVERIFY2(!Theme::isYellow(QColor(found.captured(1).toInt(), found.captured(2).toInt(), found.captured(3).toInt())),
                             qPrintable(file.fileName() + " holds the yellow " + found.captured()));
                }
            }
        }
        QVERIFY(files > 10);
        QVERIFY(colors > 10);
    }

    void theChosenRowOfAListIsRedOnEverySystem() {
        QApplication::setStyle(new SystemStyle);
        Theme::install(*qApp);
        ComboBox box;
        box.addItems({"E-DISTRICT", "OLYMPUS", "BROKEN MOON"});
        box.setCurrentIndex(1);
        box.move(300, 200);
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        box.showPopup();
        QAbstractItemView* list = box.view();
        QVERIFY(QTest::qWaitForWindowExposed(list->window()));
        const QImage shot = list->viewport()->grab().toImage();
        const auto color = [&](int row) {                    // in the free part of the row, right of the name
            return shot.pixelColor(shot.width() - 9, list->visualRect(box.model()->index(row, 0)).center().y());
        };
        QCOMPARE(color(1), colors().accent);
        QCOMPARE(color(0), colors().background);
        box.hidePopup();
    }

    void menusAndTipsAreSetInTheAppsTypefaceOnEverySystem() {
        const auto check = [] {
            QWidget page;
            page.move(300, 200);
            page.resize(200, 100);
            page.show();
            QVERIFY(QTest::qWaitForWindowExposed(&page));
            QMenu menu(&page);
            menu.addAction("Done");
            menu.ensurePolished();
            QCOMPARE(QFontInfo(menu.font()).family(), QString("Cousine"));
            QCOMPARE(QFontInfo(menu.font()).pixelSize(), 15);
            QToolTip::showText(QPoint(350, 250), "ENERGY BANK: 48% OF THE ODDS", &page);
            QWidget* tip = nullptr;
            for (QWidget* w : QApplication::topLevelWidgets()) if (w->inherits("QTipLabel") && w->isVisible()) tip = w;
            QVERIFY(tip);
            QCOMPARE(QFontInfo(tip->font()).family(), QString("Cousine"));
            QCOMPARE(QFontInfo(tip->font()).pixelSize(), 15);
            QMessageBox box(QMessageBox::NoIcon, "Ring Predictor V2", "Ring Predictor is already running.", QMessageBox::Ok, &page);
            box.ensurePolished();
            // smoothed in gray as well: with colored edges, black, white and red are no longer all there is to see
            for (QWidget* w : {static_cast<QWidget*>(&menu), tip, static_cast<QWidget*>(&box)}) {
                const QImage shot = w->grab().toImage();
                int edges = 0;
                for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) {
                    const QColor c = shot.pixelColor(x, y);
                    edges += qAbs(c.green() - c.blue()) > 8 || c.green() > c.red() + 8;
                }
                QVERIFY2(edges == 0, qPrintable(QString("%1: %2 pixels").arg(w->metaObject()->className()).arg(edges)));
            }
            QToolTip::hideText();
        };
        bringSystemFonts();
        Theme::install(*qApp);
        check();
        bringSystemFonts();                        // Windows hands them out again when its light or dark mode changes
        check();
    }

    void theAppWearsTheTheme() {
        Theme::install(*qApp);
        QCOMPARE(qApp->palette().color(QPalette::Window), QColor("#000000"));
        QCOMPARE(qApp->palette().color(QPalette::WindowText), QColor("#FFFFFF"));
        QCOMPARE(qApp->palette().color(QPalette::Highlight), QColor("#FF0000"));
        QCOMPARE(qApp->palette().color(QPalette::HighlightedText), QColor("#000000"));
        QCOMPARE(QFontInfo(qApp->font()).family(), QString("Cousine"));
        QVERIFY(!qApp->styleSheet().isEmpty());
        QCOMPARE(colors().accent, QColor("#FF0000"));
    }
};

QTEST_MAIN(TestTheme)
#include "tst_theme.moc"
