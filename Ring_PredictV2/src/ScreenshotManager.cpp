#include "ScreenshotManager.h"

#include <cmath>
#include <mutex>
#include <tuple>

#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QtConcurrent>

#include "MapPictures.h"

namespace rp {

namespace {

const int kPanelSide = 640;
const qint64 kLargestFile = 256ll * 1024 * 1024;   // no screenshot is bigger than this

// What the reader is given. `holes`: transparent places are where nothing is known of the screen, see blankOut().
// In a picture from a file or the clipboard transparency means nothing, and is left out.
cv::Mat toMat(const QImage& image, bool holes) {
    if (image.isNull()) return {};
    const QImage same = image.convertToFormat(holes ? QImage::Format_ARGB32 : QImage::Format_BGR888);       // in memory: blue, green, red (, alpha)
    return cv::Mat(same.height(), same.width(), holes ? CV_8UC4 : CV_8UC3, const_cast<uchar*>(same.constBits()), size_t(same.bytesPerLine())).clone();
}

// Of two pictures the one more likely to show the match: with a map rather than without, with rings rather than a bare
// map (a page about the map on a second screen), and then the stronger match
bool better(const Detection& a, const Detection& b) {
    return std::make_tuple(a.found(), !a.rings.empty(), a.strength) > std::make_tuple(b.found(), !b.rings.empty(), b.strength);
}

// Every screen as it looks now, in the screen's own pixels. Nothing but the picture on the screen is read.
QList<QImage> grabEveryScreen(const QList<QRect>& covered) {
    QList<QImage> out;
    for (QScreen* screen : QGuiApplication::screens()) {
        const QImage picture = screen->grabWindow(0).toImage().convertToFormat(QImage::Format_RGB32);        // no transparency but our own
        out << blankOut(picture, screen->geometry(), screen->devicePixelRatio(), covered);
    }
    return out;
}

} // namespace

QImage blankOut(const QImage& picture, const QRect& screen, double ratio, const QList<QRect>& covered) {
    if (picture.isNull() || covered.isEmpty()) return picture;
    QImage out = picture.convertToFormat(QImage::Format_ARGB32);
    QPainter painter(&out);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    for (const QRect& window : covered) {
        const QRect shared = window.intersected(screen);
        if (!shared.isValid()) continue;
        const QRectF pixels((shared.x() - screen.x()) * ratio, (shared.y() - screen.y()) * ratio, shared.width() * ratio, shared.height() * ratio);
        painter.fillRect(pixels, Qt::transparent);
    }
    return out;
}

// What pictures are compared with. The comparison tables take a moment to make, so they are made on the worker
// thread, once, when the first picture comes in.
struct ScreenshotManager::Reader {
    std::vector<MapReference> references;          // one for each map of the data set, in its order
    std::mutex lock;
    std::unique_ptr<MapDetector> everyMap;

    const MapDetector& detector() {
        const std::lock_guard<std::mutex> hold(lock);
        if (!everyMap) everyMap = std::make_unique<MapDetector>(references);
        return *everyMap;
    }
};

struct ScreenshotManager::Job {
    ScreenRead::Source source = ScreenRead::Source::File;
    QString name;
    QString path;                                  // a file still to be opened
    QList<QImage> pictures;
    int onlyMap = -1;

    // Runs on the worker thread. Gives the answer and the picture it came from.
    std::pair<ScreenRead, QImage> run(const std::shared_ptr<Reader>& reader) {
        ScreenRead out;
        out.source = source;
        out.name = name;
        out.again = onlyMap >= 0;
        out.askedMap = onlyMap;
        if (!path.isEmpty()) {
            // Qt's readers first, then OpenCV's: a WebP screenshot opens even where Qt has no WebP reader installed
            QFile file(path);
            if (file.open(QIODevice::ReadOnly) && file.size() <= kLargestFile) {
                const QImage image = MapPictures::decodeImage(file.readAll());
                if (!image.isNull()) pictures << image;
            }
        }
        std::unique_ptr<MapDetector> oneMap;
        if (onlyMap >= 0 && size_t(onlyMap) < reader->references.size())
            oneMap = std::make_unique<MapDetector>(std::vector<MapReference>{reader->references[size_t(onlyMap)]});

        QImage best;
        Detection found;
        for (int i = 0; i < pictures.size(); i++) {
            const QImage& picture = pictures[i];
            if (picture.isNull()) continue;
            out.opened = true;
            Detection d;
            const cv::Mat shot = toMat(picture, source == ScreenRead::Source::Screen);
            if (onlyMap < 0) d = reader->detector().detect(shot);
            else if (oneMap) {
                d = oneMap->detect(shot);
                if (d.found()) d.mapIndex = onlyMap;
            }
            if (out.screen < 0 || better(d, found)) {
                best = picture;
                found = d;
                out.screen = i;
            }
        }
        if (!out.opened) return {out, QImage()};
        out.strength = found.strength;
        if (!found.found()) return {out, best};

        out.mapIndex = found.mapIndex;
        out.rings = found.rings;
        out.hidden = found.hidden;
        const cv::Rect p = found.panel;
        const cv::Rect2d m = found.map;
        if (p.width > 0 && p.height > 0) {
            // Laid back square when the game was stretched: `side` pixels for the whole map, across and down
            const double side = std::min(std::max(m.width, m.height), kPanelSide / std::max(p.width / m.width, p.height / m.height));
            const QSize size(std::max(1, int(std::lround(p.width / m.width * side))), std::max(1, int(std::lround(p.height / m.height * side))));
            out.panel = best.copy(p.x, p.y, p.width, p.height).convertToFormat(QImage::Format_RGB32);
            if (out.panel.size() != size) out.panel = out.panel.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            for (const DetectedRing& ring : found.rings) out.circles.push_back({(ring.u - (p.x - m.x) / m.width) * side, (ring.v - (p.y - m.y) / m.height) * side, ring.r * side});
        }
        return {out, best};
    }
};

ScreenshotManager::ScreenshotManager(std::shared_ptr<const DataSet> data, MapPictures* pictures, QObject* parent)
    : QObject(parent), pictures_(pictures), data_(std::move(data)) {
    qRegisterMetaType<rp::ScreenRead>();
    grabScreens = grabEveryScreen;
    connect(&watcher_, &QFutureWatcherBase::finished, this, &ScreenshotManager::done);
}

ScreenshotManager::~ScreenshotManager() {
    disconnect(&watcher_, nullptr, this, nullptr);
    watcher_.waitForFinished();
}

void ScreenshotManager::setData(std::shared_ptr<const DataSet> data) {
    data_ = std::move(data);
    reader_.reset();                               // a reading that is still running keeps the one it started with
}

bool ScreenshotManager::start(Job job) {
    if (busy_) return false;
    busy_ = true;
    running_ = data_;
    emit busyChanged(true);
    if (!reader_) {
        reader_ = std::make_shared<Reader>();
        if (data_ && pictures_) reader_->references = mapReferences(*data_, [this](const std::string& file) { return pictures_->matchPicture(file); });
    }
    watcher_.setFuture(QtConcurrent::run([job = std::move(job), reader = reader_]() mutable { return job.run(reader); }));
    return true;
}

void ScreenshotManager::done() {
    std::pair<ScreenRead, QImage> answer = watcher_.result();
    ScreenRead& read = answer.first;
    if (running_ != data_) {
        // The data changed while the picture was read: the maps are found again by name, and a map that is gone
        // was not found.
        const auto numberNow = [this](int index) {
            if (index < 0 || !running_ || !data_ || size_t(index) >= running_->maps.size()) return -1;
            return data_->mapIndex(running_->maps[size_t(index)].name);
        };
        read.askedMap = numberNow(read.askedMap);
        read.mapIndex = numberNow(read.mapIndex);
        if (!read.found()) {
            read.rings.clear();
            read.circles.clear();
            read.panel = QImage();
        }
    }
    running_.reset();
    if (read.found() && !read.again) {                             // a picture without a map is not worth keeping
        last_ = answer.second;
        lastSource_ = read.source;
        lastName_ = read.name;
    }
    busy_ = false;
    emit busyChanged(false);
    emit finished(read);
}

bool ScreenshotManager::readFile(const QString& path) {
    Job job;
    job.name = QFileInfo(path).fileName();
    job.path = path;
    return start(std::move(job));
}

bool ScreenshotManager::readImage(const QImage& image, const QString& name) {
    Job job;
    job.name = name;
    job.pictures << image;
    return start(std::move(job));
}

bool ScreenshotManager::captureScreens(const QList<QRect>& covered) {
    if (busy_) return false;                       // before anything is grabbed
    Job job;
    job.source = ScreenRead::Source::Screen;
    job.pictures = grabScreens ? grabScreens(covered) : QList<QImage>();
    return start(std::move(job));
}

bool ScreenshotManager::rereadAs(int mapIndex) {
    if (last_.isNull() || !data_ || mapIndex < 0 || mapIndex >= int(data_->maps.size())) return false;
    Job job;
    job.source = lastSource_;
    job.name = lastName_;
    job.pictures << last_;
    job.onlyMap = mapIndex;
    return start(std::move(job));
}

void ScreenshotManager::forget() { last_ = QImage(); }

} // namespace rp
