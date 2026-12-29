#include "DataStore.h"

#include <array>
#include <optional>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace rp {

namespace {

const char* const kNoteFile = "README.md";           // how to edit the three files

QString defaultText(const QString& name) {
    QFile f(QStringLiteral(":/defaults/") + name);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
bool readText(const QString& path, std::string& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    out = f.readAll().toStdString();
    return true;
}
bool writeText(const QString& path, const std::string& textToWrite) {
    QSaveFile f(path);                                           // all or nothing, so a half-written file never replaces a good one
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(textToWrite.data(), qint64(textToWrite.size()));
    return f.commit();
}

using NamedText = std::pair<QString, std::string>;
// Several files, or none of them. Each is written out in full beside its place first. Should one then not go in, because
// another program holds the old one open, those before it are put back. Gives back the name of the one that failed.
QString writeTogether(const QDir& folder, const std::vector<NamedText>& files) {
    std::vector<std::unique_ptr<QSaveFile>> drafts;
    for (const auto& [name, content] : files) {
        drafts.push_back(std::make_unique<QSaveFile>(folder.filePath(name)));
        QSaveFile& draft = *drafts.back();
        const qint64 size = qint64(content.size());
        if (!draft.open(QIODevice::WriteOnly) || draft.write(content.data(), size) != size || !draft.flush()) return name;
    }
    std::vector<std::optional<std::string>> before;              // what stood in the places taken so far
    for (size_t i = 0; i < files.size(); i++) {
        std::string old;
        before.push_back(readText(folder.filePath(files[i].first), old) ? std::optional(old) : std::nullopt);
        if (drafts[i]->commit()) continue;
        for (size_t k = 0; k < i; k++) {
            const QString place = folder.filePath(files[k].first);
            if (before[k]) writeText(place, *before[k]); else QFile::remove(place);
        }
        return files[i].first;
    }
    return {};
}

} // namespace

DataStore::DataStore(const QString& dataDir, QObject* parent) : QObject(parent), dir_(dataDir) {
    settle_.setSingleShot(true);
    settle_.setInterval(250);                                    // editors save in several steps; wait for them to finish
    connect(&settle_, &QTimer::timeout, this, [this] { load(); rewatch(); });
    connect(&watcher_, &QFileSystemWatcher::fileChanged, this, [this] { settle_.start(); });
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this] { settle_.start(); });
}

QStringList DataStore::fileNames() {
    QStringList names;
    for (const char* name : kDataFiles) names << QString::fromLatin1(name);
    return names;
}

// Tried, not asked: under C:\Program Files a folder says it is writable and then refuses the file
QString DataStore::firstWritable(const QStringList& folders) {
    for (const QString& folder : folders) {
        if (!QDir().mkpath(folder)) continue;
        QTemporaryFile probe(QDir(folder).filePath(QStringLiteral("write-test-XXXXXX")));
        if (probe.open()) return folder;           // the probe file is removed again as it goes out of scope
    }
    return folders.isEmpty() ? QString() : folders.last();
}

QString DataStore::defaultDataDir() {
    return firstWritable({QDir(QCoreApplication::applicationDirPath()).filePath("data"),
                          QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("data")});
}

QString DataStore::path(const QString& name) const { return QDir(dir_).filePath(name); }

bool DataStore::fail(const QString& message) {
    error_ = message;
    return false;
}

bool DataStore::load() {
    QDir().mkpath(dir_);
    std::string texts[3];
    QString problem;
    const QStringList names = fileNames();
    // how to edit the files, beside the files; one the user changed is left alone
    if (!QFile::exists(path(kNoteFile))) writeText(path(kNoteFile), defaultText(kNoteFile).toStdString());
    for (int i = 0; i < 3; i++) {
        if (!QFile::exists(path(names[i]))) writeText(path(names[i]), defaultText(names[i]).toStdString());
        if (!readText(path(names[i]), texts[i])) {
            if (i < 2) problem = QStringLiteral("%1: the file could not be read from %2").arg(names[i], dir_);
            texts[i].clear();                                    // the recorded games are optional
        }
    }
    std::shared_ptr<const DataSet> fresh;
    if (problem.isEmpty()) {
        try { fresh = std::make_shared<const DataSet>(parseDataSet(texts[0], texts[1], texts[2])); }
        catch (const DataError& e) { problem = QString::fromStdString(e.what()); }
    }
    if (!fresh) {
        if (!data_) {                                            // nothing good was ever loaded: start from the built-in files
            data_ = std::make_shared<const DataSet>(parseDataSet(defaultText(names[0]).toStdString(), defaultText(names[1]).toStdString(), defaultText(names[2]).toStdString()));
            emit dataChanged();
        }
        fail(problem);
        emit loadFailed(problem);
        return false;
    }
    error_.clear();
    const bool same = data_ && *data_ == *fresh;
    data_ = fresh;
    if (!same) emit dataChanged();
    emit loaded();
    return true;
}

bool DataStore::put(const std::vector<std::pair<QString, std::string>>& files, const QString& folder) {
    QDir().mkpath(folder);
    const QString failed = writeTogether(QDir(folder), files);
    return failed.isEmpty() || fail(QStringLiteral("%1 could not be written to %2").arg(failed, folder));
}

bool DataStore::importFiles(const QStringList& files) {
    std::vector<DataFile> picked;
    for (const QString& file : files) {
        const QString shortName = QFileInfo(file).fileName();
        std::string content;
        if (!readText(file, content)) return fail(QStringLiteral("%1: the file could not be read").arg(shortName));
        picked.push_back({shortName.toStdString(), content});
    }
    const QStringList names = fileNames();
    std::array<std::string, 3> inUse;
    for (int i = 0; i < 3; i++) if (!readText(path(names[i]), inUse[size_t(i)])) inUse[size_t(i)] = defaultText(names[i]).toStdString();
    std::vector<NamedText> chosen;
    try {
        const ImportedData fresh = importData(picked, inUse);
        for (int i = 0; i < 3; i++) if (fresh.isNew[size_t(i)]) chosen.push_back({names[i], fresh.texts[size_t(i)]});
    } catch (const DataError& e) {
        return fail(QString::fromStdString(e.what()));
    }
    if (!put(chosen, dir_)) return false;
    const bool ok = load();
    rewatch();
    return ok;
}

bool DataStore::exportTo(const QString& folder) {
    if (!QDir().mkpath(folder)) return fail(QStringLiteral("The folder %1 could not be created").arg(folder));
    std::vector<NamedText> files;
    for (const QString& name : fileNames()) {
        std::string content;
        if (!readText(path(name), content)) content = defaultText(name).toStdString();
        files.push_back({name, content});
    }
    if (!put(files, folder)) return false;
    error_.clear();
    return true;
}

bool DataStore::resetToDefaults() {
    std::vector<NamedText> files;
    for (const QString& name : fileNames()) files.push_back({name, defaultText(name).toStdString()});
    if (!put(files, dir_)) return false;
    const bool ok = load();
    rewatch();
    return ok;
}

void DataStore::setWatching(bool on) {
    watching_ = on;
    rewatch();
}

// Editors often replace a file instead of changing it, which drops it from the watch list: add it back
void DataStore::rewatch() {
    if (!watcher_.files().isEmpty()) watcher_.removePaths(watcher_.files());
    if (!watcher_.directories().isEmpty()) watcher_.removePaths(watcher_.directories());
    if (!watching_) return;
    watcher_.addPath(dir_);
    for (const QString& name : fileNames()) if (QFile::exists(path(name))) watcher_.addPath(path(name));
}

} // namespace rp
