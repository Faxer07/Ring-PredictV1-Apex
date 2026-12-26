// Not a test: writes the sample pictures of docs/samples, for trying UPLOAD SCREENSHOT without the game.
//
//   rp_samples <folder>
//
// They are made-up screenshots: the real map picture, placed and marked the way the game's map screen shows it
// (tests/SyntheticShot.h). tst_capture reads the shipped files and checks that the app sees in them what
// docs/MANUAL_TEST_CHECKLIST.md says it will.
#include <QDir>
#include <QGuiApplication>

#include "ShotKit.h"

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("samples");
    QDir().mkpath(out);
    const shotkit::Kit kit;
    const int height = 720, quality = 85;
    bool saved = true;
    // Ring 1 has closed and Ring 2 is drawn inside it
    saved &= kit.screen("E-DISTRICT", 1, .50, .52, 2, .53, .49, height).save(out + "/e-district-ring-2.jpg", "JPG", quality);
    // Ring 2 has closed and Ring 3 is drawn inside it
    saved &= kit.screen("STORM POINT", 2, .47, .50, 3, .50, .47, height).save(out + "/storm-point-rings-2-and-3.jpg", "JPG", quality);
    // A desktop with windows on it and no map
    saved &= kit.desktop(11, height).save(out + "/no-map.jpg", "JPG", quality);
    return saved ? 0 : 1;
}
