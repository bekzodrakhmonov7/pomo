#pragma once

#include <QDir>
#include <QDirIterator>
#include <QLocalServer>
#include <QLocalSocket>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include <QtConcurrent>
#include <memory>

#include "alarm.h"
#include "backend.h"
#include "control.h"
#include "desktop.h"
#include "github.h"
#include "hooks.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "pomo.h"
#include "quiet.h"
#include "stats.h"
#include "taskmodel.h"
#include "theme.h"
#include "translator.h"

// What every test program runs in. The one guard is made in rig.cpp before
// main(), so no test class can leave it out: a stand-in for each of
// Desktop::programs comes first on the PATH, and the program has a home, a
// config folder, a state folder and a runtime folder of its own, all in a
// throwaway folder under TMPDIR, the runtime folder of mode 700. A stand-in
// notes in `reached` what it was asked, a line each, and exits with 1. Of
// the desktop's own config folder only qtengine's folder is copied in, so
// that the window keeps the session's font.
//
// A test that forgets to hand a part its program reaches a stand-in, and one
// that forgets a file or a folder writes into the throwaway folder: neither
// gets anywhere near the desktop's own. PomoTest's cleanup() fails the test
// that reached a stand-in, and when the program exits, a stand-in reached
// that no cleanup() reported fails the program.
struct Guard {
    QString folder, standIns, reached, home, config, state, runtime;
    Guard();
    ~Guard();
    QString standIn(const char *program) const { return standIns + '/' + program; }
};
extern const Guard guard;

// A fake clock, so a 25-minute phase passes instantly, and a notifier and a
// dismisser that note what the timer sends and takes down.
struct Rig {
    QTemporaryDir dir;
    // Noon, so no test crosses into another day without meaning to.
    qint64 now = QDateTime(QDate(2026, 3, 10), QTime(12, 0)).toMSecsSinceEpoch();
    // Time the computer was awake; it stays behind when the computer sleeps.
    qint64 awake = 0;
    // The title of each notification the timer sent, and of each it took
    // down once its phase was answered. Both outlive the timer, which takes
    // the last one down as it goes.
    QStringList notes;
    QStringList dismissed;
    // Whether a notification can be sent, and what is done as it is.
    bool notifierWorks = true;
    std::function<void()> onNote;
    std::unique_ptr<Backend> backend;
    // A Pomo that starts from nothing. Handed the rig of another, it is a
    // Pomo opened after that one on the same computer: it finds what that
    // one saved, its pomo.conf, timer, task list and history, and the time
    // is the time it was there. What a stand-in for gh keeps is not taken
    // along: every Pomo in a test has its own.
    explicit Rig(const Rig *left = nullptr) {
        if (left) {
            now = left->now;
            awake = left->awake;
            for (const QString &file : QDir(left->dir.path()).entryList(QDir::Files))
                if (!file.startsWith("gh"))
                    QFile::copy(left->dir.filePath(file), dir.filePath(file));
        }
        backend = std::make_unique<Backend>(dir.filePath("pomo.conf"), [this] { return now; },
            [this](const QString &title, const QString &) {
                if (onNote)
                    onNote();
                notes << title;
                return notifierWorks;
            },
            [this](const QString &title) { dismissed << title; }, [this] { return awake; });
    }
    void pass(qint64 ms) { now += ms; awake += ms; backend->tick(); }
    // The lid closes for this long, or the system time is set forward or back.
    void sleep(qint64 ms) { now += ms; backend->tick(); }

    // A new Pomo started on the same files and clock.
    struct Reopen : std::unique_ptr<Backend> {
        explicit Reopen(Rig &rig)
            : std::unique_ptr<Backend>(std::make_unique<Backend>(rig.dir.filePath("pomo.conf"),
                  [&rig] { return rig.now; },
                  [&rig](const QString &title, const QString &) { rig.notes << title; return true; },
                  [&rig](const QString &title) { rig.dismissed << title; },
                  [&rig] { return rig.awake; })) {}
    };
};

// A moment of March 2026, the month a rig's clock starts in, at noon on its
// 10th: where to move the clock to, and when to ask the stats.
inline qint64 march(int day, int hour, int minute = 0) {
    return QDateTime(QDate(2026, 3, day), QTime(hour, minute)).toMSecsSinceEpoch();
}

// The same of the April after it, for what takes more days than March has.
inline qint64 april(int day, int hour, int minute = 0) {
    return QDateTime(QDate(2026, 4, day), QTime(hour, minute)).toMSecsSinceEpoch();
}

inline bool writeFile(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

inline QString readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// The names of the open tasks as `pomo tasks` prints them: in the task
// list's order, read from what Pomo saved, whether or not a Pomo is open on
// those files, and with the issues only when the pomo.conf there has the
// GitHub source switched on.
inline QStringList openTasks(const QTemporaryDir &dir) {
    QStringList names;
    for (const Backend::TaskRow &row : Backend::taskRows(dir.path(), GitHub::switchedOn(dir.filePath("pomo.conf"))))
        names << row.task.name;
    return names;
}

// The finished focus sessions of each task, added up from Pomo's files the
// way `pomo stats --by-task` adds them up: "Lecture 3: 2", and "(no task): 1"
// for the sessions of none.
inline QStringList sessionsByTask(const Rig &rig) {
    QStringList lines;
    for (const Stats::TaskTotal &total : Stats::byTask(rig.dir.path()))
        lines << QString("%1: %2").arg(total.task.isEmpty() ? "(no task)" : total.task).arg(total.sessions);
    lines.sort();
    return lines;
}

// A task as the task list's file has it, tasks.json in the state directory,
// found by its name: what Pomo keeps of a task, open or not, for whoever
// reads the file. Empty when the file has no task of that name.
inline QJsonObject savedTask(const QTemporaryDir &dir, const QString &name) {
    const QJsonObject saved = QJsonDocument::fromJson(readFile(dir.filePath("tasks.json")).toUtf8()).object();
    for (const QJsonValue &task : saved.value("tasks").toArray()) {
        if (task.toObject().value("name").toString() == name)
            return task.toObject();
    }
    return {};
}

// Finishes focus sessions for a task the way its user would: the task is
// made the current task, and each session is started and runs out, the break
// after it skipped. The timer is left on a focus phase that hasn't begun.
inline void finish(Rig &rig, const QString &task, int sessions = 1) {
    rig.backend->setTask(task);
    for (int session = 0; session < sessions; ++session) {
        rig.backend->toggle();
        rig.pass(qint64(rig.backend->total()) * 1000);
        rig.backend->skip();
    }
}

// Days go by with Pomo left open and its timer, used before, standing still.
// The first press of a new day only brings up the day's timer, so it is
// pressed here, and the next one starts a focus session: finish() works as
// on the first day.
inline void daysLater(Rig &rig, int days) {
    rig.sleep(days * 24 * 3600000LL);
    rig.backend->toggle();
}

// Writes lines to the history of a rig as a Pomo would have: when each
// session ended, its minutes, and its task's name and id where it had a
// task. With a Pomo open on the rig, behind its back: its stats have them
// only once they are added up anew.
inline void writeHistory(Rig &rig, const QByteArray &lines) {
    QFile history(rig.backend->historyFile());
    QVERIFY(history.open(QIODevice::Append));
    QCOMPARE(history.write(lines), lines.size());
}

// A program for the tests to hand over in place of a real one.
inline QString script(const QString &path, const QByteArray &body) {
    writeFile(path, "#!/bin/sh\n" + body);
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

// An Alarm on a Rig's timer. Its stand-in for pw-play notes what it was asked
// to play in `played`, then keeps playing for the seconds given, or leaves at
// once with the exit code given. Its stand-in for the on-screen display notes
// in `shown` what the alarm shows while it is off.
struct Bell {
    Rig rig;
    QString sound = rig.dir.filePath("ring.oga");
    QString played = rig.dir.filePath("played");
    QString shown = rig.dir.filePath("shown");
    std::unique_ptr<Alarm> alarm;
    explicit Bell(int seconds = 0, int exitCode = 0) {
        writeFile(sound, "any file will do");
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("alarm/sound", sound);
        const QByteArray ending = seconds > 0 ? "exec sleep " + QByteArray::number(seconds)
                                              : "exit " + QByteArray::number(exitCode);
        alarm = std::make_unique<Alarm>(rig.backend.get(),
            script(rig.dir.filePath("player"), "echo \"$@\" >> '" + played.toUtf8() + "'\n" + ending + "\n"),
            script(rig.dir.filePath("display"), "echo \"$@\" >> '" + shown.toUtf8() + "'\n"));
    }
};

// A stand-in for omarchy-shell, which quiet focus asks for Do Not Disturb and
// Control tells of a new state, so that the bar is refreshed. It keeps Do Not
// Disturb in the file `dnd`, off unless it is made with "on", notes every
// call in `calls`, a line of its second and third words each: "isDnd" and
// "setDnd on" from quiet focus, "pomo.timer refresh" from Control. It fails
// for as long as the file `broken` exists.
//
// Its files are in a folder of its own in the guard's, which goes when the
// program exits. Control tells the bar through a shell it starts and leaves
// to run, the last time as its Pomo closes, so the shell may still be running
// when the test and its rig are gone.
struct Shell {
    QString dnd, calls, broken, program;
    explicit Shell(const QByteArray &initially = "off") {
        QTemporaryDir folder(guard.folder + "/shell-XXXXXX");
        folder.setAutoRemove(false);
        dnd = folder.filePath("dnd");
        calls = folder.filePath("calls");
        broken = folder.filePath("broken");
        writeFile(dnd, initially + "\n");
        program = script(folder.filePath("shell"),
            "[ -e '" + broken.toUtf8() + "' ] && exit 1\n"
            "echo \"$2${3:+ $3}\" >> '" + calls.toUtf8() + "'\n"
            "case \"$2\" in\n"
            "  isDnd) cat '" + dnd.toUtf8() + "' ;;\n"
            "  setDnd) echo \"$3\" > '" + dnd.toUtf8() + "'; echo \"$3\" ;;\n"
            "esac\n");
    }

    // What it was asked, a call each, and Do Not Disturb as it keeps it.
    QStringList said() const { return readFile(calls).split('\n', Qt::SkipEmptyParts); }
    QString state() const { return readFile(dnd).trimmed(); }
};

// A Quiet on a Rig's timer, handed a stand-in shell, which this is as well:
// said() and state() are the shell's. The note quiet focus keeps beside the
// timer while it holds Do Not Disturb is `note`.
struct Hush : Shell {
    Rig rig;
    QString note = rig.dir.filePath("silenced");
    // The path the Quiet is handed for its shell: the stand-in's, unless a
    // test hands another.
    QString handed = program;
    std::unique_ptr<Quiet> quiet;
    explicit Hush(const QByteArray &initially = "off", bool start = true) : Shell(initially) {
        if (start)
            open();
    }
    void open() { quiet = std::make_unique<Quiet>(rig.backend.get(), handed); }

    // Waits until the shell has answered everything asked of it so far.
    bool settle() {
        bool settled = false;
        quiet->afterwards([&settled] { settled = true; });
        return QTest::qWaitFor([&settled] { return settled; });
    }
};

// A stand-in for gh, kept in a Rig's directory, and the only gh a test hands
// to Pomo: the real one is signed in as whoever runs the tests. It notes
// every call in the file `calls`, a line of arguments each, and answers a
// search with what the file `answer` holds: no issue, until a test assigns
// some. For as long as the file `held` exists it keeps whoever called it
// waiting, the call noted and not answered, and for as long as the file
// `broken` exists it fails, with the exit code written there. It prints its
// answer all the same, so that a test sees Pomo go by how gh ended. Two more
// files hold one kind of call and let the other through: `searchHeld` the
// searches, whose answer is the one of the moment they are let go, and
// `tellingHeld` the calls that close an issue or open it again.
//
// It is the same stand-in however often it is made on one directory, so a
// test can set it up before its window opens and read it afterwards.
struct Gh {
    QString answer, calls, held, searchHeld, tellingHeld, broken, program;
    explicit Gh(const QTemporaryDir &dir)
        : answer(dir.filePath("gh-answer")), calls(dir.filePath("gh-calls")), held(dir.filePath("gh-held")),
          searchHeld(held + "-search"), tellingHeld(held + "-issue"),
          broken(dir.filePath("gh-broken")), program(dir.filePath("gh")) {
        if (!QFile::exists(answer))
            writeFile(answer, "[]\n");
        script(program,
            "echo \"$*\" >> '" + calls.toUtf8() + "'\n"
            "while [ -e '" + held.toUtf8() + "' ] || [ -e '" + held.toUtf8() + "'-\"$1\" ]; do sleep 0.02; done\n"
            "[ \"$1 $2\" = 'search issues' ] && cat '" + answer.toUtf8() + "'\n"
            "[ -e '" + broken.toUtf8() + "' ] && exit \"$(cat '" + broken.toUtf8() + "')\"\n"
            "exit 0\n");
    }

    // An issue as gh's search prints one.
    static QJsonObject issue(const QString &repository, int number, const QString &title) {
        return {{"number", number},
                {"title", title},
                {"url", QString("https://github.com/%1/issues/%2").arg(repository).arg(number)},
                {"repository", QJsonObject{{"name", repository.section('/', 1)}, {"nameWithOwner", repository}}}};
    }
    // The open issues assigned to whoever is signed in, from here on.
    void assign(const QList<QJsonObject> &issues) const {
        QJsonArray list;
        for (const QJsonObject &issue : issues)
            list.append(issue);
        writeFile(answer, QJsonDocument(list).toJson());
    }

    // The calls so far, the arguments of each.
    QStringList said() const { return readFile(calls).split('\n', Qt::SkipEmptyParts); }
    // Those of them that told GitHub to change something, where a search
    // only asks: the issues closed and opened again.
    QStringList told() const {
        QStringList told;
        for (const QString &call : said()) {
            if (!call.startsWith("search "))
                told << call;
        }
        return told;
    }
};

// Switches the GitHub source on the way its user does, in pomo.conf, which
// is read when Pomo starts: in a Window, before it opens.
inline void switchGitHubOn(const Rig &rig) {
    QFile conf(rig.dir.filePath("pomo.conf"));
    if (conf.open(QIODevice::Append))
        conf.write("[github]\nenabled=true\n");
}

// The window's item with this objectName. What a layout or a Repeater makes
// isn't a QObject child of the window, so walk the items instead.
inline QQuickItem *item(QQuickItem *from, const QString &name) {
    for (QQuickItem *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (QQuickItem *found = item(child, name))
            return found;
    }
    return nullptr;
}

// Every item with this objectName, from the top of the window down: the rows
// of a list, of which item() gives only the first.
inline QList<QQuickItem *> items(QQuickItem *from, const QString &name) {
    QList<QQuickItem *> found;
    const std::function<void(QQuickItem *)> walk = [&](QQuickItem *parent) {
        for (QQuickItem *child : parent->childItems()) {
            if (child->objectName() == name)
                found << child;
            walk(child);
        }
    };
    walk(from);
    std::stable_sort(found.begin(), found.end(), [](QQuickItem *a, QQuickItem *b) {
        return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
    });
    return found;
}

// Whether an item can be seen inside the one that scrolls it: neither above
// its top edge nor below its bottom one. (What the stats have in sight is
// another thing, the bars a room keeps: Summary::inSight().)
inline bool visibleIn(QQuickItem *row, QQuickItem *scrolled) {
    const qreal top = row->mapToScene(QPointF()).y(), edge = scrolled->mapToScene(QPointF()).y();
    return top >= edge - 0.5 && top + row->height() <= edge + scrolled->height() + 0.5;
}

// The real Main.qml on a Rig's timer, opened the way Pomo opens its own: by a
// Pomo, made on a desktop of the rig's own. The theme and the language are
// the rig's rather than the desktop's, and it collects anything the QML warns
// about.
//
// A new timer has nothing under way, so the window opens on the task list;
// T shows the timer. What a test hands over is done to the rig before the
// Pomo is made: the timer and the tasks a Pomo finds when it is opened, and
// what its pomo.conf says. Handed the rig of another Pomo as well, it opens
// on what that one saved, as the next Pomo on the same computer does.
//
// Its GitHub source is handed the stand-in for gh, and is off like anyone's
// until the test switches it on. Its quiet focus and Control are handed a
// stand-in shell, with Do Not Disturb off to begin with: focus silences
// notifications through it, and the bar is told through it of each change.
// A test that wants the desktop otherwise changes it with a function of its
// own, before the Pomo is made: one that takes gh away opens a window whose
// GitHub source is offline from the start, as a look's is.
struct Window {
    Rig rig;
    Gh gh{rig.dir};
    Shell shell;
    // Before the Pomo, so that it outlives the engine, which may still warn
    // as it closes the window.
    QStringList warnings;
    // Made once the test has had its say: all but the timer read what it
    // left, as the parts of a Pomo opened on those files do.
    std::unique_ptr<Pomo> pomo;
    // The Pomo's parts, by their names in the tests.
    Translator &translator;
    Theme &theme;
    Control &control;
    Alarm &alarm;
    Quiet &quiet;
    TaskModel &tasks;
    GitHub &github;
    QQmlApplicationEngine &engine;
    QQuickWindow *window = nullptr;
    explicit Window(const std::function<void(Rig &)> &before = {}, const Rig *left = nullptr,
                    const std::function<void(Desktop &)> &changeDesktop = {})
        : rig(left), pomo(open(rig, gh, shell, before, changeDesktop)), translator(pomo->translator),
          theme(pomo->theme), control(pomo->control), alarm(pomo->alarm), quiet(pomo->quiet), tasks(pomo->tasks),
          github(pomo->github), engine(pomo->engine) {
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                warnings << error.toString();
        });
        window = pomo->load();
    }

    // Runs `before`, then claims the lock in the rig's runtime folder and
    // makes the Pomo on it. Its timer is the rig's, made before the lock:
    // the app claims the lock before it makes its timer, and that order is
    // the app's to keep. Its desktop has the rig's files and folders, the
    // stand-in shell and the stand-in for gh; the alarm rings and shows
    // nothing, no hook hears the timer, no Hyprland is asked, so the corners
    // stay sharp, and the GitHub source goes online once pomo.conf switches
    // it on. Then the test's own change, if it has one, is made to it.
    static std::unique_ptr<Pomo> open(Rig &rig, const Gh &gh, const Shell &shell,
                                      const std::function<void(Rig &)> &before,
                                      const std::function<void(Desktop &)> &changeDesktop) {
        if (before)
            before(rig);
        Desktop desktop;
        desktop.languageFile = rig.dir.filePath("language");
        desktop.themeDirectory = rig.dir.path();
        desktop.runtimeDirectory = rig.dir.filePath("run");
        desktop.shell = shell.program;
        desktop.gh = gh.program;
        if (changeDesktop)
            changeDesktop(desktop);
        return std::make_unique<Pomo>(rig.backend.get(), Control::claim(desktop.runtimeDirectory), desktop);
    }

    // Waits until no refresh is under way: whatever was asked of GitHub so
    // far has been answered, and the answer is in the task list.
    bool answered() const {
        return QTest::qWaitFor([this] { return !github.refreshing(); });
    }

    // The line at the bottom of the window.
    QString status() const {
        const QObject *label = window->findChild<QObject *>("status");
        return label ? label->property("text").toString() : QString();
    }

    // Types text as the keyboard would, a key for each character, to
    // whatever in the window has the keys at that moment.
    void type(const QString &text) {
        for (const QChar character : text) {
            if (character.unicode() < 128) {
                QTest::keyClick(window, character.toLatin1());
                continue;
            }
            // A letter that is on no key Qt Test knows arrives as its text.
            QKeyEvent press(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(character));
            QCoreApplication::sendEvent(window, &press);
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_unknown, Qt::NoModifier, QString(character));
            QCoreApplication::sendEvent(window, &release);
        }
    }

    // The line a task's name is typed into, when it is open; null when not.
    QQuickItem *line() const {
        QQuickItem *line = item(window->contentItem(), "line");
        return line && line->isVisible() ? line : nullptr;
    }

    // What that line holds; empty when it is not open as well.
    QString typed() const { return line() ? line()->property("text").toString() : QString(); }

    // The view that is up, by what is in sight: the task list, the timer's
    // ring or the stats. Empty when it is none of them, or more than one.
    QString view() const {
        QStringList up;
        for (const auto &[view, part] : {std::pair{"tasks", "tasks"}, {"timer", "ring"}, {"stats", "stats"}}) {
            const QQuickItem *shown = item(window->contentItem(), part);
            if (shown && shown->isVisible())
                up << view;
        }
        return up.size() == 1 ? up.first() : QString();
    }

    // The task list's rows, from the top down: those the list has made,
    // which is every row of a list that fits the window.
    QList<QQuickItem *> rows() const { return items(window->contentItem(), "row"); }

    // The names the rows show, from the top down; of every row, or only of
    // the rows where the part with this objectName shows: "current", the
    // current task's mark.
    QStringList names(const QString &showing = {}) const {
        QStringList names;
        for (QQuickItem *row : rows()) {
            const QQuickItem *part = showing.isEmpty() ? row : item(row, showing);
            const QQuickItem *name = item(row, "name");
            if (part && part->isVisible() && name)
                names << name->property("text").toString();
        }
        return names;
    }

    // What marks each row's task as one from elsewhere, from the top down:
    // an issue's repository and number, and nothing for a local task, whose
    // row shows no mark.
    QStringList marks() const {
        QStringList marks;
        for (QQuickItem *row : rows()) {
            const QQuickItem *mark = item(row, "mark");
            marks << (mark && mark->isVisible() ? mark->property("text").toString() : QString());
        }
        return marks;
    }

    // What each row says its task has taken, from the top down: its finished
    // focus sessions and their time, and nothing for a row that says none.
    QStringList taken() const {
        QStringList taken;
        for (QQuickItem *row : rows()) {
            const QQuickItem *sessions = item(row, "sessions");
            taken << (sessions && sessions->isVisible() ? sessions->property("text").toString() : QString());
        }
        return taken;
    }
};

// The bar widget's Model.js, loaded the way the shell loads it: imported by
// QML. Answers cross as JSON, so a test sees just what the widget would.
struct BarModel {
    QQmlEngine engine;
    std::unique_ptr<QObject> object;
    QString problem;
    BarModel() {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQml
            import "qrc:/widget/Model.js" as Model
            QtObject {
                function parse(text) { return JSON.stringify(Model.parseState(text)) }
                function remaining(text, now) { return Model.remaining(Model.parseState(text), now) }
                function progress(text, now) { return Model.progress(Model.parseState(text), now) }
                function key(text, scanCode) { return Model.keyName(text, scanCode) }
                function waited(text, now) { return Model.waited(Model.parseState(text), now) }
                function untilNextSecond(text, now) { return Model.untilNextSecond(Model.parseState(text), now) }
                function staleness(text) { return Model.staleness(Model.parseState(text)) }
                function version() { return Model.version }
            }
        )", QUrl("qrc:/widget/BarModelTest.qml"));
        object.reset(component.create());
        problem = component.errorString();
    }

    QVariant call(const char *function, const QVariant &first, const QVariant &second = {}) {
        QVariant answer;
        if (second.isValid())
            QMetaObject::invokeMethod(object.get(), function, Q_RETURN_ARG(QVariant, answer), Q_ARG(QVariant, first), Q_ARG(QVariant, second));
        else
            QMetaObject::invokeMethod(object.get(), function, Q_RETURN_ARG(QVariant, answer), Q_ARG(QVariant, first));
        return answer;
    }

    // The timer the widget makes of a state file; isNull() when it makes none.
    QJsonDocument parse(const QByteArray &state) {
        return QJsonDocument::fromJson(call("parse", QString::fromUtf8(state)).toString().toUtf8());
    }
};

// The files of the bar widget, as they ship in the binary.
inline QStringList widgetFiles(const QString &suffix) {
    QStringList files;
    QDirIterator it(":/widget", QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        if (file.endsWith(suffix))
            files << file;
    }
    files.sort();
    return files;
}

inline QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
inline QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
inline QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

// A variable of the environment as a test wants it while this lasts: set to
// the value given, or unset when it is given none. It is put back as it was,
// set or unset, when this goes: in a test program, as the guard left it.
struct Variable {
    const char *const name;
    const bool wasSet = qEnvironmentVariableIsSet(name);
    const QByteArray before = qgetenv(name);
    explicit Variable(const char *name) : name(name) { qunsetenv(name); }
    Variable(const char *name, const QString &value) : name(name) { qputenv(name, value.toUtf8()); }
    ~Variable() {
        if (wasSet)
            qputenv(name, before);
        else
            qunsetenv(name);
    }
};

// Hyprland's instance variable, which says that the session is Hyprland's,
// as a test wants it: set to the made-up instance given, or unset when none
// is. The guard leaves it as the session has it, set in the maintainer's
// and unset in CI's and the smoke script's, so a test whose outcome depends
// on it says which it means.
struct Hyprland : Variable {
    Hyprland() : Variable("HYPRLAND_INSTANCE_SIGNATURE") {}
    explicit Hyprland(const QString &instance) : Variable("HYPRLAND_INSTANCE_SIGNATURE", instance) {}
};

// What the test class of every test program is: each file of tests is a
// program of its own, named for the part of Pomo it tests. Its set-up checks
// that the guard is in place, and its clean-up fails the test that reached a
// stand-in of the guard.
class PomoTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

protected:
    static void write(const QString &path, const QByteArray &contents);
};
