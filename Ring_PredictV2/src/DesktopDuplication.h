// The frame each monitor has just shown, handed over by the graphics card (Windows' Desktop Duplication). It is a
// picture of the monitor and of nothing else. On other systems there are no frames.
#pragma once

#include <memory>
#include <vector>

#include <QImage>
#include <QList>
#include <QPoint>
#include <QString>
#include <QStringList>

namespace rp {

class DesktopDuplication {
public:
    struct Frame {
        QPoint corner;                 // where the monitor's top left pixel lies on the desktop
        QImage picture;
    };
    DesktopDuplication();
    ~DesktopDuplication();

    // What the monitors show now. A monitor that gives no frame within `patience` milliseconds is left out.
    QList<Frame> frames(int patience = 300);
    // What went wrong with the monitors that were left out, for whoever wants to know
    QString trouble() const;

private:
    struct Monitor;
    std::vector<std::unique_ptr<Monitor>> monitors_;
    QStringList trouble_;
};

} // namespace rp
