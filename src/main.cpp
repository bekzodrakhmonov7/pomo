// pomo — a Pomodoro focus timer for Omarchy.

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QThread>
#include <QUrl>

#include "backend.h"
#include "control.h"
#include "theme.h"
#include "translator.h"

static int runCommand(const QString &command) {
    if (Control::send(command))
        return 0;
    QTextStream(stderr) << "pomo: Pomo isn't running\n";
    return 1;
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

    // `pomo toggle|skip|reset` drive the open window and need no display.
    if (command == "toggle" || command == "skip" || command == "reset")
        return runCommand(command);
    if (command == "widget") {
        if (argc > 2 && QString(argv[2]) == "install")
            return installWidget();
        QTextStream(stderr) << "Usage: pomo widget install\n";
        return 1;
    }
    if (command == "--help" || command == "-h" || command == "help") {
        QTextStream(stdout) << "Usage: pomo [open|toggle|skip|reset|widget install]\n"
                               "  open     Open the timer window (the default)\n"
                               "  toggle   Start or pause the running timer\n"
                               "  skip     Skip to the next phase\n"
                               "  reset    Restart the current phase\n"
                               "  widget install  Add the Pomo timer to the Omarchy bar\n";
        return 0;
    }
    if (!command.isEmpty() && command != "open") {
        QTextStream(stderr) << "pomo: unknown command '" << command << "'. Try pomo --help.\n";
        return 1;
    }

    // One Pomo at a time: a second launch brings the first one forward.
    if (Control::send("show"))
        return 0;

    QGuiApplication app(argc, argv);
    app.setApplicationName("pomo");
    app.setApplicationVersion("0.2.0");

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
    Backend backend;
    Control control(&backend);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    // The phase name comes from C++, so nudge it to re-read on a switch.
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::stateChanged);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QObject::connect(&control, &Control::showRequested, window, [window] {
        window->show();
        window->raise();
        window->requestActivate();
    });

    return app.exec();
}
