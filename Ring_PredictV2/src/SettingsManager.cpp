#include "SettingsManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

#include "Hotkey.h"

namespace rp {
namespace {

using json = nlohmann::ordered_json;

const QSize kOverlaySize(360, 150);
const QSize kOverlayMinimum(220, 96);

QString text(const json& j, const char* key, const QString& fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return fallback;
    return QString::fromStdString(it->get<std::string>());
}

int whole(const json& j, const char* key, int fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return fallback;
    const double v = it->get<double>();
    return std::isfinite(v) ? int(std::lround(std::clamp(v, -1e9, 1e9))) : fallback;
}

// A hotkey from the file: written the standard way, or the default when it is unusable
QString hotkeyText(const json& j, const char* key, const QString& fallback) {
    const Hotkey h = Hotkey::parse(text(j, key, fallback));
    return validateHotkey(h, Hotkey(), QString()).isEmpty() ? h.toString() : fallback;
}

} // namespace

QRect defaultOverlayRect(const QRect& screen) {
    const QSize size(std::min(kOverlaySize.width(), screen.width()), std::min(kOverlaySize.height(), screen.height()));
    const int x = screen.x() + (screen.width() - size.width()) / 2;
    const int y = screen.y() + std::min(int(std::lround(screen.height() * 0.14)), screen.height() - size.height());
    return QRect(QPoint(x, y), size);
}

QRect fitToScreens(const QRect& wanted, const QList<QRect>& screens) {
    if (screens.isEmpty()) return wanted.isValid() ? wanted : QRect(QPoint(0, 0), kOverlaySize);
    if (!wanted.isValid()) return defaultOverlayRect(screens.first());
    // the screen showing most of it; the primary screen when none shows any
    QRect home = screens.first();
    qint64 most = 0;
    for (const QRect& s : screens) {
        if (s.contains(wanted)) return wanted;
        const QRect shared = s.intersected(wanted);
        const qint64 area = shared.isValid() ? qint64(shared.width()) * shared.height() : 0;
        if (area > most) { most = area; home = s; }
    }
    const int w = std::min(std::max(wanted.width(), kOverlayMinimum.width()), home.width());
    const int h = std::min(std::max(wanted.height(), kOverlayMinimum.height()), home.height());
    const int x = std::clamp(wanted.x(), home.x(), home.x() + home.width() - w);
    const int y = std::clamp(wanted.y(), home.y(), home.y() + home.height() - h);
    return QRect(x, y, w, h);
}

SettingsManager::SettingsManager(const QString& file, QObject* parent) : QObject(parent), file_(file) {}

QString SettingsManager::defaultFile() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).filePath("config.json");
}

void SettingsManager::load() {
    Settings s;
    const Settings defaults;
    QFile f(file_);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = f.readAll();
        const json j = json::parse(bytes.constData(), bytes.constData() + bytes.size(), nullptr, false, true);
        if (j.is_object()) {
            s.captureHotkey = hotkeyText(j, "captureHotkey", defaults.captureHotkey);
            s.overlayHotkey = hotkeyText(j, "overlayHotkey", defaults.overlayHotkey);
            if (s.captureHotkey == s.overlayHotkey) {          // one key cannot do both
                s.captureHotkey = defaults.captureHotkey;
                s.overlayHotkey = defaults.overlayHotkey;
            }
            const auto enabled = j.find("overlayEnabled");
            if (enabled != j.end() && enabled->is_boolean()) s.overlayEnabled = enabled->get<bool>();
            s.overlayOpacity = std::clamp(whole(j, "overlayOpacity", defaults.overlayOpacity), 0, 100);
            const QString map = text(j, "initialMap", defaults.initialMap).trimmed();
            s.initialMap = map.isEmpty() ? defaults.initialMap : map;
            const int ring = whole(j, "initialRing", defaults.initialRing);
            s.initialRing = ring >= 2 && ring <= 4 ? ring : defaults.initialRing;
            const auto g = j.find("overlayGeometry");
            if (g != j.end() && g->is_object()) {
                const QRect r(whole(*g, "x", 0), whole(*g, "y", 0), whole(*g, "width", 0), whole(*g, "height", 0));
                if (r.width() > 0 && r.height() > 0 && r.width() <= 20000 && r.height() <= 20000) s.overlayGeometry = r;
            }
        }
    }
    const bool different = !(s == settings_);
    settings_ = s;
    if (different) emit changed();
}

bool SettingsManager::save() {
    json j;
    j["captureHotkey"] = settings_.captureHotkey.toStdString();
    j["overlayHotkey"] = settings_.overlayHotkey.toStdString();
    j["overlayEnabled"] = settings_.overlayEnabled;
    j["overlayOpacity"] = settings_.overlayOpacity;
    if (settings_.overlayGeometry.isValid()) {
        const QRect& r = settings_.overlayGeometry;
        j["overlayGeometry"] = {{"x", r.x()}, {"y", r.y()}, {"width", r.width()}, {"height", r.height()}};
    }
    j["initialMap"] = settings_.initialMap.toStdString();
    j["initialRing"] = settings_.initialRing;

    saveError_.clear();
    if (!QDir().mkpath(QFileInfo(file_).absolutePath())) saveError_ = QString("Could not create the folder for %1.").arg(file_);
    else {
        QSaveFile out(file_);                                    // the old file stays whole if the write fails
        const QByteArray bytes = QByteArray::fromStdString(j.dump(2)) + "\n";
        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
            saveError_ = QString("Could not save settings to %1: %2").arg(file_, out.errorString());
    }
    return saveError_.isEmpty();
}

void SettingsManager::apply(const Settings& next) {
    if (next == settings_) return;
    settings_ = next;
    save();
    emit changed();
}

void SettingsManager::setHotkeys(const QString& capture, const QString& overlay) {
    Settings s = settings_;
    s.captureHotkey = capture;
    s.overlayHotkey = overlay;
    apply(s);
}

void SettingsManager::setOverlayEnabled(bool enabled) {
    Settings s = settings_;
    s.overlayEnabled = enabled;
    apply(s);
}

void SettingsManager::setOverlayOpacity(int percent) {
    Settings s = settings_;
    s.overlayOpacity = std::clamp(percent, 0, 100);
    apply(s);
}

void SettingsManager::setOverlayGeometry(const QRect& geometry) {
    if (!geometry.isValid()) return;
    Settings s = settings_;
    s.overlayGeometry = geometry;
    apply(s);
}

} // namespace rp
