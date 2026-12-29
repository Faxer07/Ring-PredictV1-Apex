#include "MapPictures.h"

#include <QBuffer>
#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace rp {

namespace {
const int kKept = 2;                   // maps whose full-size pictures stay in memory
const int kSmallest = 500;             // no smaller copy than about this many pixels wide
}

MapPictures::MapPictures(const QString& dataDir) : dir_(dataDir) {}

void MapPictures::setDataDir(const QString& dataDir) {
    dir_ = dataDir;
    recent_.clear();
    thumbnails_.clear();
}

QByteArray MapPictures::bytes(const std::string& file) const {
    const QString name = QString::fromStdString(file);
    if (name.isEmpty() || QFileInfo(name).fileName() != name || name.contains('\\') || name == ".." || name == ".") return {};
    for (const QString& path : {dir_.isEmpty() ? QString() : dir_ + "/" + name, ":/images/" + name}) {
        if (path.isEmpty()) continue;
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) return f.readAll();
    }
    return {};
}

// Qt reads the file where it has the format; OpenCV, which the screenshot reader needs anyway, reads it otherwise
QImage MapPictures::decodeImage(const QByteArray& data) {
    if (data.isEmpty()) return {};
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) {
        cv::Mat m;
        try { m = cv::imdecode(cv::Mat(1, int(data.size()), CV_8UC1, const_cast<char*>(data.constData())), cv::IMREAD_UNCHANGED); } catch (const cv::Exception&) { return {}; }
        if (m.empty()) return {};
        if (m.depth() != CV_8U) m.convertTo(m, CV_8U, m.depth() == CV_16U ? 1.0 / 257 : 255.0);
        if (m.channels() == 1) cv::cvtColor(m, m, cv::COLOR_GRAY2BGR);
        if (m.channels() == 3) image = QImage(m.data, m.cols, m.rows, int(m.step), QImage::Format_BGR888).copy();
        else if (m.channels() == 4) image = QImage(m.data, m.cols, m.rows, int(m.step), QImage::Format_ARGB32).copy();
        if (image.isNull()) return {};
    }
    return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
}

cv::Mat MapPictures::decodeBgr(const QByteArray& data) {
    if (data.isEmpty()) return {};
    cv::Mat m;
    try { m = cv::imdecode(cv::Mat(1, int(data.size()), CV_8UC1, const_cast<char*>(data.constData())), cv::IMREAD_COLOR); } catch (const cv::Exception&) { m.release(); }
    if (!m.empty()) return m;
    const QImage image = decodeImage(data).convertToFormat(QImage::Format_BGR888);
    if (image.isNull()) return {};
    return cv::Mat(image.height(), image.width(), CV_8UC3, const_cast<uchar*>(image.constBits()), size_t(image.bytesPerLine())).clone();
}

const QList<QImage>& MapPictures::art(const MapInfo& map) {
    static const QList<QImage> none;
    const QString file = QString::fromStdString(map.image);
    for (qsizetype i = 0; i < recent_.size(); i++) {
        if (recent_[i].file != file) continue;
        if (i) recent_.move(i, 0);
        return recent_.first().levels;
    }
    Loaded loaded{file, {}};
    const QImage full = decodeImage(bytes(map.image));
    if (!full.isNull()) {
        loaded.levels << full;
        while (loaded.levels.last().width() / 2 >= kSmallest && loaded.levels.last().height() / 2 >= kSmallest)
            loaded.levels << loaded.levels.last().scaled(loaded.levels.last().size() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    recent_.prepend(loaded);
    while (recent_.size() > kKept) recent_.removeLast();
    return recent_.first().levels.isEmpty() ? none : recent_.first().levels;
}

QImage MapPictures::thumbnail(const MapInfo& map, int side) {
    const QString key = QString::fromStdString(map.image) + "@" + QString::number(side) + QString::fromStdString(map.background);
    const auto found = thumbnails_.constFind(key);
    if (found != thumbnails_.constEnd()) return *found;
    QImage out;
    // straight from the file when the full picture is not in memory: a list of maps need not keep five of them
    QImage source;
    for (const Loaded& l : recent_) if (l.file == QString::fromStdString(map.image) && !l.levels.isEmpty()) source = l.levels.last();
    if (source.isNull()) source = decodeImage(bytes(map.image));
    if (!source.isNull() && side > 0) {
        const int cut = std::min(source.width(), source.height());
        const QImage square = source.copy((source.width() - cut) / 2, (source.height() - cut) / 2, cut, cut)
            .scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        out = QImage(side, side, QImage::Format_RGB32);
        const QColor back(QString::fromStdString(map.background));
        out.fill(back.isValid() ? back : QColor(Qt::black));
        QPainter(&out).drawImage(0, 0, square);
    }
    thumbnails_.insert(key, out);
    return out;
}

cv::Mat MapPictures::matchPicture(const std::string& file) const { return decodeBgr(bytes(file)); }

} // namespace rp
