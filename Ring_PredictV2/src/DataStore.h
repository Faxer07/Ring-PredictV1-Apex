// The data folder: loads the three data files, falls back to the built-in defaults, and reloads when a file is edited.
// What the files may hold is in DataModels.h.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "DataModels.h"

namespace rp {

class DataStore : public QObject {
    Q_OBJECT
public:
    explicit DataStore(const QString& dataDir, QObject* parent = nullptr);

    // <folder of the program>/data when that can be written to, else the user's application-data folder
    static QString defaultDataDir();
    // The first of these folders that can be made and written to; the last one when none can
    static QString firstWritable(const QStringList& folders);
    static QStringList fileNames();    // maps.json, zoneStats.json, recordedGames.json

    QString dataDir() const { return dir_; }
    std::shared_ptr<const DataSet> data() const { return data_; }
    QString lastError() const { return error_; }

    // Reads the files, writing the defaults for any that are missing. On a bad file the last good data stays
    // (the defaults, if nothing was loaded before), lastError() says why, and loadFailed is emitted.
    bool load();
    // Each file is recognised by what is in it, checked together with the files already in use, then copied in.
    bool importFiles(const QStringList& files);
    bool exportTo(const QString& folder);
    bool resetToDefaults();
    void setWatching(bool on);

signals:
    void dataChanged();
    void loaded();                     // the files were read without trouble, whether or not the data changed
    void loadFailed(const QString& message);

private:
    QString path(const QString& name) const;
    bool fail(const QString& message);
    bool put(const std::vector<std::pair<QString, std::string>>& files, const QString& folder);      // all of them, or none
    void rewatch();

    QString dir_, error_;
    std::shared_ptr<const DataSet> data_;
    QFileSystemWatcher watcher_;
    QTimer settle_;
    bool watching_ = false;
};

} // namespace rp
