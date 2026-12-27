#include "Theme.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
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
    {"background", &ThemeColors::background},
    {"on-accent", &ThemeColors::onAccent},
    {"raised", &ThemeColors::raised},
    {"accent", &ThemeColors::accent},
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

// One style on every system. Windows' own paints the chosen row of a list in a blue of its own, whatever the palette says.
class Style : public QProxyStyle {
public:
    Style() : QProxyStyle(QStringLiteral("Fusion")) {}
    using QProxyStyle::polish;
    // Menus, tips and message boxes get their fonts from the system. The style sheet replaces typeface and size, and this
    // the smoothing. It asks for the font of the widget's class: the widget itself is given it only after this.
    void polish(QWidget* widget) override {
        QProxyStyle::polish(widget);
        if (QApplication::font(widget).styleStrategy() & kSmoothing) return;
        QFont font = widget->testAttribute(Qt::WA_SetFont) ? widget->font() : QFont();
        font.setStyleStrategy(kSmoothing);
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
        {"Text on a page", c.text, c.background},
        {"Small print on a page", c.textSecondary, c.background},
        {"Text on a red button, card, map button, badge or warning", c.onAccent, c.accent},
        {"Text on a red button under the pointer", c.onAccent, c.accentHover},
        {"The navigation bar's labels", c.onAccent, c.accent},
        {"The label of the page that is open, and UPLOAD, in the navigation bar", c.text, c.background},
        {"Text on an outlined control under the pointer", c.text, c.raised},
        {"Small print on an outlined control under the pointer", c.textSecondary, c.raised},
        {"Text on a switched-off red button", c.text, c.accentInactive},
        {"Place names on the map, against their outline", c.text, c.background},
        {"Text on the overlay", c.text, c.background},
        {"Small print on the overlay", c.textSecondary, c.background},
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

bool Theme::loadFonts() {
    static const bool loaded = [] {
        bool ok = true;
        for (const char* file : {":/fonts/Cousine-Regular.ttf", ":/fonts/Cousine-Bold.ttf"}) ok = QFontDatabase::addApplicationFont(QLatin1String(file)) >= 0 && ok;
        return ok;
    }();
    return loaded;
}

QFont Theme::font(double pixels, bool bold) {
    QFont f;
    f.setFamilies({QStringLiteral("Cousine"), QStringLiteral("Liberation Mono"), QStringLiteral("Courier New")});
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPixelSize(std::max(1, int(std::lround(pixels))));
    f.setBold(bold);
    if (pixels >= 24) f.setLetterSpacing(QFont::PercentageSpacing, 95.5);
    f.setStyleStrategy(kSmoothing);
    return f;
}

QIcon Theme::appIcon() {
    const ThemeColors colors;                      // the built-in ones: the icon is the same under every style sheet
    QIcon icon;
    for (int side : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap tile(side, side);
        tile.fill(colors.accent);
        const int inset = qRound(side * 5 / 16.0);  // the square is 3/8 as wide as the tile; tools/make_icon.py does the same
        QPainter painter(&tile);
        painter.fillRect(inset, inset, side - 2 * inset, side - 2 * inset, colors.onAccent);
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
    p.setColor(QPalette::AlternateBase, c.raised);
    p.setColor(QPalette::Button, c.background);
    p.setColor(QPalette::ToolTipBase, c.background);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText, QPalette::BrightText}) p.setColor(role, c.text);
    p.setColor(QPalette::PlaceholderText, c.textSecondary);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.onAccent);
    p.setColor(QPalette::Link, c.text);
    p.setColor(QPalette::LinkVisited, c.text);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, role, c.textSecondary);
    app.setPalette(p);
    app.setFont(font(15));
    app.setStyleSheet(theme.styleSheet());
    app.setWindowIcon(appIcon());
}

const Theme& Theme::current() { return installed(); }
const ThemeColors& colors() { return installed().colors(); }

} // namespace rp
