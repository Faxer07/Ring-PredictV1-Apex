#include "ScreenshotManager.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <tuple>
#include <utility>

#include <QFile>
#include <QFileInfo>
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

} // namespace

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

    // Runs on the worker thread
    Answer run(const std::shared_ptr<Reader>& reader) {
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

        const bool screens = source == ScreenRead::Source::Screen;
        out.blank = screens;
        QImage best;
        Detection found;
        for (int i = 0; i < pictures.size(); i++) {
            const QImage& picture = pictures[i];
            if (picture.isNull()) continue;
            out.opened = true;
            Detection d;
            if (!screens || !isOneColor(picture)) {
                out.blank = false;
                const cv::Mat shot = toMat(picture, screens);
                if (onlyMap < 0) d = reader->detector().detect(shot);
                else if (oneMap) {
                    d = oneMap->detect(shot);
                    if (d.found()) d.mapIndex = onlyMap;
                }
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

// One request, from the asking to the answer. It is compared with the data it began with, even if the files change
// meanwhile.
struct ScreenshotManager::Request {
    std::shared_ptr<const DataSet> data;
    std::shared_ptr<Reader> reader;
    QList<Job> jobs;                               // pictures still to be read, in this order
    bool reading = false;                          // one is on the worker thread, or its answer is on the way back
    std::function<QList<QRect>()> covered;         // for a capture
    QElapsedTimer since;
    QList<int> looks;                              // when to look again
    QList<QImage> others;                          // the first look again, captured the other way: read when nothing else shows the map
    QList<QImage> seen;
    bool any = false;
    bool blank = true;                             // so far every picture was one single color
    Answer best;

    // Whether an answer is the one to give: a map with a ring beats a map alone, and that beats none
    static int worth(const ScreenRead& read) { return !read.opened ? 0 : !read.found() ? 1 : read.rings.empty() ? 2 : 3; }
    void take(const Answer& answer) {
        if (answer.read.opened) blank = blank && answer.read.blank;
        if (!any || worth(answer.read) > worth(best.read)) best = answer;
        any = true;
    }
};

ScreenshotManager::ScreenshotManager(std::shared_ptr<const DataSet> data, MapPictures* pictures, QObject* parent)
    : QObject(parent), pictures_(pictures), data_(std::move(data)) {
    qRegisterMetaType<rp::ScreenRead>();
    grabScreens = [this](const QList<QRect>& covered) {
        if (!grabber_) grabber_ = std::make_unique<ScreenGrabber>();
        return grabber_->grab(covered);
    };
    nextLook_.setSingleShot(true);
    nextLook_.setTimerType(Qt::PreciseTimer);
    connect(&nextLook_, &QTimer::timeout, this, &ScreenshotManager::look);
    connect(&watcher_, &QFutureWatcherBase::finished, this, &ScreenshotManager::done);
}

ScreenshotManager::~ScreenshotManager() {
    disconnect(&watcher_, nullptr, this, nullptr);
    watcher_.waitForFinished();
}

void ScreenshotManager::setData(std::shared_ptr<const DataSet> data) {
    data_ = std::move(data);
    reader_.reset();                               // a request that is still running keeps the one it started with
}

void ScreenshotManager::begin() {
    if (!reader_) {
        reader_ = std::make_shared<Reader>();
        if (data_ && pictures_) reader_->references = mapReferences(*data_, [this](const std::string& file) { return pictures_->matchPicture(file); });
    }
    request_ = std::make_unique<Request>();
    request_->data = data_;
    request_->reader = reader_;
}

// One look at the screens. The timer brings the next one.
void ScreenshotManager::look() {
    if (!request_) return;
    const ScreenGrab grab = grabScreens ? grabScreens(request_->covered ? request_->covered() : QList<QRect>()) : ScreenGrab();
    if (request_->seen.isEmpty()) {
        for (const QList<QImage>& pictures : {grab.pictures, grab.others}) for (const QImage& picture : pictures) if (!picture.isNull()) request_->seen << picture;
        request_->others = grab.others;
    }
    Job job;
    job.source = ScreenRead::Source::Screen;
    job.pictures = grab.pictures;
    request_->jobs << job;
    const bool last = request_->looks.isEmpty();
    if (!last) nextLook_.start(int(std::max<qint64>(0, request_->looks.takeFirst() - request_->since.elapsed())));
    if (!request_->reading) readNext();
    if (last) emit lastLookTaken();
}

void ScreenshotManager::readNext() {
    if (request_->jobs.isEmpty()) {
        if (nextLook_.isActive()) return;          // there is more to come
        if (request_->others.isEmpty() || request_->best.read.found()) { finish(); return; }
        Job job;
        job.source = ScreenRead::Source::Screen;
        job.pictures = std::exchange(request_->others, {});
        request_->jobs << job;
    }
    request_->reading = true;
    watcher_.setFuture(QtConcurrent::run([job = request_->jobs.takeFirst(), reader = request_->reader]() mutable { return job.run(reader); }));
}

void ScreenshotManager::done() {
    if (!request_) return;
    request_->reading = false;
    const Answer answer = watcher_.result();
    request_->take(answer);
    const bool settled = answer.read.source == ScreenRead::Source::Screen && !answer.read.again && Request::worth(answer.read) == 3;
    if (settled) finish();
    else readNext();
}

void ScreenshotManager::finish() {
    nextLook_.stop();
    grabber_.reset();
    const std::unique_ptr<Request> request = std::move(request_);
    ScreenRead& read = request->best.read;
    read.blank = read.opened && !read.found() && read.source == ScreenRead::Source::Screen && request->blank;
    if (read.opened && !read.found()) read.seen = request->seen;
    if (request->data != data_) {
        // The data changed while the picture was read: the maps are found again by name, and a map that is gone
        // was not found.
        const auto numberNow = [&](int index) {
            if (index < 0 || !request->data || !data_ || size_t(index) >= request->data->maps.size()) return -1;
            return data_->mapIndex(request->data->maps[size_t(index)].name);
        };
        read.askedMap = numberNow(read.askedMap);
        read.mapIndex = numberNow(read.mapIndex);
        if (!read.found()) {
            read.rings.clear();
            read.circles.clear();
            read.panel = QImage();
        }
    }
    if (read.found() && !read.again) {                             // a picture without a map is not worth keeping
        last_ = request->best.picture;
        lastSource_ = read.source;
        lastName_ = read.name;
    }
    emit busyChanged(false);
    emit finished(read);
}

// ---- Requests

bool ScreenshotManager::readFile(const QString& path) {
    if (request_) return false;
    begin();
    Job job;
    job.name = QFileInfo(path).fileName();
    job.path = path;
    request_->jobs << job;
    emit busyChanged(true);
    readNext();
    return true;
}

bool ScreenshotManager::readImage(const QImage& image, const QString& name) {
    if (request_) return false;
    begin();
    Job job;
    job.name = name;
    job.pictures << image;
    request_->jobs << job;
    emit busyChanged(true);
    readNext();
    return true;
}

bool ScreenshotManager::captureScreens(std::function<QList<QRect>()> covered) {
    if (request_) return false;
    begin();
    request_->covered = std::move(covered);
    request_->looks = moreLooks;
    request_->since.start();
    emit busyChanged(true);
    look();
    return true;
}

bool ScreenshotManager::rereadAs(int mapIndex) {
    if (request_ || last_.isNull() || !data_ || mapIndex < 0 || mapIndex >= int(data_->maps.size())) return false;
    begin();
    Job job;
    job.source = lastSource_;
    job.name = lastName_;
    job.pictures << last_;
    job.onlyMap = mapIndex;
    request_->jobs << job;
    emit busyChanged(true);
    readNext();
    return true;
}

void ScreenshotManager::forget() { last_ = QImage(); }

} // namespace rp
