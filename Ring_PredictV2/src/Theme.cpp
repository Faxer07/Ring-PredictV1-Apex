#include "Theme.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QProxyStyle>
#include <QRegularExpression>
#include <QWidget>

namespace rp {

namespace {

const char* const kBuiltInSheet = ":/stylesheets/theme.qss";
// Text at least this far from its background (WCAG 2, level AA for normal text)
const double kLegible = 4.5;

struct Slot {
    const char* name;
    QColor ThemeColors::* color;
};
// Longest names first, so "@accent-hover" is filled in before "@accent" could claim its start
const Slot kSlots[] = {
    {"accent-inactive", &ThemeColors::accentInactive},
    {"text-secondary", &ThemeColors::textSecondary},
    {"accent-hover", &ThemeColors::accentHover},
    {"raised-hover", &ThemeColors::raisedHover},
    {"accent-fill", &ThemeColors::accentFill},
    {"background", &ThemeColors::background},
    {"on-accent", &ThemeColors::onAccent},
    {"outline", &ThemeColors::outline},
    {"surface", &ThemeColors::surface},
    {"raised", &ThemeColors::raised},
    {"accent", &ThemeColors::accent},
    {"line", &ThemeColors::line},
    {"text", &ThemeColors::text},
};

QString readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// One color channel, 0 to 255, as the share of light it gives off
double linear(int channel) {
    const double v = channel / 255.0;
    return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }

// White text on black gets colored edges when it is smoothed with the red, green and blue stripes of the screen
const QFont::StyleStrategy kSmoothing = QFont::NoSubpixelAntialias;

// How the letters of a font are drawn. Left to itself, Qt sets them on whole pixels on a Windows screen without scaling, and
// small print gets gaps: "REC ORDED GAM ES". It has the newer text engine draw them, as it does on a scaled screen, once it is
// told how far to fit them to the pixels: small ones in height, for level lines, and larger ones not at all.
void setDrawing(QFont& font) {
    font.setStyleStrategy(kSmoothing);
    font.setHintingPreference(font.pixelSize() > 16 ? QFont::PreferNoHinting : QFont::PreferVerticalHinting);
}

// One style on every system. Windows' own paints the chosen row of a list in a blue of its own, whatever the palette says.
class Style : public QProxyStyle {
public:
    Style() : QProxyStyle(QStringLiteral("Fusion")) {}
    using QProxyStyle::polish;
    // Menus, tips and message boxes get their fonts from the system. The style sheet replaces typeface and size, and this
    // the way they are drawn. It asks for the font of the widget's class: the widget itself is given it only after this.
    void polish(QWidget* widget) override {
        QProxyStyle::polish(widget);
        if (QApplication::font(widget).styleStrategy() & kSmoothing) return;
        QFont font = widget->testAttribute(Qt::WA_SetFont) ? widget->font() : QFont();
        setDrawing(font);
        widget->setFont(font);
    }
};

Theme& installed() {
    static Theme theme;
    return theme;
}

} // namespace

Theme::Theme() : Theme(readFile(kBuiltInSheet)) {}

Theme::Theme(const QString& sheet) {
    // The definitions sit in the first comment
    const qsizetype open = sheet.indexOf("/*"), close = open < 0 ? -1 : sheet.indexOf("*/", open);
    const QString head = close < 0 ? QString() : sheet.mid(open, close - open);
    static const QRegularExpression definition("@([a-z][a-z-]*)[ \\t]*:[ \\t]*([^;\\n]*);"), color("^#[0-9a-fA-F]{6}$");
    QStringList given;
    for (auto it = definition.globalMatch(head); it.hasNext();) {
        const auto found = it.next();
        const QString name = found.captured(1), value = found.captured(2).trimmed();
        const auto slot = std::find_if(std::begin(kSlots), std::end(kSlots), [&](const Slot& s) { return name == QLatin1String(s.name); });
        if (slot == std::end(kSlots)) { problems_ << QStringLiteral("@%1 is not one of the theme's colors, so it is ignored.").arg(name); continue; }
        if (!color.match(value).hasMatch()) {
            problems_ << QStringLiteral("@%1 is \"%2\", which is not a color written like #FF0000. The built-in %3 is used.").arg(name, value, (colors_.*slot->color).name().toUpper());
            continue;
        }
        colors_.*slot->color = QColor(value);
        given << name;
    }
    if (!head.isEmpty())
        for (const Slot& s : kSlots)
            if (!given.contains(QLatin1String(s.name)) && !problems_.join(' ').contains("@" + QLatin1String(s.name) + " "))
                problems_ << QStringLiteral("@%1 is not defined. The built-in %2 is used.").arg(QLatin1String(s.name), (colors_.*s.color).name().toUpper());

    // The rules: comments out, colors in
    sheet_ = sheet;
    static const QRegularExpression comment("/\\*.*?\\*/", QRegularExpression::DotMatchesEverythingOption);
    sheet_.remove(comment);
    for (const Slot& s : kSlots) sheet_.replace("@" + QLatin1String(s.name), (colors_.*s.color).name());
    static const QRegularExpression unknown("@[A-Za-z][A-Za-z-]*");
    for (auto it = unknown.globalMatch(sheet_); it.hasNext();) problems_ << QStringLiteral("A rule uses %1, which is not one of the theme's colors.").arg(it.next().captured());
    sheet_.replace(unknown, colors_.text.name());
    sheet_ = sheet_.trimmed();

    for (const TextPair& p : textPairs()) {
        const double ratio = contrast(p.text, p.background);
        if (ratio < kLegible)
            problems_ << QStringLiteral("%1: %2 on %3 is %4 to 1. Under 4.5 to 1 is hard to read.")
                .arg(p.what, p.text.name().toUpper(), p.background.name().toUpper(), QString::number(ratio, 'f', 1));
    }
}

Theme Theme::load() {
    const QString beside = QCoreApplication::applicationDirPath() + "/resources/stylesheets/theme.qss";
    const QString sheet = readFile(beside);
    return sheet.isEmpty() ? Theme() : Theme(sheet);
}

QList<TextPair> Theme::textPairs() const {
    const ThemeColors& c = colors_;
    return {
        {"Text on a page, on the overlay, and of place names against their outline", c.text, c.background},
        {"Small print on a page, on the overlay and in the navigation bar", c.textSecondary, c.background},
        {"Text on a card", c.text, c.surface},
        {"Small print on a card", c.textSecondary, c.surface},
        {"Text on a gray button, a field or a list", c.text, c.raised},
        {"Small print on a gray button, a field or a list", c.textSecondary, c.raised},
        {"Text on a control under the pointer", c.text, c.raisedHover},
        {"Small print on a control under the pointer", c.textSecondary, c.raisedHover},
        {"Text on a red button, card, map button or badge", c.onAccent, c.accentFill},
        {"Text on a red button under the pointer", c.onAccent, c.accentHover},
        {"Text on a switched-off red button", c.onAccent, c.accentInactive},
    };
}

double Theme::contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Yellow, gold, khaki and olive: the hues of V1's signal color, unless too gray or too dark to read as a color
bool Theme::isYellow(const QColor& color) {
    const QColor c = color.toHsv();
    return c.hsvHue() >= 38 && c.hsvHue() <= 72 && c.hsvSaturationF() >= 0.25 && c.valueF() >= 0.2;
}

namespace {
// The names the four files go by on this system
QStringList& ownFamilies() {
    static QStringList names;
    return names;
}

// The font interface Qt uses on Windows sorts a typeface into families that know regular and bold only. A semi-bold file is
// a family of its own there, "Barlow SemiBold", and is asked for by that name: as a bolder "Barlow" it can come with every
// letter a pixel wider than it was drawn. The bold file is asked for by its style, or a semi-bold one made bolder can come.
QFont fontOf(const QString& family, double pixels, QFont::Weight weight) {
    const QString semiBold = family + QStringLiteral(" SemiBold");
    const bool byItsName = weight == QFont::DemiBold && ownFamilies().contains(semiBold);
    QFont f;
    f.setFamilies({byItsName ? semiBold : family, QStringLiteral("Segoe UI"), QStringLiteral("Liberation Sans"), QStringLiteral("Arial")});
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(std::max(1, int(std::lround(pixels))));
    f.setWeight(byItsName ? QFont::Normal : weight);
    if (weight == QFont::Bold) f.setStyleName(QStringLiteral("Bold"));
    setDrawing(f);
    return f;
}
}

bool Theme::loadFonts() {
    static const bool loaded = [] {
        bool ok = true;
        for (const char* file : {"Barlow-Regular", "Barlow-SemiBold", "BarlowSemiCondensed-SemiBold", "BarlowSemiCondensed-Bold"}) {
            const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1.ttf").arg(QLatin1String(file)));
            ok = id >= 0 && ok;
            if (id >= 0) ownFamilies() << QFontDatabase::applicationFontFamilies(id);
        }
        return ok;
    }();
    return loaded;
}

QFont Theme::font(double pixels, bool bold) { return fontOf(QStringLiteral("Barlow"), pixels, bold ? QFont::DemiBold : QFont::Normal); }

QFont Theme::display(double pixels) {
    const bool big = pixels >= 24;
    QFont f = fontOf(QStringLiteral("Barlow Semi Condensed"), pixels, big ? QFont::Bold : QFont::DemiBold);
    if (!big) f.setLetterSpacing(QFont::PercentageSpacing, 102.5);
    return f;
}

QIcon Theme::appIcon() {
    const ThemeColors colors;                      // the built-in ones: the icon is the same under every style sheet
    QIcon icon;
    for (int side : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap tile(side, side);
        tile.fill(Qt::transparent);
        // the corners are rounded by 7/32 of the tile and the square is 3/8 as wide as it; tools/make_icon.py does the same
        const int inset = qRound(side * 5 / 16.0);
        QPainter painter(&tile);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(0, 0, side, side), side * 7 / 32.0, side * 7 / 32.0);
        painter.fillPath(shape, colors.accent);
        painter.fillRect(inset, inset, side - 2 * inset, side - 2 * inset, colors.background);
        painter.end();
        icon.addPixmap(tile);
    }
    return icon;
}

void Theme::install(QApplication& app) { install(app, load()); }

void Theme::install(QApplication& app, const Theme& theme) {
    installed() = theme;
    loadFonts();
    app.setStyle(new Style);
    const ThemeColors& c = theme.colors();
    QPalette p;
    p.setColor(QPalette::Window, c.background);
    p.setColor(QPalette::Base, c.background);
    p.setColor(QPalette::AlternateBase, c.surface);
    p.setColor(QPalette::Button, c.raised);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(role, c.text);
    p.setColor(QPalette::Highlight, c.accentFill);
    p.setColor(QPalette::HighlightedText, c.onAccent);
    app.setPalette(p);
    app.setFont(font(15));
    app.setStyleSheet(theme.styleSheet());
    app.setWindowIcon(appIcon());
}

const Theme& Theme::current() { return installed(); }
const ThemeColors& colors() { return installed().colors(); }

} // namespace rp
