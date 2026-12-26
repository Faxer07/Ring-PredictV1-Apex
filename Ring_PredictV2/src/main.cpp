// Ring_PredictV2: predicts where the last ring of an Apex Legends match will close.
//
// The app only looks at the screen: it captures a picture of the desktop when the capture hotkey is pressed and
// reads the map out of that picture. It does not read the game's memory, does not load anything into the game's
// process and does not send the game any input.
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QTimer>

#include "App.h"
#include "Theme.h"

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Ring_PredictV2"));
    QApplication::setApplicationVersion(QStringLiteral(RP_VERSION));

    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Predicts where the last ring of an Apex Legends match will close."));
    arguments.addHelpOption();
    arguments.addVersionOption();
    const QCommandLineOption dataDir(QStringLiteral("data-dir"), QStringLiteral("Folder with maps.json, zoneStats.json and recordedGames.json."), QStringLiteral("folder"));
    const QCommandLineOption settingsFile(QStringLiteral("settings"), QStringLiteral("The settings file to use instead of the one in your configuration folder."), QStringLiteral("file"));
    const QCommandLineOption quitAfter(QStringLiteral("quit-after"), QStringLiteral("Close again after this many milliseconds. For checking that the program starts."), QStringLiteral("ms"));
    arguments.addOptions({dataDir, settingsFile, quitAfter});
    arguments.process(application);

    // One at a time: a second copy could not register the hotkeys and would put a second overlay on the screen
    QLockFile running(QDir::temp().filePath(QStringLiteral("Ring_PredictV2.lock")));
    running.setStaleLockTime(0);
    if (!running.tryLock(200)) {
        QMessageBox::information(nullptr, QStringLiteral("Ring Predictor V2"), QStringLiteral("Ring Predictor is already running."));
        return 0;
    }

    rp::Theme::install(application);
    rp::App::Options options;
    options.dataDir = arguments.value(dataDir);
    options.settingsFile = arguments.value(settingsFile);
    rp::App app(options);
    app.show();

    if (arguments.isSet(quitAfter)) QTimer::singleShot(qMax(0, arguments.value(quitAfter).toInt()), &application, &QCoreApplication::quit);
    return QApplication::exec();
}
