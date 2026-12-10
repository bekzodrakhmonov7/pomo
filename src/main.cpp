// pomo — a Pomodoro focus timer for Omarchy.

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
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
#include "github.h"
#include "hooks.h"
#include "quiet.h"
#include "stats.h"
#include "statsmodel.h"
#include "tasklist.h"
#include "taskmodel.h"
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

static int runCommand(const QString &command, int patience = 2000) {
    switch (Control::ask(command, {}, patience)) {
    case Control::Done:
        return 0;
    case Control::Failed:
        // Only a done mark is answered so: of an issue, which stays open.
        QTextStream(stderr) << "pomo: couldn't close the issue on GitHub, so the task is not marked done\n";
        return 4;
    case Control::Unknown:
        // Pomo was upgraded while it was open: the window still runs the old one.
        QTextStream(stderr) << "pomo: the Pomo that is open is older than '" << command
                            << "'. Quit it (pomo quit) and open it again.\n";
        return 1;
    case Control::Late:
        QTextStream(stderr) << "pomo: Pomo didn't answer in time; '" << command << "' may still land\n";
        return 2;
    default:
        QTextStream(stderr) << "pomo: Pomo isn't running\n";
        return 3;
    }
}

// The program to start another Pomo from: the installed one when there is
// one, since this file may have been replaced since it was started.
static QString self(const char *argv0) {
    const QString installed = QStandardPaths::findExecutable("pomo");
    const QString running = QFileInfo("/proc/self/exe").symLinkTarget();
    if (QFileInfo::exists(running))
        return running;
    return installed.isEmpty() ? QString::fromLocal8Bit(argv0) : installed;
}

// Starts a Pomo with no window and has it take the command, so a key bound
// to `pomo toggle` works whether or not Pomo is open.
static int startHidden(const char *argv0, const QString &command) {
    if (!QProcess::startDetached(self(argv0), {"--hidden", command})) {
        QTextStream(stderr) << "pomo: couldn't start Pomo\n";
        return 1;
    }
    return 0;
}

static QString clockText(int seconds) {
    return QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
}

// What the timer is doing, for scripts and status lines. Exits 0 while it
// runs, 1 while it waits, and 3 when Pomo isn't open.
static int printStatus(bool json) {
    const QJsonObject state = Control::liveState();
    QTextStream out(stdout);
    if (state.isEmpty()) {
        if (json)
            out << "{}\n";
        else
            QTextStream(stderr) << "pomo: Pomo isn't running\n";
        return 3;
    }
    const bool running = state.value("running").toBool();
    if (json) {
        out << QJsonDocument(state).toJson(QJsonDocument::Compact) << "\n";
    } else {
        out << state.value("phase").toString() << (running ? " running " : " paused ")
            << clockText(state.value("remaining").toInt()) << " session "
            << state.value("cyclePosition").toInt() << "/" << state.value("cycleLength").toInt();
        // The task, when there is one, is the rest of the line.
        const QString name = TaskList::tidy(state.value("task").toString());
        out << (name.isEmpty() ? QString() : " " + name) << "\n";
    }
    return running ? 0 : 1;
}

// Where the saved timer and the history are kept.
static QString stateDirectory() {
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + "/.local/state";
    return base + "/pomo";
}

// Says what the current task is, or changes it: `pomo task` prints its name,
// `pomo task write chapter 3` picks the open task of that name, adding it to
// the task list when there is none, `pomo task --clear` leaves no current
// task, and `pomo task --done` marks the current task done. Changing it needs
// a Pomo that is open.
static int task(const QStringList &words) {
    if (words.isEmpty()) {
        // The open Pomo knows best; a closed one left it in the saved timer.
        QJsonObject state = Control::liveState();
        if (state.isEmpty()) {
            QFile saved(stateDirectory() + "/timer.json");
            if (saved.open(QIODevice::ReadOnly))
                state = QJsonDocument::fromJson(saved.read(65536)).object();
        }
        const QString name = TaskList::tidy(state.value("task").toString());
        if (name.isEmpty())
            return 1;
        QTextStream(stdout) << name << "\n";
        return 0;
    }
    if (words == QStringList{"--clear"})
        return runCommand("task");
    if (words == QStringList{"--done"}) {
        // The open Pomo answers a command only with whether it knew it, so
        // whether there is a current task to mark is read from the state it
        // publishes.
        const QJsonObject state = Control::liveState();
        if (!state.isEmpty() && TaskList::tidy(state.value("task").toString()).isEmpty())
            return 1;
        // An issue is done once GitHub has closed it, and Pomo answers when
        // GitHub has. That is waited for a little longer than Pomo itself
        // waits for gh.
        return runCommand("task --done", GitHub::Patience + 5000);
    }
    const QString name = TaskList::tidy(words.join(' '));
    if (name.isEmpty() || name.startsWith("--")) {
        QTextStream(stderr) << "Usage: pomo task [<the task's name> | --clear | --done]\n";
        return 1;
    }
    return runCommand("task " + name);
}

// The open tasks, a name a line, in the order the task list shows them. An
// issue's line goes on, after a tab, with its repository and number; a name
// has no tab in it, so a script can tell the two apart. They are read from
// what Pomo saved, so no Pomo needs to be open; the issues are among them
// only while pomo.conf has the GitHub source switched on.
static int printTasks() {
    QTextStream out(stdout);
    const bool gitHub = GitHub::switchedOn(Backend::defaultSettingsFile());
    for (const Backend::TaskRow &row : Backend::taskRows(stateDirectory(), gitHub)) {
        const QString mark = row.task.mark();
        out << row.task.name << (mark.isEmpty() ? QString() : "\t" + mark) << "\n";
    }
    return 0;
}

// A line of the stats by task or by repository: the sessions, the time they
// add up to, and whose they are. Both name the sessions of no task so.
static const char NoTask[] = "(no task)";
static void printTaken(int sessions, int minutes, const QString &name) {
    QTextStream(stdout) << QString::number(sessions).rightJustified(4) << (sessions == 1 ? " session   " : " sessions  ")
                        << QString::number(minutes / 60).rightJustified(3) << " h "
                        << QString::number(minutes % 60).rightJustified(2) << " min  " << name << "\n";
}

static int printTaskStats() {
    // The history has what was done and the task list what each task is
    // called now; both are files, so no Pomo needs to be open.
    for (const Stats::TaskTotal &total : Stats::byTask(stateDirectory()))
        printTaken(total.sessions, total.minutes, total.task.isEmpty() ? QString(NoTask) : total.task);
    return 0;
}

static int printRepositoryStats() {
    // The task list has the repository of each issue as well, and an id in
    // the history has it where the list has lost the task: files again, so
    // no Pomo needs to be open and nobody asks GitHub.
    for (const Stats::Group &group : Stats::byRepository(stateDirectory())) {
        printTaken(group.sessions, group.minutes,
                   group.kind == Stats::Group::Repository ? group.name
                   : group.kind == Stats::Group::LocalTasks ? QString("(local tasks)") : QString(NoTask));
    }
    return 0;
}

static int printStats() {
    // The history sits beside the saved timer; no Pomo needs to be open.
    const Stats::Counts counts = Stats::counts(stateDirectory(), QDateTime::currentMSecsSinceEpoch());
    auto line = [](const char *label, int sessions, int minutes) {
        QTextStream(stdout) << label << sessions << (sessions == 1 ? " session, " : " sessions, ")
                            << minutes / 60 << " h " << minutes % 60 << " min of focus\n";
    };
    line("Today:       ", counts.today, counts.todayMinutes);
    line("Last 7 days: ", counts.week, counts.weekMinutes);
    line("All time:    ", counts.all, counts.allMinutes);
    return 0;
}

// Copies the bar widget compiled into this binary into the user's Omarchy
// plugins, then puts it on the bar beside the clock. Running it again after
// an upgrade refreshes the widget's files.
static int installWidget() {
    const QString target = QDir::homePath() + "/.config/omarchy/plugins/pomo.timer";
    const bool updating = QFileInfo::exists(target + "/BarWidget.qml");
    // Files an older widget had and this one doesn't are not left behind.
    QStringList shipped;
    QDirIterator it(":/widget", QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString source = it.next();
        const QString destination = target + source.mid(QString(":/widget").size());
        shipped << destination;
        QDir().mkpath(QFileInfo(destination).absolutePath());
        QFile in(source);
        QSaveFile out(destination);
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)
            || out.write(in.readAll()) < 0 || !out.commit()) {
            QTextStream(stderr) << "pomo: couldn't write " << destination << "\n";
            return 1;
        }
    }
    QDirIterator old(target, QDir::Files, QDirIterator::Subdirectories);
    while (old.hasNext()) {
        const QString file = old.next();
        if (!shipped.contains(file))
            QFile::remove(file);
    }
    QTextStream(stdout) << "Installed the bar widget in " << target << "\n";

    if (QStandardPaths::findExecutable("omarchy").isEmpty()) {
        QTextStream(stderr) << "pomo: omarchy isn't installed, so the widget wasn't added to the bar\n";
        return 1;
    }
    // Already on the bar, it stays where the user put it.
    if (updating) {
        QTextStream(stdout) << "Run `omarchy restart shell` to load the updated widget\n";
        return 0;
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

// Takes the widget off the bar and removes its files. Uninstalling the
// package leaves both behind, since they live in the user's own folder.
static int removeWidget() {
    const QString target = QDir::homePath() + "/.config/omarchy/plugins/pomo.timer";
    if (!QStandardPaths::findExecutable("omarchy").isEmpty())
        QProcess::execute("omarchy", {"plugin", "disable", "pomo.timer"});
    if (QFileInfo::exists(target) && !QDir(target).removeRecursively()) {
        QTextStream(stderr) << "pomo: couldn't remove " << target << "\n";
        return 1;
    }
    QTextStream(stdout) << "Removed the bar widget\n";
    return 0;
}

// The keys a Shortcut of the window answers to, for a look to press it by:
// the one it has as its `sequence` and each of its `sequences`. A shortcut
// named for what it does, as StandardKey.Undo is, answers to every key the
// platform has for that.
static QList<QKeySequence> keysOf(const QObject *shortcut) {
    QVariantList named = shortcut->property("sequences").toList();
    named.append(shortcut->property("sequence"));
    QList<QKeySequence> keys;
    for (const QVariant &name : named) {
        if (name.typeId() == QMetaType::Int)
            keys += QKeySequence::keyBindings(QKeySequence::StandardKey(name.toInt()));
        else if (!name.toString().isEmpty())
            keys += QKeySequence(name.toString());
    }
    return keys;
}

int main(int argc, char *argv[]) {
    QString command = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    const QString second = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();

    // These drive the Pomo that is open and need no display.
    static const QStringList commands{"toggle", "start", "pause", "skip", "reset", "longer", "shorter",
                                      "undo", "redo", "new", "quit"};
    if (commands.contains(command)) {
        // Starting the timer opens Pomo when it isn't, out of sight.
        if ((command == "toggle" || command == "start") && Control::ask("ping") == Control::Nobody)
            return startHidden(argv[0], command);
        if (command == "quit" && Control::ask("ping") == Control::Nobody)
            return 0;
        return runCommand(command);
    }
    if (command == "alarm" || command == "quiet") {
        if (second == "on" || second == "off")
            return runCommand(command + " " + second);
        QTextStream(stderr) << "Usage: pomo " << command << " on|off\n";
        return 1;
    }
    if (command == "status")
        return printStatus(second == "--json");
    if (command == "stats") {
        if (second == "--by-task")
            return printTaskStats();
        if (second == "--by-repository")
            return printRepositoryStats();
        return printStats();
    }
    if (command == "task") {
        QStringList words;
        for (int i = 2; i < argc; ++i)
            words << QString::fromLocal8Bit(argv[i]);
        return task(words);
    }
    if (command == "tasks")
        return printTasks();
    if (command == "--version" || command == "-v" || command == "version") {
        QTextStream(stdout) << "pomo " << POMO_VERSION << "\n";
        return 0;
    }
    if (command == "widget") {
        if (second == "install")
            return installWidget();
        if (second == "remove")
            return removeWidget();
        QTextStream(stderr) << "Usage: pomo widget install|remove\n";
        return 1;
    }
    if (command == "--help" || command == "-h" || command == "help") {
        QTextStream(stdout) << "Usage: pomo [command]\n"
                               "  open            Open the timer window (the default)\n"
                               "  toggle          Start or pause the timer, opening Pomo out of sight if it isn't open\n"
                               "  start, pause    Start the timer, or pause it; sent twice, it lands once\n"
                               "  skip            Skip to the next phase\n"
                               "  reset           Restart the current phase\n"
                               "  new             Start the session count over\n"
                               "  longer          Make the current phase a minute longer\n"
                               "  shorter         Make the current phase a minute shorter\n"
                               "  undo, redo      Take back a skip, a restart, a change of length, or a task's done mark, removal or rename, or put it back\n"
                               "  alarm on|off    Ring when a phase runs out, or stay silent\n"
                               "  quiet on|off    Silence notifications while focus runs, or leave them on\n"
                               "  status [--json] Say what the timer is doing; exits 0 running, 1 paused, 3 not open\n"
                               "  stats           Count the focus sessions finished today, this week, and ever\n"
                               "  stats --by-task Count the sessions and the time each task took\n"
                               "  stats --by-repository\n"
                               "                  Count them for each repository, for the local tasks together, and for no task\n"
                               "  task [<name>]   Print the current task, or pick one by name, adding it when it's new; --clear picks none\n"
                               "  task --done     Mark the current task done, which closes an issue on GitHub; exits 1 no current task, 2 no answer in time, 3 not open, 4 issue not closed\n"
                               "  tasks           Print the open tasks, one a line; an issue's ends with its repository and number\n"
                               "  resume          Open Pomo out of sight if a phase was running when it last quit\n"
                               "  quit            Quit Pomo, even while a phase runs\n"
                               "  widget install  Add the Pomo timer to the Omarchy bar\n"
                               "  widget remove   Take it off the bar again\n"
                               "  --version       Print the version\n";
        return 0;
    }
    // A Pomo for the background: `--hidden <command>` from a key pressed while
    // Pomo was closed, `resume` from a login.
    bool hidden = false;
    QString firstCommand;
    if (command == "--hidden") {
        hidden = true;
        firstCommand = second;
        command.clear();
    } else if (command == "resume") {
        QFile saved(stateDirectory() + "/timer.json");
        if (!saved.open(QIODevice::ReadOnly)
            || !QJsonDocument::fromJson(saved.read(65536)).object().value("running").toBool())
            return 0;
        if (Control::ask("ping") != Control::Nobody)
            return 0;
        hidden = true;
        command.clear();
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
    if (!looking && !hidden && Control::send("show"))
        return 0;
    // Two launches in the same moment both get here, before either listens,
    // and the lock lets one in. It is taken before the timer is read: the
    // other one would count a focus session that ran out while Pomo was
    // closed, which is the first one's to count.
    const QString runtime = looking ? lookFiles + "/run" : QString();
    std::unique_ptr<QLockFile> lock = Control::claim(runtime);
    if (!lock) {
        // Another Pomo got there first, a moment ago: it has the timer.
        for (int attempt = 0; attempt < 20 && !hidden; ++attempt) {
            if (Control::send("show", runtime))
                break;
            QThread::msleep(100);
        }
        return 0;
    }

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
    Control control(&backend, std::move(lock), runtime);
    if (!control.listening())
        QTextStream(stderr) << "pomo: couldn't open the control socket in " << Control::defaultDirectory()
                            << ", so pomo's commands and the bar widget won't reach this Pomo\n";
    // A look is silent and leaves Do Not Disturb alone: `true` stands in for
    // the sound player and for the shell.
    Alarm alarm(&backend, looking ? "true" : QString());
    Quiet quiet(&backend, looking ? "true" : QString());
    if (!looking)
        control.setShell(QStandardPaths::findExecutable("omarchy-shell"));
    control.attach(&alarm, &quiet);
    // A look runs nobody's scripts.
    std::unique_ptr<Hooks> hooks;
    if (!looking)
        hooks = std::make_unique<Hooks>(&backend);
    // The task list, a row for each task, for the window to show.
    TaskModel tasks(&backend);
    // And the stats, for its stats view.
    StatsModel stats(&backend);
    // A look goes nowhere near GitHub, whatever its pomo.conf says: it runs
    // no gh. It shows the issues its files hold and asks for no others, and
    // with nobody to close an issue, none is marked done in it.
    GitHub github(&backend);
    if (looking)
        github.stayOffline();
    quitGracefully(&app);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    // The phase name comes from C++, so nudge it to re-read on a switch.
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::stateChanged);
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::errorChanged);
    QObject::connect(&translator, &Translator::changed, &alarm, &Alarm::changed);
    QObject::connect(&translator, &Translator::changed, &quiet, &Quiet::changed);
    QObject::connect(&translator, &Translator::changed, &github, &GitHub::errorChanged);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("tasks", &tasks);
    engine.rootContext()->setContextProperty("stats", &stats);
    engine.rootContext()->setContextProperty("alarm", &alarm);
    engine.rootContext()->setContextProperty("quiet", &quiet);
    engine.rootContext()->setContextProperty("control", &control);
    engine.rootContext()->setContextProperty("github", &github);
    if (hidden)
        engine.setInitialProperties({{"visible", false}});
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QObject::connect(&control, &Control::quitRequested, &app, &QCoreApplication::quit);
    if (!firstCommand.isEmpty())
        control.handle(firstCommand);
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
                        && shortcut->property("enabled").toBool() && keysOf(shortcut).contains(key)) {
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
