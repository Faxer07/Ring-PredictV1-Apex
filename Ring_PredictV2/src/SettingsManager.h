// What the app remembers between sessions, kept in a small JSON file (config.json) that can also be edited by hand.
#pragma once

#include <QList>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>

namespace rp {

struct Settings {
    QString captureHotkey = "ALT+Z";
    QString overlayHotkey = "ALT+Y";
    bool overlayEnabled = true;
    int overlayOpacity = 70;           // percent, 0 to 100
    QRect overlayGeometry;             // screen pixels; not valid until the overlay has been placed once
    QString initialMap = "E-DISTRICT"; // the map and ring the Home page opens on
    int initialRing = 2;

    bool operator==(const Settings&) const = default;
};

// The overlay's size when it first appears, and the smallest it can be made and still be read
inline constexpr QSize kOverlaySize{440, 190}, kOverlayMinimum{352, 152};
// Where the overlay first appears: horizontally centered, in the upper part of the screen, clear of the crosshair
QRect defaultOverlayRect(const QRect& screen);
// The saved overlay rectangle, moved and shrunk as needed so all of it is on a screen that still exists.
// `screens` lists the available area of each screen, primary first.
QRect fitToScreens(const QRect& wanted, const QList<QRect>& screens);

class SettingsManager : public QObject {
    Q_OBJECT
public:
    explicit SettingsManager(const QString& file, QObject* parent = nullptr);

    // config.json in the user's configuration folder for this app
    static QString defaultFile();

    QString file() const { return file_; }
    const Settings& settings() const { return settings_; }
    // Why the last save failed, without a full stop; empty when it worked
    QString saveError() const { return saveError_; }

    // Reads the file. A missing or damaged file gives the defaults; values out of range are repaired.
    void load();

    // Each of these saves at once and emits changed() when the value is different from before
    void setHotkeys(const QString& capture, const QString& overlay);
    void setOverlayEnabled(bool enabled);
    void setOverlayOpacity(int percent);
    void setOverlayGeometry(const QRect& geometry);

signals:
    void changed();

private:
    void apply(const Settings& next);
    void save();

    QString file_, saveError_;
    Settings settings_;
};

} // namespace rp
