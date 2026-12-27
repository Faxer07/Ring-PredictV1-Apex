// Where pictures of the game's map come from, and the reading of them: a picture file, a pasted picture, or the
// screens as they are right now. The screen is the only thing ever looked at; the game itself is never touched.
// Reading runs on a worker thread, one picture at a time; a request made while one is being read is ignored.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <QFutureWatcher>
#include <QImage>
#include <QList>
#include <QObject>
#include <QRect>
#include <QString>

#include "DataModels.h"
#include "MapDetector.h"

namespace rp {

class MapPictures;

// What was made of one request
struct ScreenRead {
    enum class Source { File, Screen };
    Source source = Source::File;
    QString name;                      // the file's name, for a picture from a file
    bool opened = false;               // false: the file is not a picture, or no screen could be captured
    int screen = -1;                   // for a capture: which screen the map was found on
    bool again = false;                // the picture of the answer before, read again as the map the user named
    int askedMap = -1;                 // that map; -1 for a first reading, or when the map has left the data since
    int mapIndex = -1;                 // -1: no map in the picture
    double strength = 0;               // how well the map matches, 0 to 1
    double hidden = 0;                 // for a capture: share of the map that this app's own windows hid
    std::vector<DetectedRing> rings;   // smallest number first; the last one is the newest ring
    QImage panel;                      // the part of the picture that shows the map, not stretched, at most 640 pixels a side
    struct Circle { double x = 0, y = 0, r = 0; };
    std::vector<Circle> circles;       // the rings again, in the order of `rings`, in pixels of `panel`

    bool found() const { return mapIndex >= 0; }
};

// A screen's picture with rectangles of the desktop cut out: they are transparent, and the reader takes them for
// places nothing is known of. `screen` is where the screen lies on the desktop and `ratio` how many pixels of the
// picture make one unit of it.
QImage blankOut(const QImage& picture, const QRect& screen, double ratio, const QList<QRect>& covered);

class ScreenshotManager : public QObject {
    Q_OBJECT
public:
    ScreenshotManager(std::shared_ptr<const DataSet> data, MapPictures* pictures, QObject* parent = nullptr);
    ~ScreenshotManager() override;

    // New data: the next picture is compared with these maps
    void setData(std::shared_ptr<const DataSet> data);
    bool isBusy() const { return busy_; }

    // Each of these returns at once: true when the reading has started, false when one is still running
    // (the request is dropped). The answer comes with finished().
    bool readFile(const QString& path);
    bool readImage(const QImage& image, const QString& name = QString());
    // `covered`: this app's own windows, as rectangles on the desktop. They are cut out before the picture is
    // read, so that the map in the app's own window is never taken for the game's.
    bool captureScreens(const QList<QRect>& covered = {});
    // The last picture again, compared with one map only. False when there is no picture to read again.
    bool rereadAs(int mapIndex);
    bool canReread() const { return !last_.isNull(); }
    void forget();                     // lets go of the last picture

    // Every screen as it looks now, with the covered rectangles cut out. The tests put their own pictures here.
    std::function<QList<QImage>(const QList<QRect>& covered)> grabScreens;

signals:
    void busyChanged(bool busy);
    void finished(const rp::ScreenRead& read);

private:
    struct Reader;
    struct Job;
    bool start(Job job);
    void done();

    MapPictures* pictures_;
    std::shared_ptr<const DataSet> data_;
    std::shared_ptr<Reader> reader_;   // made when the first picture comes in, and again after new data
    QFutureWatcher<std::pair<ScreenRead, QImage>> watcher_;
    bool busy_ = false;
    std::shared_ptr<const DataSet> running_;   // the data the reading that is running started with
    QImage last_;                      // the last picture a map was found in
    ScreenRead::Source lastSource_ = ScreenRead::Source::File;
    QString lastName_;
};

} // namespace rp

Q_DECLARE_METATYPE(rp::ScreenRead)
