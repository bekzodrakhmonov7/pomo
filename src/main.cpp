// pomo — a Pomodoro focus timer for Omarchy.

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <csignal>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

#include "alarm.h"
#include "backend.h"
#include "control.h"
#include "quiet.h"
#include "theme.h"
#include "translator.h"

// A signal handler may do little more than write to a pipe; the event loop
// reads the other end and quits from there.
static int quitPipe[2] = {-1, -1};

static void quitOnSignal(int) {
    const char byte = 0;
    if (::write(quitPipe[1], &byte, 1) < 0) {
        // Nothing to do about it here: the next signal tries again.
    }
}

// Ends Pomo through its event loop on a logout, a shutdown, or a plain kill,
// so it still lifts Do Not Disturb and leaves the bar on its way out.
static void quitGracefully(QCoreApplication *app) {
    if (::pipe2(quitPipe, O_CLOEXEC | O_NONBLOCK) != 0)
        return;
    auto *notifier = new QSocketNotifier(quitPipe[0], QSocketNotifier::Read, app);
    QObject::connect(notifier, &QSocketNotifier::activated, app, [notifier] {
        notifier->setEnabled(false);
        QCoreApplication::quit();
    });
    struct sigaction action = {};
    action.sa_handler = quitOnSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (const int signal : {SIGTERM, SIGINT, SIGHUP})
        sigaction(signal, &action, nullptr);
}

static int runCommand(const QString &command) {
    switch (Control::ask(command)) {
    case Control::Done:
        return 0;
    case Control::Unknown:
        // Pomo was upgraded while it was open: the window still runs the old one.
        QTextStream(stderr) << "pomo: the Pomo that is open is older than '" << command
                            << "'. Close it and open it again.\n";
        return 1;
    default:
        QTextStream(stderr) << "pomo: Pomo isn't running\n";
        return 1;
    }
}

// Copies the bar widget compiled into this binary into the user's Omarchy
// plugins, then puts it on the bar beside the clock. Running it again after
// an upgrade refreshes the widget's files.
static int installWidget() {
    const QString target = QDir::homePath() + "/.config/omarchy/plugins/pomo.timer";
    const bool updating = QFileInfo::exists(target + "/BarWidget.qml");
    QDirIterator it(":/widget", QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString source = it.next();
        const QString destination = target + source.mid(QString(":/widget").size());
        QDir().mkpath(QFileInfo(destination).absolutePath());
        QFile in(source);
        QSaveFile out(destination);
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)
            || out.write(in.readAll()) < 0 || !out.commit()) {
            QTextStream(stderr) << "pomo: couldn't write " << destination << "\n";
            return 1;
        }
    }
    QTextStream(stdout) << "Installed the bar widget in " << target << "\n";

    if (QStandardPaths::findExecutable("omarchy").isEmpty()) {
        QTextStream(stderr) << "pomo: omarchy isn't installed, so the widget wasn't added to the bar\n";
        return 1;
    }
    // The shell rescans in the background, so the widget may take a moment to
    // become known; try enabling it for a few seconds before giving up.
    QProcess::execute("omarchy-shell", {"shell", "rescanPlugins"});
    for (int attempt = 0; attempt < 10; ++attempt) {
        QProcess enable;
        enable.start("omarchy", {"plugin", "enable", "pomo.timer", "--section", "centerBegin"});
        enable.waitForFinished(10000);
        if (enable.exitStatus() == QProcess::NormalExit && enable.exitCode() == 0) {
            QTextStream(stdout) << "Added Pomo to the bar\n";
            // The shell's hot reload keeps the widget it compiled first, so an
            // updated widget only shows up after a restart.
            if (updating)
                QTextStream(stdout) << "Run `omarchy restart shell` to load the updated widget\n";
            return 0;
        }
        if (attempt == 9) {
            QTextStream(stderr) << enable.readAllStandardError();
            return 1;
        }
        QThread::msleep(500);
    }
    return 1;
}

int main(int argc, char *argv[]) {
    const QString command = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();

    // These drive the Pomo that is open and need no display.
    if (command == "toggle" || command == "skip" || command == "reset" || command == "longer" || command == "shorter")
        return runCommand(command);
    if (command == "alarm" || command == "quiet") {
        const QString value = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
        if (value == "on" || value == "off")
            return runCommand(command + " " + value);
        QTextStream(stderr) << "Usage: pomo " << command << " on|off\n";
        return 1;
    }
    if (command == "widget") {
        if (argc > 2 && QString(argv[2]) == "install")
            return installWidget();
        QTextStream(stderr) << "Usage: pomo widget install\n";
        return 1;
    }
    if (command == "--help" || command == "-h" || command == "help") {
        QTextStream(stdout) << "Usage: pomo [command]\n"
                               "  open            Open the timer window (the default)\n"
                               "  toggle          Start or pause the running timer\n"
                               "  skip            Skip to the next phase\n"
                               "  reset           Restart the current phase\n"
                               "  longer          Make the current phase a minute longer\n"
                               "  shorter         Make the current phase a minute shorter\n"
                               "  alarm on|off    Ring when a phase runs out, or stay silent\n"
                               "  quiet on|off    Silence notifications while focus runs, or leave them on\n"
                               "  widget install  Add the Pomo timer to the Omarchy bar\n";
        return 0;
    }
    if (!command.isEmpty() && command != "open") {
        QTextStream(stderr) << "pomo: unknown command '" << command << "'. Try pomo --help.\n";
        return 1;
    }

    // `omarchy agent look app` runs Pomo offscreen to see its window without a
    // display. Such a run keeps its timer in a throwaway folder, or in the one
    // POMO_LOOK_FILES names to show a timer that is already under way, and it
    // stays off the desktop, so looking never disturbs the real Pomo.
    const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
    const bool looking = !shot.isEmpty();
    std::unique_ptr<QTemporaryDir> throwaway;
    QString lookFiles = qEnvironmentVariable("POMO_LOOK_FILES");
    if (looking && lookFiles.isEmpty()) {
        throwaway = std::make_unique<QTemporaryDir>();
        lookFiles = throwaway->path();
    }

    // One Pomo at a time: a second launch brings the first one forward.
    if (!looking && Control::send("show"))
        return 0;

    QGuiApplication app(argc, argv);
    app.setApplicationName("pomo");
    app.setApplicationVersion(POMO_VERSION);

    // Matches the window to pomo.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("pomo");
    app.setWindowIcon(QIcon::fromTheme("pomo"));

    // Closing the window while a phase runs keeps Pomo in the background, so
    // the phase still ends with its notification and stays in the bar; the
    // window decides when to quit (see onClosing in Main.qml).
    app.setQuitOnLastWindowClosed(false);

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend(looking ? lookFiles + "/pomo.conf" : QString(), {},
                    looking ? [](const QString &, const QString &) { return true; } : Backend::Notifier());
    Control control(&backend, looking ? lookFiles + "/run" : QString());
    // A look is silent and leaves Do Not Disturb alone: `true` stands in for
    // the sound player and for the shell.
    Alarm alarm(&backend, looking ? "true" : QString());
    Quiet quiet(&backend, looking ? "true" : QString());
    control.attach(&alarm, &quiet);
    quitGracefully(&app);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    // The phase name comes from C++, so nudge it to re-read on a switch.
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::stateChanged);
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::errorChanged);
    QObject::connect(&translator, &Translator::changed, &alarm, &Alarm::changed);
    QObject::connect(&translator, &Translator::changed, &quiet, &Quiet::changed);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("alarm", &alarm);
    engine.rootContext()->setContextProperty("quiet", &quiet);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QObject::connect(&control, &Control::showRequested, window, [window] {
        window->show();
        window->raise();
        window->requestActivate();
    });

    // Looking: size the window to OMARCHY_LOOK_SIZE when given, press the keys
    // in OMARCHY_LOOK_KEYS through the window's Shortcuts, save the window once
    // it has settled, and quit.
    if (looking) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [window, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : window->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
            ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [window, shot] {
            window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
