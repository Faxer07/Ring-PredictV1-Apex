// The picture files: each map's art for the map panel, small copies for the Maps page, and the pictures the
// screenshot reader compares against. A file is looked up in the data folder first, so a picture put there
// replaces the built-in one, and then among the pictures inside the program.
#pragma once

#include <string>

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QList>
#include <QString>

#include <opencv2/core.hpp>

#include "DataModels.h"

namespace rp {

class MapPictures {
public:
    explicit MapPictures(const QString& dataDir = QString());
    // Another data folder, or changed files in the same one: forgets every picture read so far
    void setDataDir(const QString& dataDir);

    // The map's picture, then the same at half and at a quarter of the size, each down to about 500 pixels.
    // Empty when the file is missing or is not a picture. Kept for the two maps shown last.
    const QList<QImage>& art(const MapInfo& map);
    // The map's picture cut square and shrunk to `side` pixels, on the map's background color. Null without a picture.
    QImage thumbnail(const MapInfo& map, int side);
    // A picture for the screenshot reader: 8-bit BGR, or an empty Mat
    cv::Mat matchPicture(const std::string& file) const;

    // What is in a picture file. The name is a file name only: anything with a folder in it gives nothing.
    QByteArray bytes(const std::string& file) const;
    static QImage decodeImage(const QByteArray& bytes);
    static cv::Mat decodeBgr(const QByteArray& bytes);

private:
    struct Loaded {
        QString file;
        QList<QImage> levels;
    };
    QString dir_;
    QList<Loaded> recent_;             // newest first
    QHash<QString, QImage> thumbnails_;
};

} // namespace rp
