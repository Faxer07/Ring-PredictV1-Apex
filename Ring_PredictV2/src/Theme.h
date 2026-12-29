// The look: a few colors, one typeface and one measure for rounded corners. The colors are written once, at the top
// of resources/stylesheets/theme.qss; this class reads them from there, fills them into the style sheet's rules,
// and hands them to the widgets that paint themselves (buttons, cards, the map, the charts, the overlay).
#pragma once

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QList>
#include <QString>
#include <QStringList>

class QApplication;

namespace rp {

struct ThemeColors {
    QColor background{0x00, 0x00, 0x00};       // windows, pages, the overlay
    QColor surface{0x12, 0x12, 0x12};          // cards: what stands together on a page
    QColor raised{0x1F, 0x1F, 0x1F};           // a button, field or list on them
    QColor raisedHover{0x2E, 0x2E, 0x2E};      // the same under the pointer
    QColor line{0x2A, 0x2A, 0x2A};             // hairlines around cards and between rows
    QColor outline{0x61, 0x61, 0x61};          // the line around what can be pressed or filled in
    QColor accent{0xFF, 0x00, 0x00};           // red marks: lines, bars, rings, the map's shading, the open page
    QColor accentFill{0xEB, 0x00, 0x00};       // red areas with white text, a shade deeper so that it can be read
    QColor accentHover{0xC8, 0x00, 0x00};      // the same under the pointer
    QColor accentInactive{0x80, 0x00, 0x00};   // the same switched off, and the part of a meter that is not filled
    QColor text{0xFF, 0xFF, 0xFF};             // what you read
    QColor textSecondary{0xA8, 0xA8, 0xA8};    // small print
    QColor onAccent{0xFF, 0xFF, 0xFF};         // text on red
};

// Rounded corners, in pixels: cards and the map; buttons and fields; badges and the legend's boxes
inline constexpr double kCardRadius = 10, kControlRadius = 6, kBadgeRadius = 4;

// How strongly the map is shaded red where the last ring is likely to close: first where 8 in 10 games end,
// then, on top of that, where half of them do. The legend's two boxes are painted the same way.
inline constexpr double kMostShade = .30, kHalfShade = .52;

// One way text meets a background somewhere in the app
struct TextPair {
    QString what;
    QColor text, background;
};

class Theme {
public:
    Theme();                                   // the style sheet built into the program
    // A style sheet whose first comment defines the colors: "@accent: #FF0000;" and so on.
    // A color it leaves out or writes wrongly keeps its built-in value, and problems() says which.
    explicit Theme(const QString& sheet);

    // resources/stylesheets/theme.qss beside the program when that file exists, else the built-in one
    static Theme load();

    const ThemeColors& colors() const { return colors_; }
    QString styleSheet() const { return sheet_; }          // the rules, with every color filled in
    QStringList problems() const { return problems_; }     // empty when the sheet is sound and all text is legible
    // Every pairing of text and background the app uses
    QList<TextPair> textPairs() const;

    static double contrast(const QColor& a, const QColor& b);      // WCAG 2 contrast ratio, 1 to 21
    static bool isYellow(const QColor& color);

    static bool loadFonts();                                       // Barlow, from the program's resources
    // Sentences, and names as they are written: Barlow at a size in pixels. Below 15 it is a little heavier (medium), as thin
    // light strokes fade on black.
    static QFont font(double pixels, bool bold = false);
    // Capitals, buttons, headlines and figures: the semi condensed cut, semi-bold, and bold from 24 pixels up.
    // Below that size the letters are set a little apart, as small capitals want.
    static QFont display(double pixels);

    // The logo, a black square, on a red tile: what the title bar and the taskbar show. resources/app.ico is the
    // same picture as a file, for the program in Explorer.
    static QIcon appIcon();

    // Fonts, palette, style sheet and icon for the whole app. Afterwards colors() below gives this theme's colors.
    static void install(QApplication& app);
    static void install(QApplication& app, const Theme& theme);
    static const Theme& current();

private:
    ThemeColors colors_;
    QString sheet_;
    QStringList problems_;
};

// The colors of the installed theme (the built-in ones until a theme is installed)
const ThemeColors& colors();

} // namespace rp
