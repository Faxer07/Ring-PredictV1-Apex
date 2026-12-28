// The theme: black, red and white, legible everywhere, and no yellow left over from V1.
#include <memory>

#include <QtTest>

#include <QApplication>
#include <QDirIterator>
#include <QFontDatabase>
#include <QFontInfo>
#include <QIcon>
#include <QImageReader>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProxyStyle>
#include <QRawFont>
#include <QRegularExpression>
#include <QTextLayout>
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

    // The logo is a small black square (build specification, section 8). The icon is that square on a red tile with
    // rounded corners.
    static void isTheLogo(const QImage& picture) {
        const QImage image = picture.convertToFormat(QImage::Format_ARGB32);
        const int side = image.width();
        QCOMPARE(image.height(), side);
        const int inset = qRound(side * 5 / 16.0);
        for (const QPoint& corner : {QPoint(0, 0), QPoint(side - 1, 0), QPoint(0, side - 1), QPoint(side - 1, side - 1)})
            QVERIFY2(image.pixelColor(corner).alpha() < 128, qPrintable(QString("%1 px, at %2,%3").arg(side).arg(corner.x()).arg(corner.y())));
        for (const QPoint& red : {QPoint(side / 2, 0), QPoint(0, side / 2), QPoint(side - 1, side / 2), QPoint(inset - 1, inset - 1), QPoint(side - inset, side - inset)})
            QVERIFY2(image.pixelColor(red) == QColor("#FF0000"), qPrintable(QString("%1 px, at %2,%3").arg(side).arg(red.x()).arg(red.y())));
        for (const QPoint& black : {QPoint(inset, inset), QPoint(side / 2, side / 2), QPoint(side - inset - 1, side - inset - 1)})
            QVERIFY2(image.pixelColor(black) == QColor("#000000"), qPrintable(QString("%1 px, at %2,%3").arg(side).arg(black.x()).arg(black.y())));
    }

    void theAppIconIsTheLogoOnARedTile() {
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
        QCOMPARE(c.onAccent, QColor("#FFFFFF"));
        // everything that is neither black, red nor white is a gray: no hue of its own
        for (const QColor& gray : {c.surface, c.raised, c.raisedHover, c.line, c.outline, c.textSecondary}) {
            QCOMPARE(gray.red(), gray.green());
            QCOMPARE(gray.green(), gray.blue());
        }
        // and every red is a red alone
        for (const QColor& red : {c.accent, c.accentFill, c.accentHover, c.accentInactive}) {
            QVERIFY(red.red() >= 0x80);
            QCOMPARE(red.green(), 0);
            QCOMPARE(red.blue(), 0);
        }
    }

    // Black page, card on it, control on the card, control under the pointer: each a step lighter than the one below
    void whatLiesOnTopIsLighter() {
        const ThemeColors c = Theme().colors();
        QVERIFY(c.background.lightness() < c.surface.lightness());
        QVERIFY(c.surface.lightness() < c.raised.lightness());
        QVERIFY(c.raised.lightness() < c.raisedHover.lightness());
        QVERIFY(c.surface.lightness() < c.line.lightness());
        QVERIFY(c.line.lightness() < c.outline.lightness());
        // the line around something that can be pressed shows on the page and on a card (WCAG 2.1, 1.4.11: 3 to 1)
        for (const QColor& under : {c.background, c.surface}) QVERIFY(Theme::contrast(c.outline, under) >= 3);
    }

    void contrastFollowsTheWcagFormula() {
        QCOMPARE(Theme::contrast(QColor("#FFFFFF"), QColor("#000000")), 21.0);
        QCOMPARE(Theme::contrast(QColor("#000000"), QColor("#FFFFFF")), 21.0);
        QVERIFY(std::abs(Theme::contrast(QColor("#FF0000"), QColor("#000000")) - 5.25) < 0.01);
        QVERIFY(std::abs(Theme::contrast(QColor("#FFFFFF"), QColor("#FF0000")) - 4.0) < 0.01);   // why areas with white text are a deeper red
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
        for (const QColor& color : {c.background, c.surface, c.raised, c.raisedHover, c.line, c.outline, c.accent, c.accentFill, c.accentHover, c.accentInactive, c.text, c.textSecondary, c.onAccent})
            QVERIFY2(!Theme::isYellow(color), qPrintable(color.name()));
        for (const TextPair& p : theme.textPairs()) { QVERIFY(!Theme::isYellow(p.text)); QVERIFY(!Theme::isYellow(p.background)); }
    }

    // Colors are written once, at the top of the style sheet, and nowhere else
    void theStyleSheetNamesNoColorOfItsOwn() {
        const QString sheet = Theme().styleSheet();
        QVERIFY(!sheet.isEmpty());
        QVERIFY2(!sheet.contains('@'), "a color name was left unresolved");
        QVERIFY(sheet.contains(Theme().colors().accentFill.name(), Qt::CaseInsensitive));
        QVERIFY(sheet.contains(Theme().colors().surface.name(), Qt::CaseInsensitive));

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
        const QString built = Theme().colors().accentFill.name().toUpper();
        QVERIFY(raw.contains(built));
        raw.replace(built, "#D01010");
        const Theme theme(raw);
        QVERIFY2(theme.problems().isEmpty(), qPrintable(theme.problems().join(' ')));
        QCOMPARE(theme.colors().accentFill, QColor("#D01010"));
        QCOMPARE(theme.colors().accent, QColor("#FF0000"));                      // the others stay
        QVERIFY(theme.styleSheet().contains("#d01010", Qt::CaseInsensitive));
        QVERIFY(!theme.styleSheet().contains(built, Qt::CaseInsensitive));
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

    // A color that does not exist is told once, and the rule that uses it still does the rest of its work
    void aColorTheThemeDoesNotHaveIsTold() {
        const Theme theme(QStringLiteral("/* @banana: #FFFFFF; */ QMenu { color: @apple; padding: 4px; }"));
        const QString told = theme.problems().join(' ');
        QCOMPARE(told.count("@banana"), 1);
        QCOMPARE(told.count("@apple"), 1);
        QCOMPARE(theme.styleSheet(), QString("QMenu { color: #ffffff; padding: 4px; }"));
    }

    // A theme file that would make text unreadable is reported, so the app can say so
    void aThemeFileWithUnreadableTextIsReported() {
        const Theme theme(QStringLiteral("/* @text-secondary: #333333; */"));
        QCOMPARE(theme.colors().textSecondary, QColor("#333333"));
        QVERIFY(theme.problems().join(' ').contains("4.5"));
    }

    // Five drawings: three weights for sentences, two of the narrower cut for capitals, buttons, headlines and figures.
    // Each has to be the file it is meant to be, not the system's idea of a bolder or narrower one. Small print has a weight of
    // its own: strokes of a single pixel, light on black, would be drawn half as bright as their color.
    void theTypefaceIsBarlow() {
        QVERIFY(Theme::loadFonts());
        const struct { const char* what; QFont font; const char* family; const char* file; } cuts[] = {
            {"text", Theme::font(15), "Barlow", "Barlow-Regular"},
            {"small print", Theme::font(14), "Barlow", "Barlow-Medium"},
            {"the smallest print", Theme::font(11), "Barlow", "Barlow-Medium"},
            {"strong text", Theme::font(15, true), "Barlow", "Barlow-SemiBold"},
            {"a label", Theme::display(15), "Barlow Semi Condensed", "BarlowSemiCondensed-SemiBold"},
            {"a headline", Theme::display(40), "Barlow Semi Condensed", "BarlowSemiCondensed-Bold"},
        };
        for (const auto& cut : cuts) {
            QVERIFY2(QFontInfo(cut.font).family().startsWith(cut.family), qPrintable(QFontInfo(cut.font).family()));
            QVERIFY(!QFontInfo(cut.font).fixedPitch());
            // the table named "head" holds a checksum of the whole file, so it tells the files apart
            const QRawFont meant(QStringLiteral(":/fonts/%1.ttf").arg(cut.file), 15);
            QVERIFY2(meant.isValid(), cut.file);
            QVERIFY2(!meant.fontTable("head").isEmpty() && QRawFont::fromFont(cut.font).fontTable("head") == meant.fontTable("head"), cut.what);
        }
        QCOMPARE(Theme::font(15).pixelSize(), 15);
        QCOMPARE(Theme::display(40).pixelSize(), 40);
    }

    // Letters that are set on whole pixels stand unevenly in small print, "REC ORDED GAM ES", and a face that the system makes
    // bolder has every letter a pixel wider. So the place of each is compared with what the typeface's file says.
    void everyLetterStandsWhereItWasDrawn() {
        QVERIFY(Theme::loadFonts());
        const QString text = QStringLiteral("BASED ON THE 543 RECORDED GAMES THAT ENDED WHERE THIS RING, Between Stadium and The Lotus");
        for (const int size : {12, 13, 14, 15, 16, 17, 19, 22, 24, 34, 44}) {
            const struct { QFont font; const char* file; } cuts[] = {
                {Theme::font(size), size < 15 ? "Barlow-Medium" : "Barlow-Regular"}, {Theme::font(size, true), "Barlow-SemiBold"},
                {Theme::display(size), size < 24 ? "BarlowSemiCondensed-SemiBold" : "BarlowSemiCondensed-Bold"},
            };
            for (const auto& cut : cuts) {
                QFont font = cut.font;
                font.setLetterSpacing(QFont::PercentageSpacing, 100);
                font.setKerning(false);
                const QRawFont large(QStringLiteral(":/fonts/%1.ttf").arg(cut.file), 1000);
                const QList<QPointF> steps = large.advancesForGlyphIndexes(large.glyphIndexesForString(text));
                QCOMPARE(steps.size(), text.size());
                const QFontMetricsF metrics(font);
                double place = 0, off = 0;
                for (int i = 0; i < text.size(); i++) {
                    place += steps[i].x() * size / 1000;
                    off = std::max(off, qAbs(metrics.horizontalAdvance(text.left(i + 1)) - place));
                }
                QVERIFY2(off < 1, qPrintable(QStringLiteral("%1 at %2 px: a letter stands %3 px off in a line of %4 px").arg(cut.file).arg(size).arg(off).arg(place)));
            }
        }
    }

    // And it is painted there, also between two pixels. A row of the letter I shows it: the middle of each can be measured.
    void lettersArePaintedWhereTheyStand() {
        QVERIFY(Theme::loadFonts());
        for (const QFont& font : {Theme::font(13), Theme::font(14), Theme::font(15), Theme::font(14, true), Theme::display(13), Theme::display(15), Theme::display(19)}) {
            const int letters = 24, from = 10;
            const double step = QFontMetricsF(font).horizontalAdvance(QString(letters, 'I')) / letters;
            QImage image(int(step * letters) + 2 * from, 40, QImage::Format_RGB32);
            image.fill(Qt::black);
            QPainter painter(&image);
            painter.setPen(Qt::white);
            painter.setFont(font);
            painter.drawText(QPointF(from, 30), QString(letters, 'I'));
            painter.end();
            QList<double> off;
            for (int i = 0; i < letters; i++) {
                const double middle = from + (i + .5) * step;
                double ink = 0, sum = 0;
                for (int x = int(middle - step / 2); x <= int(middle + step / 2); x++) for (int y = 0; y < image.height(); y++) {
                    const double here = qGreen(image.pixel(x, y));
                    ink += here;
                    sum += here * (x + .5);
                }
                QVERIFY(ink > 0);
                off << sum / ink - middle;
            }
            const double apart = *std::max_element(off.begin(), off.end()) - *std::min_element(off.begin(), off.end());
            qInfo() << font.families().first() << font.pixelSize() << "px, a letter every" << step << "px:" << apart << "px between the one furthest left and the one furthest right of its place";
            QVERIFY2(apart < .5, qPrintable(QStringLiteral("%1 px").arg(apart)));
        }
    }

    // Barlow has the Latin letters. A folder or a location may be named in others: those come from a font of the system.
    void namesInOtherScriptsCanBeRead() {
        QVERIFY(Theme::loadFonts());
        const std::pair<QFontDatabase::WritingSystem, QString> names[] = {
            {QFontDatabase::Latin, QStringLiteral("J\u00f6rg \u2013 S\u00e3o \u0141\u00f3d\u017a")},
            {QFontDatabase::Cyrillic, QStringLiteral("C:\\Users\\\u0418\u0432\u0430\u043d\\data")},
            {QFontDatabase::Greek, QStringLiteral("\u03a3\u03c4\u03ac\u03b4\u03b9\u03bf")},
        };
        for (const auto& [script, name] : names) {
            if (QFontDatabase::families(script).isEmpty()) QSKIP("no font for these letters here, as on Windows without a display");
            QTextLayout layout(name, Theme::font(15));
            layout.beginLayout();
            layout.createLine();
            layout.endLayout();
            int letters = 0;
            for (const QGlyphRun& run : layout.glyphRuns()) for (const quint32 glyph : run.glyphIndexes()) {
                QVERIFY2(glyph != 0, qPrintable(name + " has a letter that " + run.rawFont().familyName() + " lacks"));
                letters++;
            }
            QVERIFY(letters > 5);
        }
    }

    // Small capitals need a little air between them; big ones and sentences are set as the typeface has them
    void smallLabelsAreSetALittleWider() {
        QVERIFY(Theme::loadFonts());
        QCOMPARE(Theme::display(14).letterSpacingType(), QFont::PercentageSpacing);
        QVERIFY(Theme::display(14).letterSpacing() > 100);
        for (const QFont& font : {Theme::display(40), Theme::font(15), Theme::font(15, true)})
            QVERIFY(font.letterSpacing() == 0 || font.letterSpacing() == 100);
    }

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
        for (const int pixels : {12, 13, 15, 20, 44}) for (const QFont& font : {Theme::font(pixels), Theme::font(pixels, true), Theme::display(pixels)}) QCOMPARE(colored(*label(font)), 0);
        Theme::install(*qApp);
        QCOMPARE(colored(*label(qApp->font())), 0);
    }

    // No source file, style sheet or data file carries one of V1's yellows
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
            const double scale = shot.devicePixelRatio();
            return shot.pixelColor(shot.width() - int(9 * scale), int(list->visualRect(box.model()->index(row, 0)).center().y() * scale));
        };
        QCOMPARE(color(1), colors().accentFill);
        QCOMPARE(color(0), colors().raised);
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
            QCOMPARE(QFontInfo(menu.font()).family(), QString("Barlow"));
            QCOMPARE(QFontInfo(menu.font()).pixelSize(), 15);
            QCOMPARE(QFontMetricsF(menu.font()).horizontalAdvance("Reset Position and Size"), QFontMetricsF(Theme::font(15)).horizontalAdvance("Reset Position and Size"));
            QToolTip::showText(QPoint(350, 250), "Energy Bank: 48% of the odds", &page);
            QWidget* tip = nullptr;
            for (QWidget* w : QApplication::topLevelWidgets()) if (w->inherits("QTipLabel") && w->isVisible()) tip = w;
            QVERIFY(tip);
            QCOMPARE(QFontInfo(tip->font()).family(), QString("Barlow"));
            QCOMPARE(QFontInfo(tip->font()).pixelSize(), 15);
            QCOMPARE(QFontMetricsF(tip->font()).horizontalAdvance("Energy Bank: 48% of the odds"), QFontMetricsF(Theme::font(15)).horizontalAdvance("Energy Bank: 48% of the odds"));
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
        QCOMPARE(qApp->palette().color(QPalette::Highlight), colors().accentFill);
        QCOMPARE(qApp->palette().color(QPalette::HighlightedText), QColor("#FFFFFF"));
        QCOMPARE(QFontInfo(qApp->font()).family(), QString("Barlow"));
        QVERIFY(!qApp->styleSheet().isEmpty());
        QCOMPARE(colors().accent, QColor("#FF0000"));
    }
};

QTEST_MAIN(TestTheme)
#include "tst_theme.moc"
