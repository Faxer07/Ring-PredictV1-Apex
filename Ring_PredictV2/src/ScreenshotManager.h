// Where pictures of the game's map come from, and the reading of them: a picture file, a pasted picture, or the
// screens as they are right now. The screen is the only thing ever looked at; the game itself is never touched.
// Reading runs on a worker thread, one request at a time; a request made while one is being read is ignored.
//
// A capture looks at the screens more than once: right away, because players often open the map for less than a
// second, and again a little later, because the map opens with an animation. The first look that shows the map with a
// ring is the answer.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QImage>
#include <QList>
#include <QObject>
#include <QRect>
#include <QString>
#include <QTimer>

#include "DataModels.h"
#include "MapDetector.h"
#include "ScreenGrab.h"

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
    QList<QImage> seen;                // for a capture without a map: what the screens showed at the first look
    bool blank = false;                // for a capture: every picture came out in one single color

    bool found() const { return mapIndex >= 0; }
};

class ScreenshotManager : public QObject {
    Q_OBJECT
public:
    ScreenshotManager(std::shared_ptr<const DataSet> data, MapPictures* pictures, QObject* parent = nullptr);
    ~ScreenshotManager() override;

    // New data: the next picture is compared with these maps
    void setData(std::shared_ptr<const DataSet> data);
    bool isBusy() const { return request_ != nullptr; }

    // Each of these returns at once: true when the reading has started, false when one is still running
    // (the request is dropped). The answer comes with finished().
    bool readFile(const QString& path);
    bool readImage(const QImage& image, const QString& name = QString());
    // `covered`: this app's own windows, as rectangles on the desktop, asked for at every look. They are cut out
    // before the picture is read, so that the map in the app's own window is never taken for the game's. The first
    // look is taken before this returns.
    bool captureScreens(std::function<QList<QRect>()> covered);
    bool captureScreens(const QList<QRect>& covered = {}) { return captureScreens([covered] { return covered; }); }
    // The last picture again, compared with one map only. False when there is no picture to read again.
    bool rereadAs(int mapIndex);
    bool canReread() const { return !last_.isNull(); }
    void forget();                     // lets go of the last picture

    // Every screen as it looks now, with the covered rectangles cut out. The tests put their own pictures here.
    std::function<ScreenGrab(const QList<QRect>& covered)> grabScreens;
    // When a capture looks again, in milliseconds after the first look
    QList<int> moreLooks = {300, 800};

signals:
    void busyChanged(bool busy);
    // A capture has looked at the screens for the last time: from here on nothing is in its way. Not sent when the
    // answer is there before that.
    void lastLookTaken();
    void finished(const rp::ScreenRead& read);

private:
    struct Reader;
    struct Job;
    struct Answer {
        ScreenRead read;
        QImage picture;                // the one it was read off
    };
    struct Request;
    void begin();
    void look();
    void readNext();
    void done();
    void finish();

    MapPictures* pictures_;
    std::shared_ptr<const DataSet> data_;
    std::shared_ptr<Reader> reader_;   // made when the first picture comes in, and again after new data
    std::unique_ptr<Request> request_; // the one that is being answered
    QFutureWatcher<Answer> watcher_;
    QTimer nextLook_;
    std::unique_ptr<ScreenGrabber> grabber_;   // for as long as a capture takes
    QImage last_;                      // the last picture a map was found in
    ScreenRead::Source lastSource_ = ScreenRead::Source::File;
    QString lastName_;
};

} // namespace rp

Q_DECLARE_METATYPE(rp::ScreenRead)
