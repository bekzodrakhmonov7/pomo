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
#include "github.h"
#include "hooks.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "quiet.h"
#include "taskmodel.h"
#include "theme.h"
#include "translator.h"

// A fake clock and notifier, so a 25-minute phase passes instantly.
struct Rig {
    QTemporaryDir dir;
    // Noon, so no test crosses into another day without meaning to.
    qint64 now = QDateTime(QDate(2026, 3, 10), QTime(12, 0)).toMSecsSinceEpoch();
    // Time the computer was awake; it stays behind when the computer sleeps.
    qint64 awake = 0;
    QStringList notes;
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
            }, [this] { return awake; });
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
                  [&rig] { return rig.awake; })) {}
    };
};

static bool writeFile(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

static QString readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// The names of the open tasks as `pomo tasks` prints them: in the task
// list's order, read from what Pomo saved, whether or not a Pomo is open on
// those files, and with the issues only when the pomo.conf there has the
// GitHub source switched on.
static QStringList openTasks(const QTemporaryDir &dir) {
    QStringList names;
    for (const Backend::TaskRow &row : Backend::taskRows(dir.path(), GitHub::switchedOn(dir.filePath("pomo.conf"))))
        names << row.task.name;
    return names;
}

// The finished focus sessions of each task, added up from Pomo's files the
// way `pomo stats --by-task` adds them up: "Lecture 3: 2", and "(no task): 1"
// for the sessions of none.
static QStringList sessionsByTask(const Rig &rig) {
    QStringList lines;
    for (const Backend::TaskTotal &total : Backend::taskTotals(rig.dir.path()))
        lines << QString("%1: %2").arg(total.task.isEmpty() ? "(no task)" : total.task).arg(total.sessions);
    lines.sort();
    return lines;
}

// A task as the task list's file has it, tasks.json in the state directory,
// found by its name: what Pomo keeps of a task, open or not, for whoever
// reads the file. Empty when the file has no task of that name.
static QJsonObject savedTask(const QTemporaryDir &dir, const QString &name) {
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
static void finish(Rig &rig, const QString &task, int sessions = 1) {
    rig.backend->setTask(task);
    for (int session = 0; session < sessions; ++session) {
        rig.backend->toggle();
        rig.pass(qint64(rig.backend->total()) * 1000);
        rig.backend->skip();
    }
}

// A program for the tests to hand over in place of a real one.
static QString script(const QString &path, const QByteArray &body) {
    writeFile(path, "#!/bin/sh\n" + body);
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

// An Alarm on a Rig's timer. Its stand-in for pw-play notes what it was asked
// to play in `played`, then keeps playing for the seconds given, or leaves at
// once with the exit code given.
struct Bell {
    Rig rig;
    QString sound = rig.dir.filePath("ring.oga");
    QString played = rig.dir.filePath("played");
    std::unique_ptr<Alarm> alarm;
    explicit Bell(int seconds = 0, int exitCode = 0) {
        writeFile(sound, "any file will do");
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("alarm/sound", sound);
        const QByteArray ending = seconds > 0 ? "exec sleep " + QByteArray::number(seconds)
                                              : "exit " + QByteArray::number(exitCode);
        alarm = std::make_unique<Alarm>(rig.backend.get(), script(rig.dir.filePath("player"),
            "echo \"$@\" >> '" + played.toUtf8() + "'\n" + ending + "\n"));
    }
};

// A Quiet on a Rig's timer. Its stand-in for omarchy-shell keeps Do Not
// Disturb in the file `dnd`, notes every call in `calls`, and fails for as
// long as the file `broken` exists.
struct Hush {
    Rig rig;
    QString dnd = rig.dir.filePath("dnd");
    QString calls = rig.dir.filePath("calls");
    QString broken = rig.dir.filePath("broken");
    QString note = rig.dir.filePath("silenced");
    QString shell;
    std::unique_ptr<Quiet> quiet;
    explicit Hush(const QByteArray &initially = "off", bool start = true) {
        writeFile(dnd, initially + "\n");
        shell = script(rig.dir.filePath("shell"),
            "[ -e '" + broken.toUtf8() + "' ] && exit 1\n"
            "echo \"$2${3:+ $3}\" >> '" + calls.toUtf8() + "'\n"
            "case \"$2\" in\n"
            "  isDnd) cat '" + dnd.toUtf8() + "' ;;\n"
            "  setDnd) echo \"$3\" > '" + dnd.toUtf8() + "'; echo \"$3\" ;;\n"
            "esac\n");
        if (start)
            open();
    }
    void open() { quiet = std::make_unique<Quiet>(rig.backend.get(), shell); }

    QStringList said() const { return readFile(calls).split('\n', Qt::SkipEmptyParts); }
    QString state() const { return readFile(dnd).trimmed(); }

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
static void switchGitHubOn(const Rig &rig) {
    QFile conf(rig.dir.filePath("pomo.conf"));
    if (conf.open(QIODevice::Append))
        conf.write("[github]\nenabled=true\n");
}

// The window's item with this objectName. What a layout or a Repeater makes
// isn't a QObject child of the window, so walk the items instead.
static QQuickItem *item(QQuickItem *from, const QString &name) {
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
static QList<QQuickItem *> items(QQuickItem *from, const QString &name) {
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

// Whether an item is in sight inside the one that scrolls it: neither above
// its top edge nor below its bottom one.
static bool inSight(QQuickItem *row, QQuickItem *scrolled) {
    const qreal top = row->mapToScene(QPointF()).y(), edge = scrolled->mapToScene(QPointF()).y();
    return top >= edge - 0.5 && top + row->height() <= edge + scrolled->height() + 0.5;
}

// The real Main.qml on a Rig's timer, with a theme and a language of its own
// rather than the desktop's, collecting anything the QML warns about.
//
// A new timer has nothing under way, so the window opens on the task list;
// T shows the timer. What a test hands over is done to the rig before the
// window opens: the timer and the tasks a Pomo finds when it is opened, and
// what its pomo.conf says. Handed the rig of another Pomo as well, it opens
// on what that one saved, as the next Pomo on the same computer does.
//
// Its GitHub source is always handed the stand-in for gh, and is off like
// anyone's until the test switches it on.
struct Window {
    Rig rig;
    Translator translator{rig.dir.filePath("language"), ":/i18n"};
    Theme theme{rig.dir.path()};
    Alarm alarm{rig.backend.get(), "true"};
    Quiet quiet{rig.backend.get(), "true"};
    Control control{rig.backend.get(), rig.dir.filePath("run")};
    TaskModel tasks{rig.backend.get()};
    Gh gh{rig.dir};
    std::unique_ptr<GitHub> github;
    QStringList warnings;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;
    explicit Window(const std::function<void(Rig &)> &before = {}, const Rig *left = nullptr) : rig(left) {
        if (before)
            before(rig);
        // The source reads pomo.conf as it is made, so it is made after the
        // test has had its say there.
        github = std::make_unique<GitHub>(rig.backend.get(), gh.program);
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                warnings << error.toString();
        });
        // As main() does, so a test can put the window in another language.
        QCoreApplication::installTranslator(&translator);
        QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
        QObject::connect(&translator, &Translator::changed, github.get(), &GitHub::errorChanged);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", rig.backend.get());
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("alarm", &alarm);
        engine.rootContext()->setContextProperty("quiet", &quiet);
        engine.rootContext()->setContextProperty("control", &control);
        engine.rootContext()->setContextProperty("github", github.get());
        engine.load(QUrl("qrc:/Main.qml"));
        window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    }

    // Waits until no refresh is under way: whatever was asked of GitHub so
    // far has been answered, and the answer is in the task list.
    bool answered() const {
        return QTest::qWaitFor([this] { return !github->refreshing(); });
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

    // The view that is up, by what is in sight: the task list or the timer's
    // ring. Empty when it is neither or both.
    QString view() const {
        const QQuickItem *list = item(window->contentItem(), "tasks"), *ring = item(window->contentItem(), "ring");
        const bool tasks = list && list->isVisible(), timer = ring && ring->isVisible();
        return tasks == timer ? QString() : tasks ? "tasks" : "timer";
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
static QStringList widgetFiles(const QString &suffix) {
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

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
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
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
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

class PomoTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle("Material");
        // The real gh is signed in as whoever runs the tests, and no test is
        // to run it. Each hands Pomo a stand-in of its own; should one ever
        // leave Pomo to find gh by itself, what it finds is this one, first
        // on the PATH: it goes nowhere and leaves a note, and cleanup() fails
        // the test that got there.
        QVERIFY(m_guard.isValid());
        script(m_guard.filePath("gh"), "echo \"$*\" >> '" + m_guard.filePath("reached").toUtf8() + "'\nexit 1\n");
        qputenv("PATH", m_guard.path().toUtf8() + ":" + qgetenv("PATH"));
        QCOMPARE(QStandardPaths::findExecutable("gh"), m_guard.filePath("gh"));
    }

    void cleanup()
    {
        const QString reached = readFile(m_guard.filePath("reached"));
        QFile::remove(m_guard.filePath("reached"));
        QVERIFY2(reached.isEmpty(), qPrintable("Pomo was left to find gh by itself, and ran: gh " + reached));
    }

    void startsWithAPausedFocusPhase()
    {
        Rig rig;
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.backend->remaining(), 25 * 60);
        QVERIFY(!rig.backend->running());
        rig.pass(60000);
        QCOMPARE(rig.backend->remaining(), 25 * 60);
    }

    void countsDownWhileRunningAndHoldsWhilePaused()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(90500);
        QCOMPARE(rig.backend->remaining(), 25 * 60 - 90);
        rig.backend->toggle();
        rig.pass(600000);
        QCOMPARE(rig.backend->remaining(), 25 * 60 - 90);
        QVERIFY(rig.backend->progress() > 0.05 && rig.backend->progress() < 0.07);
    }

    void finishedFocusNotifiesAndQueuesABreak()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(rig.backend->completed(), 1);
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 5 * 60);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});

        rig.backend->toggle();
        rig.pass(5 * 60000);
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.notes.last(), QString("Time to focus"));
    }

    void everyFourthBreakIsLong()
    {
        Rig rig;
        for (int i = 0; i < 4; ++i) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            if (i < 3) { rig.backend->toggle(); rig.pass(5 * 60000); }
        }
        QCOMPARE(rig.backend->phase(), int(Backend::LongBreak));
        QCOMPARE(rig.backend->remaining(), 15 * 60);
        QCOMPARE(rig.backend->completed(), 4);
    }

    void skippingFocusDoesNotCountIt()
    {
        Rig rig;
        rig.backend->skip();
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(rig.backend->completed(), 0);
        rig.backend->skip();
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QVERIFY(rig.notes.isEmpty());
    }

    void undoBringsBackAnAccidentalReset()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->reset();
        QCOMPARE(rig.backend->remaining(), 25 * 60);
        QVERIFY(rig.backend->canUndo());
        rig.backend->undo();
        QCOMPARE(rig.backend->remaining(), 15 * 60);
        rig.backend->redo();
        QCOMPARE(rig.backend->remaining(), 25 * 60);
    }

    void adjustKeepsElapsedTimeAndIsRemembered()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(5 * 60000);
        rig.backend->adjust(5);
        QCOMPARE(rig.backend->total(), 30 * 60);
        QCOMPARE(rig.backend->remaining(), 25 * 60);
        // Never shorter than the five minutes already spent.
        rig.backend->adjust(-100);
        QCOMPARE(rig.backend->total(), 5 * 60);
        QCOMPARE(rig.backend->remaining(), 1);

        Backend reopened(rig.dir.filePath("pomo.conf"), [] { return qint64(0); }, [](auto &, auto &) { return true; });
        QCOMPARE(reopened.lengthMinutes(Backend::Focus), 5);
        QCOMPARE(reopened.remaining(), 5 * 60);
    }

    void aNewDayStartsTheCountOver()
    {
        Rig rig;
        for (int i = 0; i < 3; ++i) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->skip();
        }
        QCOMPARE(rig.backend->cyclePosition(), 4);
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->toggle();
        rig.backend.reset();

        // Later the same day everything is as it was left.
        rig.now += 3 * 3600000;
        {
            Rig::Reopen same(rig);
            QCOMPARE(same->completed(), 3);
            QCOMPARE(same->remaining(), 15 * 60);
        }
        // The next day begins with session 1 of 4 and a whole focus phase.
        rig.now += 24 * 3600000;
        Rig::Reopen next(rig);
        QCOMPARE(next->completed(), 0);
        QCOMPARE(next->cyclePosition(), 1);
        QCOMPARE(next->phase(), int(Backend::Focus));
        QCOMPARE(next->remaining(), 25 * 60);
        QVERIFY(!next->running());
    }

    void aPomoLeftOpenOvernightStartsOverAtTheFirstPress()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        rig.now += 24 * 3600000;
        rig.awake += 24 * 3600000;

        rig.backend->toggle();
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.backend->completed(), 0);
        QVERIFY(!rig.backend->running());
        rig.backend->toggle();
        QVERIFY(rig.backend->running());
    }

    void aNewCycleStartsTheCountOverAndCanBeUndone()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->newCycle();
        QCOMPARE(rig.backend->completed(), 0);
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        rig.backend->undo();
        QCOMPARE(rig.backend->completed(), 1);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
    }

    void theLongBreakComesAfterAsManySessionsAsPomoConfSays()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath("pomo.conf"), "[cycle]\nsessions=2\n");
        qint64 now = 1000000;
        Backend backend(dir.filePath("pomo.conf"), [&] { return now; }, [](auto &, auto &) { return true; });
        QCOMPARE(backend.cycleLength(), 2);
        backend.toggle();
        now += 25 * 60000;
        backend.tick();
        QCOMPARE(backend.phase(), int(Backend::ShortBreak));
        backend.skip();
        QCOMPARE(backend.cyclePosition(), 2);
        // Skipping the last focus of a cycle leads to the long break as well.
        backend.skip();
        QCOMPARE(backend.phase(), int(Backend::LongBreak));
        backend.undo();
        backend.toggle();
        now += 25 * 60000;
        backend.tick();
        QCOMPARE(backend.phase(), int(Backend::LongBreak));
    }

    void everyFinishedSessionGoesInTheHistory()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->skip();
        rig.backend->skip();  // A skipped focus is not a finished one.
        rig.backend->skip();
        rig.backend->adjust(5);
        rig.backend->toggle();
        rig.pass(30 * 60000);
        QCOMPARE(readFile(rig.backend->historyFile()).count('\n'), 2);

        Backend::Stats stats = Backend::stats(rig.backend->historyFile(), rig.now);
        QCOMPARE(stats.today, 2);
        QCOMPARE(stats.todayMinutes, 55);
        QCOMPARE(stats.week, 2);
        stats = Backend::stats(rig.backend->historyFile(), rig.now + 3 * 24 * 3600000LL);
        QCOMPARE(stats.today, 0);
        QCOMPARE(stats.week, 2);
        stats = Backend::stats(rig.backend->historyFile(), rig.now + 30 * 24 * 3600000LL);
        QCOMPARE(stats.week, 0);
        QCOMPARE(stats.all, 2);
        QCOMPARE(stats.allMinutes, 55);
        // A file that isn't a history counts as none.
        writeFile(rig.backend->historyFile(), "what\n\n2026-13-45T99:00:00\t25\n");
        QCOMPARE(Backend::stats(rig.backend->historyFile(), rig.now).all, 0);
    }

    void aSessionIsWrittenDownWithItsTask()
    {
        Rig rig;
        QCOMPARE(rig.backend->task(), QString());
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->skip();

        // One line, however it was typed, and never a long one.
        rig.backend->setTask("  Lecture 3:\tinverses\nand more ");
        QCOMPARE(rig.backend->task(), QString("Lecture 3: inverses and more"));
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->skip();
        rig.backend->toggle();
        rig.pass(25 * 60000);
        // A session of no task is written as it always was. One of a task
        // has the task's name, so the file reads on its own, and after it
        // the task's id, the same for every session of the task.
        const QStringList lines = readFile(rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines[0].section('\t', 1), QString("25"));
        const QString id = rig.backend->taskId();
        QVERIFY(!id.isEmpty());
        QCOMPARE(lines[1].section('\t', 1), "25\tLecture 3: inverses and more\t" + id);
        QCOMPARE(lines[2].section('\t', 1), "25\tLecture 3: inverses and more\t" + id);
        rig.backend->setTask(QString(500, QChar('x')));
        QCOMPARE(rig.backend->task().size(), 120);

        // The sessions of a task still count as sessions.
        QCOMPARE(Backend::stats(rig.backend->historyFile(), rig.now).today, 3);
        const QVector<Backend::TaskTotal> totals = Backend::taskTotals(rig.dir.path());
        QCOMPARE(totals.size(), 2);
        QCOMPARE(totals[0].task, QString("Lecture 3: inverses and more"));
        QCOMPARE(totals[0].sessions, 2);
        QCOMPARE(totals[0].minutes, 50);
        QCOMPARE(totals[1].task, QString());
        QCOMPARE(totals[1].sessions, 1);
    }

    void theStatsFollowATaskAndNotItsSpelling()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        rig.backend->toggle();
        rig.pass(25 * 60000);
        const QString id = rig.backend->taskId();

        // Sessions as other days left them in the history: the same task
        // under a name it had then, two from before the task list with the
        // name it was added under and no id, three with a name and no id
        // that no task was added under, two of a task that is on no list
        // any more, and one of no task.
        QFile history(rig.backend->historyFile());
        QVERIFY(history.open(QIODevice::Append));
        history.write("2026-03-09T10:00:00\t50\tLecture three\t" + id.toUtf8() + "\n"
                      "2026-03-08T10:00:00\t25\tLecture 3\n"
                      "2026-03-08T11:00:00\t25\tLecture 3\n"
                      "2026-03-08T12:00:00\t10\tSeminar\n"
                      "2026-03-08T13:00:00\t10\tSeminar\n"
                      "2026-03-08T14:00:00\t10\tSeminar\n"
                      "2026-03-07T10:00:00\t10\tDraft\tgone\n"
                      "2026-03-07T11:00:00\t10\tEssay\tgone\n"
                      "2026-03-06T10:00:00\t5\n");
        history.close();

        const QVector<Backend::TaskTotal> totals = Backend::taskTotals(rig.dir.path());
        QCOMPARE(totals.size(), 4);
        // Counted by id, and shown under the name the task has now. The
        // sessions from before the task list are the task's as well.
        QCOMPARE(totals[0].id, id);
        QCOMPARE(totals[0].task, QString("Lecture 3"));
        QCOMPARE(totals[0].sessions, 4);
        QCOMPARE(totals[0].minutes, 125);
        // A name that never was a task's is counted under the name alone,
        // as it always was.
        QCOMPARE(totals[1].id, QString());
        QCOMPARE(totals[1].task, QString("Seminar"));
        QCOMPARE(totals[1].sessions, 3);
        QCOMPARE(totals[1].minutes, 30);
        // A task the list has lost keeps the name it was last written with.
        QCOMPARE(totals[2].id, QString("gone"));
        QCOMPARE(totals[2].task, QString("Essay"));
        QCOMPARE(totals[2].sessions, 2);
        QCOMPARE(totals[2].minutes, 20);
        QCOMPARE(totals[3].task, QString());
        QCOMPARE(totals[3].sessions, 1);
    }

    void theTaskSurvivesARestartAndLeavesTheTimerAlone()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(rig.backend->waiting());
        // Naming a task is not an answer to a phase that waits.
        rig.backend->setTask("Problem set 1");
        QVERIFY(rig.backend->waiting());
        Rig::Reopen again(rig);
        QCOMPARE(again->task(), QString("Problem set 1"));
        again->setTask("");
        QCOMPARE(Rig::Reopen(rig)->task(), QString());
    }

    void aNamedTaskGoesOnTheTaskList()
    {
        Rig rig;
        QCOMPARE(openTasks(rig.dir), QStringList());
        rig.backend->setTask("Lecture 3");
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});

        // The task list's file has it as a local task, open, and added at
        // that moment, under an id the timer knows its current task by.
        const QJsonObject task = savedTask(rig.dir, "Lecture 3");
        const QString id = rig.backend->taskId();
        QVERIFY(!id.isEmpty());
        QCOMPARE(task.value("id").toString(), id);
        QCOMPARE(task.value("source").toString(), QString("local"));
        QCOMPARE(task.value("state").toString(), QString("open"));
        QCOMPARE(qint64(task.value("addedAt").toDouble()), rig.now);

        // Naming it again, however it is typed, picks it and makes no twin.
        rig.backend->setTask("Problem set 1");
        rig.backend->setTask("  Lecture 3\t\n");
        QCOMPARE(rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(openTasks(rig.dir), (QStringList{"Lecture 3", "Problem set 1"}));
        QCOMPARE(rig.backend->taskId(), id);

        // Clearing the current task takes nothing off the list.
        rig.backend->setTask("");
        QCOMPARE(rig.backend->task(), QString());
        QCOMPARE(openTasks(rig.dir), (QStringList{"Lecture 3", "Problem set 1"}));
    }

    void theTaskListSurvivesARestartAndANewDay()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        rig.backend->setTask("Problem set 1");
        const QString id = savedTask(rig.dir, "Problem set 1").value("id").toString();
        QVERIFY(!id.isEmpty());
        // The saved timer knows the current task by its id, not only by a
        // name that may change.
        QVERIFY(readFile(rig.backend->stateFile()).contains(id));
        rig.backend.reset();

        // The next morning the current task is still the current task, the
        // first of the list: a session finished then is written down for
        // the same task.
        rig.now += 20 * 3600000;
        Rig::Reopen next(rig);
        QCOMPARE(next->task(), QString("Problem set 1"));
        QCOMPARE(openTasks(rig.dir), (QStringList{"Problem set 1", "Lecture 3"}));
        // The first press on a timer left from yesterday brings up today's.
        next->toggle();
        next->toggle();
        QVERIFY(next->running());
        rig.now += 25 * 60000;
        rig.awake += 25 * 60000;
        next->tick();
        QCOMPARE(readFile(next->historyFile()).trimmed().section('\t', 2), "Problem set 1\t" + id);

        // Naming one of yesterday's picks it from the list. With one more
        // named after it, the list is that one, the current task; then the
        // task that was worked on; then the one that wasn't.
        next->setTask("Lecture 3");
        QCOMPARE(openTasks(rig.dir), (QStringList{"Lecture 3", "Problem set 1"}));
        next->setTask("Reading");
        QCOMPARE(openTasks(rig.dir), (QStringList{"Reading", "Problem set 1", "Lecture 3"}));

        // The order is worked out from the history and the current task, so
        // the Pomo opened on these files after this one has the same rows.
        next.reset();
        Rig::Reopen later(rig);
        QStringList rows;
        for (const Backend::TaskRow &row : later->taskRows())
            rows << QString("%1: %2").arg(row.task.name).arg(row.sessions);
        QCOMPARE(rows, (QStringList{"Reading: 0", "Problem set 1: 1", "Lecture 3: 0"}));
    }

    void aTaskNamedBeforeTheTaskListIsTakenIntoIt()
    {
        Rig rig;
        const QString saved = rig.backend->stateFile();
        rig.backend.reset();
        // The timer as a Pomo from before the task list saved it: the task
        // is a name in the timer's file, and there is no list.
        write(saved, QString("{\"phase\":0,\"running\":false,\"endsAt\":0,\"remainingMs\":1500000,\"totalMs\":1500000,"
                             "\"completed\":1,\"savedAt\":%1,\"task\":\"Lecture 3\"}").arg(rig.now).toUtf8());
        QCOMPARE(openTasks(rig.dir), QStringList());

        Rig::Reopen upgraded(rig);
        QCOMPARE(upgraded->task(), QString("Lecture 3"));
        QCOMPARE(upgraded->completed(), 1);
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        // From that start on the saved timer knows the task by its id.
        const QString id = savedTask(rig.dir, "Lecture 3").value("id").toString();
        QVERIFY(!id.isEmpty());
        QVERIFY(readFile(saved).contains(id));

        // The start after that finds it on the list, and adds no second.
        upgraded.reset();
        Rig::Reopen again(rig);
        QCOMPARE(again->task(), QString("Lecture 3"));
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
    }

    void aSessionThatEndedBeforeTheFirstStartGoesToTheTaskTakenIn()
    {
        Rig rig;
        const QString saved = rig.backend->stateFile();
        rig.backend.reset();
        // An older Pomo was closed with a minute of focus left on a task.
        write(saved, QString("{\"phase\":0,\"running\":true,\"endsAt\":%1,\"remainingMs\":60000,\"totalMs\":1500000,"
                             "\"completed\":0,\"savedAt\":%2,\"task\":\"Lecture 3\"}")
                         .arg(rig.now + 60000).arg(rig.now).toUtf8());

        rig.now += 3600000;
        Rig::Reopen upgraded(rig);
        QCOMPARE(upgraded->completed(), 1);
        const QString id = savedTask(rig.dir, "Lecture 3").value("id").toString();
        QVERIFY(!id.isEmpty());
        QCOMPARE(readFile(upgraded->historyFile()).trimmed().section('\t', 1), "25\tLecture 3\t" + id);
    }

    void aDoneTaskIsKeptWithTheTimeItWasMarked()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        rig.backend->setTask("Problem set 1");
        const QString id = rig.backend->taskId();
        rig.backend->toggle();
        rig.pass(25 * 60000);
        const qint64 marked = rig.now;
        rig.backend->markDone(id);
        QCOMPARE(rig.backend->task(), QString());
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        // Only an open task can be marked, or picked.
        rig.pass(60000);
        rig.backend->markDone(id);
        rig.backend->pickTask(id);
        QCOMPARE(rig.backend->task(), QString());
        rig.backend.reset();

        // The next day it is still off the task list and still in the task
        // list's file: done, since the moment it was marked, and under its
        // name in the stats with the session it took.
        rig.now += 20 * 3600000;
        Rig::Reopen next(rig);
        QCOMPARE(next->task(), QString());
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        const QJsonObject kept = savedTask(rig.dir, "Problem set 1");
        QCOMPARE(kept.value("id").toString(), id);
        QCOMPARE(kept.value("state").toString(), QString("done"));
        QCOMPARE(qint64(kept.value("doneAt").toDouble()), marked);
        const QVector<Backend::TaskTotal> totals = Backend::taskTotals(rig.dir.path());
        QCOMPARE(totals.size(), 1);
        QCOMPARE(totals[0].task, QString("Problem set 1"));
        QCOMPARE(totals[0].sessions, 1);
    }

    void aRemovedTaskIsKeptOffTheTaskListAndIsNotDone()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        rig.backend->setTask("Problem set 1");
        const QString id = rig.backend->taskId();
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->removeTask(id);
        QCOMPARE(rig.backend->task(), QString());
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        // Only an open task can be removed, renamed, marked done or picked.
        rig.pass(60000);
        rig.backend->removeTask(id);
        QCOMPARE(rig.backend->renameTask(id, "Problem set 2"), QString());
        rig.backend->markDone(id);
        rig.backend->pickTask(id);
        QCOMPARE(rig.backend->task(), QString());
        rig.backend.reset();

        // The next day it is still off the task list and still in the task
        // list's file, under the name it had: removed, which is not done,
        // and in the stats with the session it took.
        rig.now += 20 * 3600000;
        Rig::Reopen next(rig);
        QCOMPARE(next->task(), QString());
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        const QJsonObject kept = savedTask(rig.dir, "Problem set 1");
        QCOMPARE(kept.value("id").toString(), id);
        QCOMPARE(kept.value("state").toString(), QString("removed"));
        QCOMPARE(qint64(kept.value("doneAt").toDouble()), qint64(0));
        const QVector<Backend::TaskTotal> totals = Backend::taskTotals(rig.dir.path());
        QCOMPARE(totals.size(), 1);
        QCOMPARE(totals[0].task, QString("Problem set 1"));
        QCOMPARE(totals[0].sessions, 1);
    }

    void aDoneTaskStaysCurrentThroughARestartUntilItsPhaseIsOver()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        const QString id = rig.backend->taskId();
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->markDone(id);
        QCOMPARE(rig.backend->task(), QString("Lecture 3"));
        rig.backend.reset();

        // Five minutes later Pomo is back and the phase still runs, for the
        // task that was marked done in it.
        rig.now += 5 * 60000;
        rig.awake += 5 * 60000;
        {
            Rig::Reopen back(rig);
            QVERIFY(back->running());
            QCOMPARE(back->task(), QString("Lecture 3"));
            QCOMPARE(openTasks(rig.dir), QStringList());
        }

        // The phase runs out while Pomo is closed. The session is the
        // task's, and the Pomo that opens after it has no current task, at
        // that start and at the ones after it.
        rig.now += 3600000;
        {
            Rig::Reopen later(rig);
            QCOMPARE(later->completed(), 1);
            QCOMPARE(readFile(later->historyFile()).trimmed().section('\t', 1), "25\tLecture 3\t" + id);
            QCOMPARE(later->task(), QString());
        }
        {
            Rig::Reopen again(rig);
            QCOMPARE(again->task(), QString());

            // A phase paused partway and left overnight is not carried into
            // the next day, and neither is the task marked done in it.
            again->setTask("Problem set 1");
            again->skip();
            again->toggle();
            rig.now += 10 * 60000;
            rig.awake += 10 * 60000;
            again->tick();
            again->toggle();
            again->markDone(again->taskId());
            QCOMPARE(again->task(), QString("Problem set 1"));
        }
        rig.now += 20 * 3600000;
        Rig::Reopen tomorrow(rig);
        QCOMPARE(tomorrow->remaining(), 25 * 60);
        QCOMPARE(tomorrow->task(), QString());
        QVERIFY(!readFile(tomorrow->stateFile()).contains("Problem set 1"));
    }

    void noNumberOfFinishedSessionsMarksATaskDone()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        // Twelve focus sessions and the breaks after them, three long ones
        // among those.
        for (int session = 0; session < 12; ++session) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->toggle();
            rig.pass(15 * 60000);
        }
        QCOMPARE(rig.backend->completed(), 12);
        QCOMPARE(sessionsByTask(rig), QStringList{"Lecture 3: 12"});
        // The task is as open as it was, and still the current one.
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(rig.backend->task(), QString("Lecture 3"));
    }

    void holdingMinusEndsThePhaseWithoutShrinkingTheNextOne()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(20 * 60000 + 30000);
        for (int i = 0; i < 30; ++i)
            rig.backend->adjust(-1);
        QCOMPARE(rig.backend->remaining(), 30);
        QCOMPARE(rig.backend->total(), 21 * 60);
        QCOMPARE(QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).value("minutes/focus").toInt(), 21);
    }

    void undoPutsBackTheTimerThatWouldHaveBeen()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->adjust(1);
        QCOMPARE(rig.backend->remaining(), 16 * 60);
        // Ten more minutes of work are not handed back with the minute.
        rig.pass(10 * 60000);
        rig.backend->undo();
        QCOMPARE(rig.backend->total(), 25 * 60);
        QCOMPARE(rig.backend->remaining(), 5 * 60);
        QVERIFY(rig.backend->running());
        QCOMPARE(QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).value("minutes/focus").toInt(), 25);
    }

    void undoDoesNotCountTimeTheTimerStoodStill()
    {
        // A minute added, then a pause: taking the minute back leaves the
        // timer paused where it was.
        Rig rig;
        rig.backend->toggle();
        rig.pass(5 * 60000);
        rig.backend->adjust(1);
        rig.backend->toggle();
        rig.pass(30 * 60000);
        rig.backend->undo();
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->total(), 25 * 60);
        QCOMPARE(rig.backend->remaining(), 20 * 60);
        rig.backend->redo();
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 21 * 60);

        // A reset taken back an hour later picks up where the timer stopped.
        rig.backend->toggle();
        rig.pass(60000);
        rig.backend->reset();
        rig.pass(60 * 60000);
        rig.backend->undo();
        QVERIFY(rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 20 * 60);
    }

    void undoDoesNotTakeBackAFinishedSession()
    {
        Rig rig;
        rig.backend->toggle();
        rig.backend->adjust(1);
        rig.pass(26 * 60000);
        QCOMPARE(rig.backend->completed(), 1);
        QVERIFY(!rig.backend->canUndo());
        rig.backend->undo();
        QCOMPARE(rig.backend->completed(), 1);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));

        // Nor does a redo left over from before the timer was started again.
        rig.backend->reset();
        rig.backend->undo();
        QVERIFY(rig.backend->canRedo());
        rig.backend->toggle();
        QVERIFY(!rig.backend->canRedo());
    }

    void aNewDayForgetsTheTimersActionsAndKeepsTheTaskLists()
    {
        Rig rig;
        rig.backend->setTask("Lecture 3");
        const QString id = rig.backend->taskId();
        rig.backend->adjust(1);
        rig.backend->markDone(id);
        rig.backend->skip();
        QCOMPARE(openTasks(rig.dir), QStringList());

        // Pomo is left open overnight, and the first press brings up the
        // new day's timer.
        rig.now += 24 * 3600000;
        rig.awake += 24 * 3600000;
        rig.backend->toggle();
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));

        // The skip and the minute more went with yesterday's timer. The task
        // list is the same list as yesterday, and the mark is still the last
        // thing done to it.
        QVERIFY(rig.backend->canUndo());
        rig.backend->undo();
        QCOMPARE(openTasks(rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(rig.backend->task(), QString("Lecture 3"));
        QVERIFY(!rig.backend->canUndo());
        QCOMPARE(rig.backend->total(), 26 * 60);
    }

    void aPressRightAfterThePhaseEndsStillCountsIt()
    {
        // The phase is over but the next tick hasn't noticed yet.
        Rig rig;
        rig.backend->toggle();
        rig.now += 25 * 60000 + 100;
        rig.awake += 25 * 60000 + 100;
        rig.backend->toggle();
        QCOMPARE(rig.backend->completed(), 1);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
    }

    void aLengthThatIsNotANumberKeepsTheUsualOne()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath("pomo.conf"), "[minutes]\nfocus=45m\nshort_break=\nlong_break=20\n");
        Backend backend(dir.filePath("pomo.conf"), [] { return qint64(1000000); }, [](auto &, auto &) { return true; });
        QCOMPARE(backend.lengthMinutes(Backend::Focus), 25);
        QCOMPARE(backend.lengthMinutes(Backend::ShortBreak), 5);
        QCOMPARE(backend.lengthMinutes(Backend::LongBreak), 20);
        QCOMPARE(backend.remaining(), 25 * 60);

        // Out of range is still a number, and is brought into range.
        writeFile(dir.filePath("pomo.conf"), "[minutes]\nfocus=0\nshort_break=500\n");
        Backend clamped(dir.filePath("pomo.conf"), [] { return qint64(1000000); }, [](auto &, auto &) { return true; });
        QCOMPARE(clamped.lengthMinutes(Backend::Focus), 1);
        QCOMPARE(clamped.lengthMinutes(Backend::ShortBreak), 180);
    }

    void aLengthEditedWhilePomoWasClosedAppliesToTheWaitingPhase()
    {
        Rig rig;
        rig.backend->skip();
        rig.backend->skip();  // A fresh focus, saved as 25 minutes.
        rig.backend.reset();
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("minutes/focus", 50);

        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->total(), 50 * 60);
        QCOMPARE(reopened->remaining(), 50 * 60);
        reopened->adjust(1);
        QCOMPARE(reopened->total(), 51 * 60);
        QCOMPARE(reopened->remaining(), 51 * 60);
    }

    void aPhaseUnderWayKeepsItsLengthWhenPomoConfChanges()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->toggle();
        rig.backend.reset();
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("minutes/focus", 50);

        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->total(), 25 * 60);
        QCOMPARE(reopened->remaining(), 15 * 60);
        // Total and time left move together from there.
        reopened->adjust(1);
        QCOMPARE(reopened->total(), 26 * 60);
        QCOMPARE(reopened->remaining(), 16 * 60);
    }

    void theSystemTimeSetBackDoesNotStretchThePhase()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.sleep(-3600000);
        QCOMPARE(rig.backend->remaining(), 15 * 60);
        rig.pass(15 * 60000);
        QCOMPARE(rig.backend->completed(), 1);
    }

    void focusWaitsWhileTheComputerSleeps()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(60000);
        rig.sleep(8 * 3600000);
        // Nobody focused through the night: nothing is counted or announced.
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 24 * 60);
        QCOMPARE(rig.backend->completed(), 0);
        QVERIFY(rig.notes.isEmpty());

        // A break is time away anyway, so it runs out while asleep.
        rig.backend->toggle();
        rig.pass(24 * 60000);
        rig.backend->toggle();
        rig.sleep(3600000);
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.backend->completed(), 1);
    }

    void reportsATimerItCannotSave()
    {
        Rig rig;
        QVERIFY(rig.backend->error().isEmpty());
        // A folder where the file should be: nothing can be written there.
        QFile::remove(rig.backend->stateFile());
        QVERIFY(QDir().mkpath(rig.backend->stateFile() + "/in-the-way"));
        rig.backend->toggle();
        QVERIFY(rig.backend->error().contains("Couldn't save the timer"));

        // The next save that works takes the complaint back.
        QVERIFY(QDir(rig.backend->stateFile()).removeRecursively());
        rig.backend->toggle();
        QVERIFY(rig.backend->error().isEmpty());
    }

    void aRunningTimerWithNoEndTimeWaitsInstead()
    {
        Rig rig;
        const QString path = rig.backend->stateFile();
        rig.backend.reset();
        write(path, R"({"phase":0,"running":true,"totalMs":1500000,"remainingMs":600000,"completed":2,"savedAt":)"
                        + QByteArray::number(rig.now) + "}");
        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->phase(), int(Backend::Focus));
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->completed(), 2);
        QCOMPARE(reopened->remaining(), 10 * 60);
    }

    void aRunningPhaseKeepsCountingWhilePomoIsClosed()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend.reset();  // Closed, or crashed.

        rig.now += 5 * 60000;
        Rig::Reopen reopened(rig);
        QVERIFY(reopened->running());
        QCOMPARE(reopened->phase(), int(Backend::Focus));
        QCOMPARE(reopened->remaining(), 10 * 60);

        rig.now += 10 * 60000;
        rig.awake += 10 * 60000;
        reopened->tick();
        QCOMPARE(reopened->phase(), int(Backend::ShortBreak));
        QCOMPARE(reopened->completed(), 1);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
    }

    void aPhaseThatEndedWhilePomoWasClosedCounts()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(60000);
        rig.backend.reset();

        rig.now += 3 * 3600000;
        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->phase(), int(Backend::ShortBreak));
        QCOMPARE(reopened->completed(), 1);
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->remaining(), 5 * 60);
        // Hours late, a notification would only be noise.
        QVERIFY(rig.notes.isEmpty());
    }

    void sessionsAndPausedTimeSurviveARestart()
    {
        Rig rig;
        for (int i = 0; i < 2; ++i) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->toggle();
            rig.pass(5 * 60000);
        }
        rig.backend->toggle();
        rig.pass(7 * 60000);
        rig.backend->toggle();
        rig.backend.reset();

        rig.now += 3600000;
        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->completed(), 2);
        QCOMPARE(reopened->cyclePosition(), 3);
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->remaining(), 18 * 60);
    }

    void aDamagedStateFileStartsFresh()
    {
        Rig rig;
        rig.backend->toggle();
        const QString path = rig.backend->stateFile();
        rig.backend.reset();
        write(path, "{\"phase\": 7, \"totalMs\": -1}");

        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->phase(), int(Backend::Focus));
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->remaining(), 25 * 60);
    }

    void aFinishedPhaseRingsTheAlarm()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_COMPARE(readFile(bell.played), bell.sound + "\n");

        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.played), bell.sound + "\n" + bell.sound + "\n");
        QTRY_VERIFY(!bell.alarm->ringing());
        QVERIFY(bell.alarm->error().isEmpty());
    }

    void anUnansweredAlarmRingsAgainAFewTimes()
    {
        Bell bell;
        bell.alarm->setRepeat(60, 2);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QVERIFY(bell.rig.backend->waiting());
        QTRY_COMPARE(readFile(bell.played).count('\n'), 3);
        QTest::qWait(300);
        QCOMPARE(readFile(bell.played).count('\n'), 3);

        // Answered, it is not rung for again.
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.played).count('\n'), 4);
        bell.rig.backend->toggle();
        QVERIFY(!bell.rig.backend->waiting());
        QTest::qWait(300);
        QCOMPARE(readFile(bell.played).count('\n'), 4);
    }

    void aMutedAlarmShowsItselfInstead()
    {
        Rig rig;
        const QString shown = rig.dir.filePath("shown");
        Alarm alarm(rig.backend.get(), "true", script(rig.dir.filePath("osd"), "echo \"$@\" >> '" + shown.toUtf8() + "'\n"));
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QTest::qWait(200);
        QVERIFY(!QFile::exists(shown));

        alarm.setEnabled(false);
        rig.backend->toggle();
        rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(shown), QString("-m Time to focus -d 6000\n"));
    }

    void theEndOfABreakMayHaveItsOwnSoundAndVolume()
    {
        Bell bell;
        const QString gong = bell.rig.dir.filePath("gong, soft.oga");
        writeFile(gong, "any file will do");
        // Written the way a person would, unquoted, comma and all.
        QFile conf(bell.rig.dir.filePath("pomo.conf"));
        QVERIFY(conf.open(QIODevice::Append));
        conf.write("sound_break=" + gong.toUtf8() + "\nvolume=40\n");
        conf.close();

        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_COMPARE(readFile(bell.played), "--volume=0.40 " + bell.sound + "\n");
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.played), "--volume=0.40 " + bell.sound + "\n--volume=0.40 " + gong + "\n");
    }

    void aWaitingPhaseIsAnsweredByAnyTouch()
    {
        Rig rig;
        QStringList dismissed;
        rig.backend->setDismisser([&](const QString &title) { dismissed << title; });
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(rig.backend->waiting());
        QCOMPARE(rig.backend->waitingSince(), rig.now);
        QVERIFY(dismissed.isEmpty());

        // Starting the break takes the notification down with it.
        rig.backend->toggle();
        QVERIFY(!rig.backend->waiting());
        QCOMPARE(dismissed, QStringList{"Time for a break"});

        // A skip is not a phase running out: nothing waits.
        rig.backend->skip();
        QVERIFY(!rig.backend->waiting());
    }

    void skippingOrRestartingNeverRings()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.backend->skip();
        bell.rig.backend->reset();
        QVERIFY(!bell.alarm->ringing());
        QVERIFY(!QFile::exists(bell.played));
    }

    void touchingTheTimerStopsTheAlarm()
    {
        Bell bell(30);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_VERIFY(QFile::exists(bell.played));
        QVERIFY(bell.alarm->ringing());

        bell.rig.backend->toggle();
        QTRY_VERIFY(!bell.alarm->ringing());
        QVERIFY(bell.alarm->error().isEmpty());
    }

    void aMutedAlarmStaysSilentAndIsRemembered()
    {
        Bell bell(30);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_VERIFY(QFile::exists(bell.played));

        // Muting cuts off a ring that is under way, too.
        bell.alarm->toggle();
        QVERIFY(!bell.alarm->enabled());
        QTRY_VERIFY(!bell.alarm->ringing());
        QFile::remove(bell.played);

        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QVERIFY(!bell.alarm->ringing());
        QVERIFY(!QFile::exists(bell.played));

        Alarm reopened(bell.rig.backend.get(), "true");
        QVERIFY(!reopened.enabled());
    }

    void noAlarmForAPhaseThatEndedWhileTheComputerSlept()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000 + 3600000);
        QCOMPARE(bell.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(bell.rig.notes, QStringList{"Time for a break"});
        QVERIFY(!bell.alarm->ringing());
        QVERIFY(!QFile::exists(bell.played));
    }

    void reportsAMissingAlarmSound()
    {
        Bell bell;
        QFile::remove(bell.sound);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QVERIFY(bell.alarm->error().contains(bell.sound));
        QVERIFY(!QFile::exists(bell.played));

        // The next ring that works takes the complaint back.
        writeFile(bell.sound, "any file will do");
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QVERIFY(bell.alarm->error().isEmpty());
    }

    void reportsAPlayerThatIsMissingOrFails()
    {
        Bell bell(0, 1);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_VERIFY(bell.alarm->error().contains("player couldn't play"));

        Alarm missing(bell.rig.backend.get(), bell.rig.dir.filePath("no-such-player"));
        missing.ring();
        QTRY_VERIFY(missing.error().contains("no-such-player is missing"));
    }

    void focusSilencesNotificationsUntilItEnds()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        QCOMPARE(hush.said(), (QStringList{"isDnd", "setDnd on"}));
        QCOMPARE(hush.state(), QString("on"));
        QVERIFY(QFile::exists(hush.note));

        hush.rig.pass(25 * 60000);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.said(), (QStringList{"isDnd", "setDnd on", "setDnd off"}));
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(!QFile::exists(hush.note));

        // A break is not kept quiet.
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QCOMPARE(hush.said().size(), 3);
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void pausingFocusLetsNotificationsBackIn()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        hush.rig.backend->toggle();
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));

        // Space pressed twice in a row ends where it began, with focus paused.
        hush.rig.backend->toggle();
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QVERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
    }

    void aDoNotDisturbTheUserSetIsLeftAlone()
    {
        Hush hush("on");
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QVERIFY(!hush.quiet->holding());

        hush.rig.pass(25 * 60000);
        QVERIFY(hush.settle());
        QCOMPARE(hush.said(), QStringList{"isDnd"});
        QCOMPARE(hush.state(), QString("on"));
    }

    void theBreakNotificationWaitsForDoNotDisturbToLift()
    {
        Hush hush;
        QString dndWhenNotified;
        hush.rig.onNote = [&] { dndWhenNotified = hush.state(); };
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.rig.pass(25 * 60000);
        // Still on its way: the shell hasn't lifted Do Not Disturb yet.
        QVERIFY(hush.rig.notes.isEmpty());
        QTRY_COMPARE(hush.rig.notes, QStringList{"Time for a break"});
        QCOMPARE(dndWhenNotified, QString("off"));
    }

    void switchingQuietOffLiftsItAndIsRemembered()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.quiet->toggle();
        QVERIFY(!hush.quiet->enabled());
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));

        // Off, focus leaves the shell alone.
        const int calls = hush.said().size();
        hush.rig.backend->toggle();
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QCOMPARE(hush.said().size(), calls);

        hush.open();
        QVERIFY(!hush.quiet->enabled());

        // Back on in the middle of focus, it silences right away.
        hush.quiet->toggle();
        QTRY_VERIFY(hush.quiet->holding());
    }

    void closingPomoLiftsDoNotDisturb()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.quiet.reset();
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(!QFile::exists(hush.note));
    }

    void aShellThatWentAwayDoesNotHoldUpClosing()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        QFile::remove(hush.shell);
        QElapsedTimer closing;
        closing.start();
        hush.quiet.reset();
        QVERIFY2(closing.elapsed() < 1000, qPrintable(QString::number(closing.elapsed()) + " ms"));
        // Still on, with the note, for the next Pomo to lift.
        QVERIFY(QFile::exists(hush.note));
    }

    void aPomoThatWasKilledLiftsWhatItLeftOn()
    {
        // Killed in the middle of focus: Do Not Disturb is on, with the note.
        Hush hush("on", false);
        writeFile(hush.note, "");
        hush.open();
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.said(), QStringList{"setDnd off"});
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(!QFile::exists(hush.note));
    }

    void aPomoKilledInFocusKeepsItQuietWhenFocusIsStillRunning()
    {
        Hush hush("on", false);
        hush.rig.backend->toggle();
        writeFile(hush.note, "");
        hush.open();
        QVERIFY(hush.settle());
        QVERIFY(hush.quiet->holding());
        QVERIFY(hush.said().isEmpty());

        hush.rig.pass(25 * 60000);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
    }

    void reportsAShellThatDoesNotAnswer()
    {
        Hush hush;
        writeFile(hush.broken, "");
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't silence notifications"));
        QVERIFY(!hush.quiet->holding());

        // The notification still goes out, and the next focus that works
        // takes the complaint back.
        hush.rig.pass(25 * 60000);
        QTRY_COMPARE(hush.rig.notes, QStringList{"Time for a break"});
        QFile::remove(hush.broken);
        hush.rig.backend->skip();
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void reportsAMissingShell()
    {
        Hush hush("off", false);
        hush.shell = hush.rig.dir.filePath("no-such-shell");
        hush.open();
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't silence notifications"));
        QVERIFY(!hush.quiet->holding());

        hush.rig.pass(25 * 60000);
        QTRY_COMPARE(hush.rig.notes, QStringList{"Time for a break"});
    }

    void reportsADoNotDisturbItCouldNotLift()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.quiet->setRetries({100000});
        writeFile(hush.broken, "");
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't turn notifications back on"));
        QVERIFY(hush.quiet->holding());
        QVERIFY(QFile::exists(hush.note));

        // It tries again the next time focus stops.
        QFile::remove(hush.broken);
        hush.rig.backend->toggle();
        hush.rig.backend->toggle();
        QTRY_VERIFY(!hush.quiet->holding());
        QVERIFY(hush.quiet->error().isEmpty());
        QCOMPARE(hush.state(), QString("off"));
    }

    void aDoNotDisturbItCouldNotLiftIsTriedAgainByItself()
    {
        Hush hush;
        hush.quiet->setRetries({50, 100});
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        // The shell is away as focus ends, and for a while after.
        writeFile(hush.broken, "");
        hush.rig.pass(25 * 60000);
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't turn notifications back on"));
        QTest::qWait(400);
        QVERIFY(hush.quiet->holding());
        QCOMPARE(hush.state(), QString("on"));

        // Nothing touches the timer; the break is not left silenced.
        QFile::remove(hush.broken);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void switchingQuietOffLiftsWhatCouldNotBeLifted()
    {
        Hush hush;
        hush.quiet->setRetries({100000});
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        writeFile(hush.broken, "");
        hush.rig.backend->toggle();
        QTRY_VERIFY(!hush.quiet->error().isEmpty());

        // Still on, so still said, until D gets it lifted.
        hush.quiet->setEnabled(false);
        QVERIFY(hush.settle());
        QVERIFY(!hush.quiet->error().isEmpty());
        QFile::remove(hush.broken);
        hush.quiet->setEnabled(true);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void aShellThatSilencesButSaysItFailedIsStillLifted()
    {
        Hush hush("off", false);
        // It does what it is asked, then reports failure, as a shell that
        // answers too late does.
        hush.shell = script(hush.rig.dir.filePath("late-shell"),
            "echo \"$2${3:+ $3}\" >> '" + hush.calls.toUtf8() + "'\n"
            "case \"$2\" in\n"
            "  isDnd) cat '" + hush.dnd.toUtf8() + "' ;;\n"
            "  setDnd) echo \"$3\" > '" + hush.dnd.toUtf8() + "'; [ \"$3\" = on ] && exit 1; echo \"$3\" ;;\n"
            "esac\n");
        hush.open();
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't silence notifications"));
        QCOMPARE(hush.state(), QString("on"));
        // Kept on the books, with the note a killed Pomo would leave.
        QVERIFY(QFile::exists(hush.note));

        hush.rig.pass(25 * 60000);
        QTRY_COMPARE(hush.state(), QString("off"));
        QTRY_VERIFY(!QFile::exists(hush.note));
    }

    void hooksHearWhatTheTimerDoes()
    {
        Rig rig;
        const QString heard = rig.dir.filePath("heard");
        Hooks hooks(rig.backend.get(), script(rig.dir.filePath("hook"), "echo \"$@\" >> '" + heard.toUtf8() + "'\n"));
        auto said = [&] { return readFile(heard).split('\n', Qt::SkipEmptyParts); };

        rig.backend->toggle();
        QTRY_COMPARE(said(), (QStringList{"pomo start focus"}));
        rig.backend->toggle();
        QTRY_COMPARE(said().last(), QString("pomo pause focus"));
        rig.backend->toggle();
        // Each hook is a process of its own, and two started in one breath
        // may write in either order: the start is heard before the phase is
        // made to run out.
        QTRY_COMPARE(said().size(), 3);
        rig.pass(25 * 60000);
        // Running out is an end, not a pause.
        QTRY_COMPARE(said().last(), QString("pomo end focus"));
        QCOMPARE(said().size(), 4);

        rig.backend->toggle();
        QTRY_COMPARE(said().last(), QString("pomo start short_break"));
        // Nor is a skip: nothing is said of it.
        rig.backend->skip();
        QTest::qWait(200);
        QCOMPARE(said().size(), 5);

        // A task is one more word, the last.
        rig.backend->setTask("Lecture 3");
        rig.backend->toggle();
        QTRY_COMPARE(said().last(), QString("pomo start focus Lecture 3"));
    }

    void controlPublishesStateForTheBar()
    {
        Rig rig;
        QTemporaryDir runtime;
        QString path;
        {
            Control control(rig.backend.get(), runtime.path());
            path = control.statePath();
            auto read = [&] {
                QFile file(path);
                return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
            };
            QCOMPARE(read().value("phase").toString(), QString("focus"));
            QCOMPARE(read().value("running").toBool(), false);
            QCOMPARE(read().value("remaining").toInt(), 25 * 60);
            QCOMPARE(qint64(read().value("pid").toDouble()), QCoreApplication::applicationPid());

            QVERIFY(control.handle("toggle"));
            QCOMPARE(read().value("running").toBool(), true);
            QCOMPARE(qint64(read().value("endsAt").toDouble()), rig.now + 25 * 60000);

            QVERIFY(control.handle("skip"));
            QCOMPARE(read().value("phase").toString(), QString("short_break"));
            QVERIFY(!control.handle("rm -rf"));

            // The task, as `pomo task` sends it, and taken away again.
            QCOMPARE(read().value("task").toString(), QString());
            QVERIFY(control.handle("task Lecture 3: inverses"));
            QCOMPARE(read().value("task").toString(), QString("Lecture 3: inverses"));
            QVERIFY(control.handle("task"));
            QCOMPARE(read().value("task").toString(), QString());
            QVERIFY(!control.handle("tasks"));
        }
        QVERIFY(!QFile::exists(path));
    }

    void controlAnswersOverTheSocket()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        QVERIFY(control.listening());

        // send() blocks, so the server side needs the event loop running.
        QFuture<bool> sent = QtConcurrent::run([&] { return Control::send("toggle", runtime.path()); });
        QTRY_VERIFY(sent.isFinished());
        QVERIFY(sent.result());
        QVERIFY(rig.backend->running());
        QVERIFY(!Control::send("toggle", runtime.path() + "/nowhere"));

        // A command this Pomo doesn't know is told apart from no Pomo at all.
        QFuture<Control::Answer> asked = QtConcurrent::run([&] { return Control::ask("dance", runtime.path()); });
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Unknown);
        QCOMPARE(Control::ask("toggle", runtime.path() + "/nowhere"), Control::Nobody);
    }

    void startAndPauseLandOnceHoweverOftenTheyAreSent()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        QVERIFY(control.handle("start"));
        QVERIFY(control.handle("start"));
        QVERIFY(rig.backend->running());
        QVERIFY(control.handle("pause"));
        QVERIFY(control.handle("pause"));
        QVERIFY(!rig.backend->running());

        QVERIFY(control.handle("skip"));
        QVERIFY(control.handle("undo"));
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QVERIFY(control.handle("redo"));
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));

        rig.backend->skip();
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(control.handle("new"));
        QCOMPARE(rig.backend->completed(), 0);
        QVERIFY(control.handle("ping"));

        // Yesterday's timer: start brings up today's and starts that.
        rig.now += 24 * 3600000;
        rig.awake += 24 * 3600000;
        QVERIFY(control.handle("start"));
        QVERIFY(rig.backend->running());
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));

        QSignalSpy quit(&control, &Control::quitRequested);
        QVERIFY(control.handle("quit"));
        QTRY_COMPARE(quit.count(), 1);
    }

    void aSecondPomoLeavesTheFirstOnesFilesAlone()
    {
        Rig rig, other;
        QTemporaryDir runtime;
        Control first(rig.backend.get(), runtime.path());
        QVERIFY(first.owner());
        {
            // Started in the same moment, before the first could be asked.
            Control second(other.backend.get(), runtime.path());
            QVERIFY(!second.owner());
            QVERIFY(!second.listening());
            other.backend->toggle();
            QVERIFY(!readFile(first.statePath()).contains("\"running\":true"));
        }
        // The second is gone; the first still has its socket and its state.
        QVERIFY(QFile::exists(first.statePath()));
        QFuture<bool> sent = QtConcurrent::run([&] { return Control::send("toggle", runtime.path()); });
        QTRY_VERIFY(sent.isFinished());
        QVERIFY(sent.result());
        QVERIFY(rig.backend->running());
    }

    void controlPublishesItsVersion()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        const QJsonObject state = QJsonDocument::fromJson(readFile(control.statePath()).toUtf8()).object();
        QCOMPARE(state.value("version").toString(), QString(POMO_VERSION));
        QCOMPARE(state.value("outdated").toBool(true), false);
    }

    void controlTakesTheCardsCommands()
    {
        Rig rig;
        QTemporaryDir runtime;
        Alarm alarm(rig.backend.get(), "true");
        Quiet quiet(rig.backend.get(), "true");
        Control control(rig.backend.get(), runtime.path());

        QVERIFY(control.handle("longer"));
        QCOMPARE(rig.backend->total(), 26 * 60);
        QVERIFY(control.handle("shorter"));
        QCOMPARE(rig.backend->total(), 25 * 60);

        // A Pomo with no alarm to switch says so rather than pretending.
        QVERIFY(!control.handle("alarm off"));
        QVERIFY(!control.handle("quiet off"));
        control.attach(&alarm, &quiet);

        QVERIFY(control.handle("alarm off"));
        QVERIFY(!alarm.enabled());
        // Sent twice, it is still off, where a toggle would be back on.
        QVERIFY(control.handle("alarm off"));
        QVERIFY(!alarm.enabled());
        QVERIFY(!Alarm(rig.backend.get(), "true").enabled());
        QVERIFY(control.handle("alarm on"));
        QVERIFY(alarm.enabled());

        QVERIFY(control.handle("quiet off"));
        QVERIFY(!quiet.enabled());
        QVERIFY(control.handle("quiet off"));
        QVERIFY(!quiet.enabled());
        QVERIFY(control.handle("quiet on"));
        QVERIFY(quiet.enabled());

        QVERIFY(!control.handle("alarm"));
        QVERIFY(!control.handle("alarm maybe"));
        QVERIFY(!control.handle("quiet on please"));
    }

    void controlMarksTheCurrentTaskDone()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        const auto published = [&] {
            return QJsonDocument::fromJson(readFile(control.statePath()).toUtf8()).object().value("task").toString();
        };
        QVERIFY(control.handle("task Problem set 2"));
        QVERIFY(control.handle("task Lecture 3"));

        // `pomo task --done`: the current task is done, and with nothing
        // under way the state file names no task any more.
        QVERIFY(control.handle("task --done"));
        QCOMPARE(openTasks(rig.dir), QStringList{"Problem set 2"});
        QCOMPARE(rig.backend->task(), QString());
        QCOMPARE(published(), QString());

        // With no current task it marks nothing, and it is not a task's
        // name either.
        QVERIFY(control.handle("task --done"));
        QCOMPARE(openTasks(rig.dir), QStringList{"Problem set 2"});
        QCOMPARE(rig.backend->task(), QString());

        // `pomo undo` takes the mark back: the task is open and the current
        // task again, which puts it first.
        QVERIFY(control.handle("undo"));
        QCOMPARE(openTasks(rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(published(), QString("Lecture 3"));

        // Marked while focus runs, the task is the state file's until the
        // phase is over.
        rig.backend->toggle();
        rig.pass(60000);
        QVERIFY(control.handle("task --done"));
        QCOMPARE(openTasks(rig.dir), QStringList{"Problem set 2"});
        QCOMPARE(published(), QString("Lecture 3"));
        rig.pass(24 * 60000);
        QCOMPARE(published(), QString());
    }

    void controlPublishesTheSwitchesAndWhatWentWrong()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        auto read = [&] {
            QFile file(control.statePath());
            return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
        };
        // Nothing is said of switches this Pomo doesn't have.
        QVERIFY(!read().contains("alarm"));
        QVERIFY(!read().contains("quiet"));
        QCOMPARE(read().value("trouble").toString(), QString());

        Alarm alarm(rig.backend.get(), rig.dir.filePath("no-such-player"));
        Quiet quiet(rig.backend.get(), "true");
        control.attach(&alarm, &quiet);
        QCOMPARE(read().value("alarm").toBool(), true);
        QCOMPARE(read().value("quiet").toBool(), true);
        QCOMPARE(read().value("silenced").toBool(), false);

        control.handle("toggle");
        QTRY_COMPARE(read().value("silenced").toBool(), true);
        control.handle("quiet off");
        QCOMPARE(read().value("quiet").toBool(), false);
        QTRY_COMPARE(read().value("silenced").toBool(), false);

        // What the window says went wrong, the bar is told as well.
        alarm.ring();
        QTRY_VERIFY(read().value("trouble").toString().contains("no-such-player is missing"));
        control.handle("alarm off");
        QCOMPARE(read().value("alarm").toBool(), false);
        QCOMPARE(read().value("trouble").toString(), QString());
    }

    void theBarReadsTheStatePomoPublishes()
    {
        Rig rig;
        QTemporaryDir runtime;
        Alarm alarm(rig.backend.get(), "true");
        Quiet quiet(rig.backend.get(), "true");
        Control control(rig.backend.get(), runtime.path());
        control.attach(&alarm, &quiet);
        control.handle("alarm off");
        control.handle("toggle");
        rig.pass(10 * 60000);

        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        const QByteArray published = readFile(control.statePath()).toUtf8();
        const QJsonObject timer = model.parse(published).object();
        QCOMPARE(timer.value("phase").toString(), QString("focus"));
        QCOMPARE(timer.value("running").toBool(), true);
        QCOMPARE(timer.value("total").toInt(), 25 * 60);
        QCOMPARE(timer.value("cyclePosition").toInt(), 1);
        QCOMPARE(timer.value("cycleLength").toInt(), 4);
        QCOMPARE(qint64(timer.value("pid").toDouble()), QCoreApplication::applicationPid());
        QCOMPARE(timer.value("alarm").toBool(true), false);
        QCOMPARE(timer.value("quiet").toBool(false), true);

        // Pomo wrote the file ten minutes ago; the bar counts on from the end
        // time, so it needs no file a second.
        QCOMPARE(model.call("remaining", published, double(rig.now)).toInt(), 15 * 60);
        QCOMPARE(model.call("remaining", published, double(rig.now + 60500)).toInt(), 14 * 60);
        QCOMPARE(model.call("remaining", published, double(rig.now + 3600000)).toInt(), 0);
        QCOMPARE(model.call("progress", published, double(rig.now)).toDouble(), 0.4);
        QCOMPARE(model.call("progress", published, double(rig.now + 3600000)).toDouble(), 1.0);

        // Paused, the time left is the one Pomo wrote, whatever the clock says.
        control.handle("toggle");
        const QByteArray paused = readFile(control.statePath()).toUtf8();
        QCOMPARE(model.call("remaining", paused, double(rig.now + 3600000)).toInt(), 15 * 60);
        QCOMPARE(model.call("progress", paused, double(rig.now + 3600000)).toDouble(), 0.4);
    }

    void theBarLightsUpForAPhaseThatWaits()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        auto published = [&] { return readFile(control.statePath()).toUtf8(); };

        QCOMPARE(model.call("waited", published(), double(rig.now)).toInt(), 0);
        control.handle("toggle");
        QCOMPARE(model.call("waited", published(), double(rig.now + 60000)).toInt(), 0);
        rig.pass(25 * 60000);
        // Waiting from the moment the phase ran out, and counting.
        QCOMPARE(model.call("waited", published(), double(rig.now)).toInt(), 1);
        QCOMPARE(model.call("waited", published(), double(rig.now + 192500)).toInt(), 192);
        control.handle("toggle");
        QCOMPARE(model.call("waited", published(), double(rig.now + 192500)).toInt(), 0);

        // The seconds turn when the window's do: 400 ms into a second of a
        // running phase, the next one is 400 ms away.
        QCOMPARE(model.call("untilNextSecond", published(), double(rig.now + 600)).toInt(), 410);
        // The clock set back shows no more time than the phase has.
        QCOMPARE(model.call("remaining", published(), double(rig.now - 3600000)).toInt(), 5 * 60);
    }

    void theCardShowsTheCurrentTask()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        // What the card puts under the time, of the state Pomo has published.
        auto task = [&] { return model.parse(readFile(control.statePath()).toUtf8()).object().value("task"); };

        // No current task: an empty name, and the card leaves the line out.
        QCOMPARE(task().toString("none given"), QString());

        // Named, changed and cleared: each is in the state the card reads next.
        QVERIFY(control.handle("task Lecture 3: inverses"));
        QCOMPARE(task().toString(), QString("Lecture 3: inverses"));
        QVERIFY(control.handle("task Problem set 2"));
        QCOMPARE(task().toString(), QString("Problem set 2"));
        QVERIFY(control.handle("task"));
        QCOMPARE(task().toString("none given"), QString());
    }

    void theBarSaysWhenPomoAndItsWidgetDoNotBelongTogether()
    {
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        QVariant version;
        QMetaObject::invokeMethod(model.object.get(), "version", Q_RETURN_ARG(QVariant, version));
        QCOMPARE(version.toString(), QString(POMO_VERSION));

        auto staleness = [&](const QJsonObject &state) {
            return model.call("staleness", QString::fromUtf8(QJsonDocument(state).toJson())).toString();
        };
        QCOMPARE(staleness({{"version", POMO_VERSION}, {"outdated", false}}), QString());
        // Upgraded under a Pomo that is still open, or one from before it said.
        QCOMPARE(staleness({{"version", POMO_VERSION}, {"outdated", true}}), QString("outdated"));
        QCOMPARE(staleness({{"phase", "focus"}}), QString("outdated"));
        QCOMPARE(staleness({{"version", "<b>9</b>"}}), QString("outdated"));
        QCOMPARE(staleness({{"version", "99.0.0"}}), QString("mismatch"));
    }

    void theBarKeepsOnlyWhatItKnowsFromTheStateFile()
    {
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));

        // Not a timer at all.
        for (const QByteArray &junk : {QByteArray(""), QByteArray("{"), QByteArray("null"), QByteArray("42"),
                                       QByteArray("[1, 2]"), QByteArray("\"<img src=x>\"")})
            QVERIFY2(model.parse(junk).isNull(), junk.constData());

        // Markup, and numbers far out of range, where the timer should be.
        const QJsonObject sent{
            {"phase", "<img src=\"https://example.invalid/tracker\">"},
            {"running", "<b>yes</b>"},
            {"endsAt", "<i>soon</i>"},
            {"remaining", 1e12},
            {"total", -5},
            {"cyclePosition", "<b>3</b>"},
            {"cycleLength", 1000},
            {"pid", "$(reboot)"},
            {"alarm", "<u>on</u>"},
            {"quiet", 1},
            {"silenced", "true"},
            {"extra", "<script>alert(1)</script>"},
        };
        const QJsonObject odd = model.parse(QJsonDocument(sent).toJson()).object();
        QCOMPARE(odd.value("phase").toString(), QString("focus"));
        QCOMPARE(odd.value("running").toBool(true), false);
        QCOMPARE(odd.value("endsAt").toDouble(-1), 0.0);
        QCOMPARE(odd.value("remaining").toInt(), 86400);
        QCOMPARE(odd.value("total").toInt(-1), 0);
        QCOMPARE(odd.value("cyclePosition").toInt(), 1);
        QCOMPARE(odd.value("cycleLength").toInt(), 99);
        QCOMPARE(odd.value("pid").toInt(-1), 0);
        QVERIFY(odd.value("alarm").isNull());
        QVERIFY(odd.value("quiet").isNull());
        QVERIFY(!odd.contains("silenced"));
        QVERIFY(!odd.contains("extra"));
        // Every text that is kept is one of the widget's own words.
        for (auto it = odd.begin(); it != odd.end(); ++it)
            QVERIFY2(!it.value().toVariant().toString().contains('<'), qPrintable(it.key()));

        // Two texts are free, and kept as they came for the card to draw as
        // plain text. What went wrong is never more than a few lines.
        const QString markup = "<img src=\"https://example.invalid/tracker\"> is missing.";
        QJsonObject state{{"trouble", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("trouble").toString(), markup);
        state["trouble"] = QString(5000, QChar('x'));
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("trouble").toString().size(), 300);
        state["trouble"] = QJsonObject{{"text", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("trouble").toString(), QString());

        // The current task's name is never longer than Pomo lets a name be.
        state = QJsonObject{{"task", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("task").toString(), markup);
        state["task"] = QString(5000, QChar('x'));
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("task").toString().size(), 120);
        state["task"] = QJsonObject{{"name", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("task").toString("left out"), QString());
    }

    void theBarDrawsEveryTextAsPlainText()
    {
        // A Text left at its default would take markup in what it shows for
        // rich text and load whatever that markup names.
        const QStringList files = widgetFiles(".qml");
        QVERIFY(files.contains(":/widget/BarWidget.qml"));
        QVERIFY(files.contains(":/widget/Card.qml"));
        static const QRegularExpression text(R"((^|[^A-Za-z.])Text\s*\{)");
        for (const QString &file : files) {
            const QString source = readFile(file);
            QVERIFY2(!source.isEmpty(), qPrintable(file));
            int texts = 0;
            auto found = text.globalMatch(source);
            while (found.hasNext()) {
                found.next();
                ++texts;
            }
            QVERIFY2(texts == source.count("textFormat: Text.PlainText"), qPrintable(file));
        }
        QVERIFY(readFile(":/widget/Card.qml").count("textFormat: Text.PlainText") > 0);
    }

    void theCardFindsItsKeysOnAnyLayout()
    {
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        auto key = [&](const QString &typed, int scanCode) { return model.call("key", typed, scanCode).toString(); };

        QCOMPARE(key("s", 39), QString("s"));
        QCOMPARE(key("S", 39), QString("s"));
        QCOMPARE(key("+", 21), QString("+"));
        QCOMPARE(key("-", 20), QString("-"));
        // Dvorak types o where QWERTY has s; the letter typed is the one meant.
        QCOMPARE(key("o", 39), QString("o"));

        // Russian and Greek type no Latin letters, so the key's place decides.
        QCOMPARE(key(QString::fromUtf8("ы"), 39), QString("s"));
        QCOMPARE(key(QString::fromUtf8("К"), 27), QString("r"));
        QCOMPARE(key(QString::fromUtf8("щ"), 32), QString("o"));
        QCOMPARE(key(QString::fromUtf8("в"), 40), QString("d"));
        QCOMPARE(key(QString::fromUtf8("ь"), 58), QString("m"));
        QCOMPARE(key(QString::fromUtf8("σ"), 39), QString("s"));
        QCOMPARE(key(QString::fromUtf8("й"), 24), QString());

        // A German sharp s sits where QWERTY has its minus, and means neither.
        QCOMPARE(key(QString::fromUtf8("ß"), 20), QString());
        QCOMPARE(key("", 39), QString());
        QCOMPARE(key(" ", 65), QString());
        QCOMPARE(key("ab", 39), QString());
    }

    void theBarsCatalogsMatchItsStrings()
    {
        auto catalog = [](const QString &file) {
            return QJsonDocument::fromJson(readFile(file).toUtf8()).object();
        };
        auto placeholders = [](const QString &text) {
            static const QRegularExpression placeholder("%\\d");
            QStringList found;
            auto it = placeholder.globalMatch(text);
            while (it.hasNext())
                found << it.next().captured();
            found.sort();
            return found;
        };

        // English lists exactly the strings the widget asks for.
        QSet<QString> used;
        static const QRegularExpression key("\"((?:phase|tooltip|card)\\.[A-Za-z]+)\"");
        for (const QString &file : widgetFiles(".qml")) {
            auto it = key.globalMatch(readFile(file));
            while (it.hasNext())
                used << it.next().captured(1);
        }
        const QJsonObject english = catalog(":/widget/i18n/en.json");
        const QStringList keys = english.keys();
        QVERIFY(keys.size() > 10);
        QCOMPARE(QSet<QString>(keys.begin(), keys.end()), used);

        // And every other language translates each of them, placeholders and all.
        const QStringList catalogs = widgetFiles(".json").filter("/i18n/");
        QVERIFY(catalogs.size() >= 6);
        for (const QString &file : catalogs) {
            const QJsonObject strings = catalog(file);
            QVERIFY2(strings.keys() == keys, qPrintable(file));
            for (const QString &name : keys) {
                const QString where = file + " " + name;
                QVERIFY2(strings.value(name).isString() && !strings.value(name).toString().isEmpty(), qPrintable(where));
                QVERIFY2(placeholders(strings.value(name).toString()) == placeholders(english.value(name).toString()), qPrintable(where));
            }
        }
    }

    void theVersionIsTheSameEverywhere()
    {
        // CMakeLists.txt holds it; the bar widget and the recipe repeat it.
        const QString version = POMO_VERSION;
        QVERIFY(QRegularExpression("^\\d+\\.\\d+\\.\\d+$").match(version).hasMatch());
        const QJsonObject manifest = QJsonDocument::fromJson(readFile(":/widget/manifest.json").toUtf8()).object();
        QCOMPARE(manifest.value("version").toString(), version);
        const QString recipe = readFile(QFINDTESTDATA("../pkgbuild/PKGBUILD"));
        QVERIFY(recipe.contains("\npkgver=" + version + "\n"));
    }

    void reportsAMissingNotifier()
    {
        Rig rig;
        rig.notifierWorks = false;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(!rig.backend->error().isEmpty());
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QCOMPARE(theme.background(), QColor("#0e0e10"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        // Quoted or bare, under an older name, with a comment after it.
        write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                 "theme_type = \"dark\"\n"
                                                 "accent = \"#112233\"\n"
                                                 "bg = #fafafa # paper\n"
                                                 "foreground = '#202020'\n");

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QVERIFY(theme.light());

        // A theme that doesn't say is told apart by its background.
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#0c0b0c\"\n");
        QTRY_COMPARE(theme.background(), QColor("#0c0b0c"));
        QVERIFY(!theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads()
    {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString calls = hypr.filePath("calls"), response = hypr.filePath("response.json");
        const QString command = script(hypr.filePath("hyprctl"),
            "echo >> '" + calls.toUtf8() + "'\ncat '" + response.toUtf8() + "'\n");
        auto asked = [&] { return readFile(calls).count('\n'); };
        write(response, "{\"int\":4}");
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(asked(), 2);
        QTRY_COMPARE(theme.radius(), 4);

        // Nothing polls: a new value is not seen until Hyprland says so.
        write(response, "{\"int\":10}");
        QTest::qWait(300);
        QCOMPARE(asked(), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(asked(), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(asked(), 3);
    }

    void themeReachesHyprlandOnceItListens()
    {
        QTemporaryDir dir, hypr;
        const QString response = hypr.filePath("response.json");
        const QString command = script(hypr.filePath("hyprctl"), "cat '" + response.toUtf8() + "'\n");
        write(response, "{\"int\":4}");
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        write(response, "{\"int\":8}");
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick()
    {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        write(dir.path() + "/da.json", R"({"Save": "Gem"})");
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        write(dir.path() + "/omarchy/language", "da\n");
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                           "%n files": {"one": "%n file", "other": "%n files"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void theWindowSaysWhenNotificationsAreSilenced()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));

        // From the task list a new Pomo opens on, to the timer.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Notifications silenced"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Press ? for shortcuts"));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theWindowDrivesTheTimerFromTheKeyboard()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Plus);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_R);
        QVERIFY(!w.rig.backend->running());

        // Focus was running a moment ago, so the shell may still be lifting.
        QTRY_COMPARE(w.status(), QString("Press ? for shortcuts"));
        QTest::keyClick(w.window, Qt::Key_M);
        QVERIFY(!w.alarm.enabled());
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_M);
        QVERIFY(w.alarm.enabled());
        QCOMPARE(w.status(), QString("Alarm on"));

        QTest::keyClick(w.window, Qt::Key_D);
        QVERIFY(!w.quiet.enabled());
        QCOMPARE(w.status(), QString("Focus leaves notifications on"));
        QTest::keyClick(w.window, Qt::Key_D);
        QVERIFY(w.quiet.enabled());
        QCOMPARE(w.status(), QString("Focus silences notifications"));

        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void closingTheWindowKeepsARunningTimerGoing()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QSignalSpy quit(&w.engine, &QQmlEngine::quit);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QCOMPARE(quit.count(), 0);
        QVERIFY(w.rig.backend->running());

        // Paused, closing the window is quitting; Ctrl+Q quits either way.
        // The phase is a minute in by then, so the window comes back on the
        // timer each time.
        w.rig.pass(60000);
        w.window->show();
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_COMPARE(quit.count(), 1);
        w.window->show();
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Q, Qt::ControlModifier);
        QTRY_COMPARE(quit.count(), 2);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theWindowSaysWhenAPhaseIsWaiting()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.alarm.setEnabled(false);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(w.status(), QString("Time's up. Press Space to start. · Alarm off"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Alarm off"));
    }

    void redoTakesBackAnUndoFromTheKeyboard()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aHeldKeyActsOnce()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Essay outline", "Lecture 3", "Problem set 2", "Read chapter 4", ""})
                rig.backend->setTask(name);
        });
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        auto hold = [&](Qt::Key key, const QString &text) {
            QTest::keyPress(w.window, key);
            for (int i = 0; i < 5; ++i) {
                QKeyEvent repeat(QEvent::KeyPress, key, Qt::NoModifier, text, true);
                QCoreApplication::sendEvent(w.window, &repeat);
            }
            QTest::keyRelease(w.window, key);
        };
        // X held marks the task under the cursor done, and not the ones
        // that come under the cursor after it.
        hold(Qt::Key_X, "x");
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        // Delete held takes one task off the task list, the same way.
        hold(Qt::Key_Delete, "");
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Read chapter 4"}));
        // A held opens the line for a name, and is not the name's first
        // letters. Once it is let go, the key is a letter like any other.
        hold(Qt::Key_A, "a");
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        w.type("aa");
        QCOMPARE(w.typed(), QString("aa"));
        // Esc held gives the name up, and does not leave the task list
        // after that.
        hold(Qt::Key_Escape, "");
        QVERIFY(!w.line());
        QCOMPARE(w.view(), QString("tasks"));
        // E held opens the line with the task's name, and adds nothing to it.
        hold(Qt::Key_E, "e");
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString("Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        // T held shows the timer once, and not the task list again.
        hold(Qt::Key_T, "t");
        QCOMPARE(w.view(), QString("timer"));
        hold(Qt::Key_Space, " ");
        QVERIFY(w.rig.backend->running());
        hold(Qt::Key_S, "s");
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        hold(Qt::Key_M, "m");
        QVERIFY(!w.alarm.enabled());
        // A minute more or less is the one thing worth holding a key for.
        hold(Qt::Key_Plus, "+");
        QCOMPARE(w.rig.backend->total(), 11 * 60);
    }

    void closingTheShortcutsWithAClickLeavesTheTimerAlone()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QPoint middle(w.window->width() / 2, w.window->height() / 3);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, middle);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QVERIFY(!w.rig.backend->running());

        // With the shortcuts away, a click on the ring starts the timer.
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, middle);
        QTRY_VERIFY(w.rig.backend->running());
    }

    void theFlatButtonsTakeTheThemesCorners()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *reset = item(w.window->contentItem(), "reset");
        QVERIFY(reset);
        QCOMPARE(reset->property("background").value<QQuickItem *>()->property("radius").toInt(), w.theme.radius());
    }

    void theButtonsStayInsideANarrowWindow()
    {
        // German's are the widest: at the smallest window they don't fit in
        // one row, so the main button takes its own.
        Window w;
        write(w.rig.dir.filePath("language"), "de\n");
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QQuickItem *reset = item(w.window->contentItem(), "reset");
        QQuickItem *skip = item(w.window->contentItem(), "skip");
        QQuickItem *start = item(w.window->contentItem(), "main");
        QQuickItem *done = item(w.window->contentItem(), "done");
        QVERIFY(reset && skip && start && done);
        QTRY_VERIFY(done->isVisible());
        QTRY_COMPARE(skip->property("text").toString(), QString("Überspringen"));
        QTRY_COMPARE(reset->mapToScene(QPointF()).y(), start->mapToScene(QPointF()).y() + (start->height() - reset->height()) / 2);

        w.window->resize(360, 480);
        QTRY_VERIFY(reset->mapToScene(QPointF()).y() > start->mapToScene(QPointF()).y() + start->height() - 1);
        for (QQuickItem *button : {reset, skip, start}) {
            QVERIFY(button->mapToScene(QPointF()).x() >= 0);
            QVERIFY(button->mapToScene(QPointF(button->width(), 0)).x() <= 360);
        }

        // The lines under the time go before a small ring crosses them out.
        w.window->resize(360, 300);
        QTRY_VERIFY(!done->isVisible());
    }

    void theTimersKeysActOnlyWhileItsViewIsUp()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));

        // A focus phase paused five minutes in, a minute longer than it
        // began, with a minute more to take back and another to bring back.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(w.rig.backend->remaining(), 21 * 60);
        QTRY_COMPARE(w.status(), QString("Press ? for shortcuts"));

        // While the task list is up the timer is out of sight, and not one of
        // its keys acts on it.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->remaining(), 21 * 60);
        QTest::keyClick(w.window, Qt::Key_R, Qt::ShiftModifier);
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));
        for (Qt::Key key : {Qt::Key_Plus, Qt::Key_Equal, Qt::Key_Up, Qt::Key_Minus, Qt::Key_Down}) {
            QTest::keyClick(w.window, key);
            QCOMPARE(w.rig.backend->total(), 26 * 60);
        }

        // The window's own keys act whichever view is up, and undo and redo
        // are among them: what they take back is not only the timer's.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));

        // Up again, the timer is back, and every one of those keys acts.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 27 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        const QList<QPair<Qt::Key, int>> lengths{
            {Qt::Key_Plus, 27}, {Qt::Key_Equal, 28}, {Qt::Key_Up, 29}, {Qt::Key_Minus, 28}, {Qt::Key_Down, 27}};
        for (const auto &[key, minutes] : lengths) {
            QTest::keyClick(w.window, key);
            QCOMPARE(w.rig.backend->total(), minutes * 60);
        }
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->remaining(), 27 * 60);
        QTest::keyClick(w.window, Qt::Key_R, Qt::ShiftModifier);
        QCOMPARE(w.status(), QString("New cycle"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void everyShortcutCanBeReadInTheSmallestWindow()
    {
        // German's descriptions are the longest, and wrap in a narrow window.
        Window w;
        write(w.rig.dir.filePath("language"), "de\n");
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.status(), QString("? zeigt die Tastenkürzel"));
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QQuickItem *shortcuts = item(w.window->contentItem(), "shortcuts");
        QVERIFY(shortcuts);
        QTRY_COMPARE(w.window->height(), 480);
        QTRY_VERIFY(shortcuts->height() > 0 && shortcuts->mapToScene(QPointF()).y() >= 0
                    && shortcuts->mapToScene(QPointF(0, shortcuts->height())).y() <= 480);

        // The window is too small for all of them, so the first are in sight
        // and the rest are further down.
        const QList<QQuickItem *> keys = items(shortcuts, "key");
        QVERIFY(keys.size() >= 13);
        QTRY_VERIFY(inSight(keys.first(), shortcuts));
        QVERIFY(!inSight(keys.last(), shortcuts));

        // The arrows go through them, down to the last and back to the first.
        for (int press = 0; press < 60 && !inSight(keys.last(), shortcuts); ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QVERIFY(inSight(keys.last(), shortcuts));
        QVERIFY(!inSight(keys.first(), shortcuts));
        for (int press = 0; press < 60 && !inSight(keys.first(), shortcuts); ++press)
            QTest::keyClick(w.window, Qt::Key_Up);
        QVERIFY(inSight(keys.first(), shortcuts));
        // They were the shortcuts' meanwhile, and not the timer's.
        QCOMPARE(w.rig.backend->total(), 25 * 60);

        // Shown again, the shortcuts start from the top.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_VERIFY(inSight(keys.first(), shortcuts));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void pomoOpensOnTheTaskListWhenNothingIsUnderWay()
    {
        // A focus phase that hasn't begun: what there is to do comes first.
        {
            Window w;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QCOMPARE(w.view(), QString("tasks"));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
        // Anything under way is not to be taken out of sight: a phase that is
        // running, one paused partway, a break that waits to be started, and
        // a break that was skipped to.
        const QList<std::function<void(Rig &)>> underWay{
            [](Rig &rig) { rig.backend->toggle(); },
            [](Rig &rig) { rig.backend->toggle(); rig.pass(5 * 60000); rig.backend->toggle(); },
            [](Rig &rig) { rig.backend->toggle(); rig.pass(25 * 60000); },
            [](Rig &rig) { rig.backend->skip(); },
        };
        for (const auto &timer : underWay) {
            Window w(timer);
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QCOMPARE(w.view(), QString("timer"));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void tGoesBetweenTheTaskListAndTheTimer()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));

        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));

        // Esc leaves the task list for the timer, and is no way back.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Over the task list, Esc closes the shortcuts first.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Looking at the task list cost nothing.
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListShowsTheOpenTasksAndMarksTheCurrentOne()
    {
        // Three tasks named with `pomo task`, and the second picked again:
        // it is the current task, which is marked and comes first.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3: Multiplication and inverses", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3: Multiplication and inverses", "Read chapter 4"}));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QVERIFY(!item(w.window->contentItem(), "empty")->isVisible());

        // A task named from a terminal while the task list is up is in it at
        // once, and is the current task from then on.
        const QStringList three{"Lecture 3: Multiplication and inverses", "Problem set 2", "Read chapter 4"};
        QVERIFY(w.control.handle("task Write the report"));
        QTRY_COMPARE(w.names(), QStringList{"Write the report"} + three);
        QCOMPARE(w.names("current"), QStringList{"Write the report"});

        // With no current task, no row is marked, and the tasks are in the
        // order they were added.
        QVERIFY(w.control.handle("task"));
        QTRY_COMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), three + QStringList{"Write the report"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anEmptyTaskListSaysHowToAddTheFirstTask()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *empty = item(w.window->contentItem(), "empty");
        QVERIFY(empty && empty->isVisible());
        QCOMPARE(empty->property("text").toString(), QString("No tasks yet. Press A to add one."));
        QCOMPARE(w.names(), QStringList());

        // There is nothing to pick, so Enter leaves the task list where it is.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("tasks"));

        // In another language the line is in that language.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(empty->property("text").toString(), QString("Noch keine Aufgaben. Drück A, um eine hinzuzufügen."));

        // A does as it says, and the line goes with the first task.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Lecture 3");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY(!empty->isVisible());

        // It is back when the last task has left the task list.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList());
        QVERIFY(empty->isVisible());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorStartsOnTheCurrentTaskAndMovesWithTheKeys()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // The current task is the first row, and the others follow in the
        // order they were added.
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});

        // Down and up with the arrows, and no further than the last row and
        // the first.
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        // And with J and K.
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_K);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Under the shortcuts the cursor stays where it is.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_K);
        QTest::keyClick(w.window, Qt::Key_K);
        QTest::keyClick(w.window, Qt::Key_Question);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Moving the cursor picks nothing and starts nothing.
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QVERIFY(!w.rig.backend->running());

        // The task list is left and shown again: the cursor is back on the
        // current task, and with no current task on the first row.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.control.handle("task"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLongTaskListIsShownWithTheCursorInSight()
    {
        // Thirty tasks, more than the window has rows for, and the third is
        // the current task.
        Window w([](Rig &rig) {
            for (int task = 1; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
            rig.backend->setTask("Task 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        // Whether the row of the task with this name is in sight.
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return inSight(row, list);
            return false;
        };

        // The current task's row is the first and the cursor is on it, so
        // the list is shown from the top.
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 3"});
        QTRY_VERIFY(sees("Task 3"));
        QVERIFY(sees("Task 1"));
        QVERIFY(!sees("Task 30"));

        // Left further down, where the keys took the cursor, and shown
        // again, it is back at the top with the cursor.
        for (int press = 0; press < 24; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 25"});
        QTRY_VERIFY(sees("Task 25"));
        QVERIFY(!sees("Task 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(sees("Task 3"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 3"});

        // So it is after the list was rolled away from the cursor, as the
        // wheel does, and left like that.
        list->setProperty("contentY", list->property("contentHeight").toReal() - list->height());
        QTRY_VERIFY(sees("Task 30"));
        QVERIFY(!sees("Task 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(sees("Task 3"));

        // And a window made smaller has fewer rows, the cursor's among them.
        for (int press = 0; press < 10; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 11"});
        QTRY_VERIFY(sees("Task 11"));
        w.window->resize(360, 480);
        QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);
        QTRY_VERIFY(sees("Task 11"));
        QVERIFY(!sees("Task 3"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void enterPicksTheTaskUnderTheCursorAndShowsTheTimer()
    {
        // Three tasks and no current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", ""})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(item(w.window->contentItem(), "task")->property("text").toString(), QString("Problem set 2"));
        // Time only ever runs after Space.
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);

        // A focus session finished from here is added to the task.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});

        // Back in the task list it is the marked row, the first, with the
        // cursor on it, and the Enter of the number pad picks as well.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QCOMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Enter);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        // The break that waits was not started by it.
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(!w.rig.backend->running());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aClickOnATaskPicksIt()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names().size(), 3);
        QQuickItem *third = w.rows().at(2);
        const QPoint onTheThird = third->mapToScene(QPointF(third->width() / 2, third->height() / 2)).toPoint();

        // The click that closes the shortcuts is not a click on the row
        // under them.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, onTheThird);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));

        // With the shortcuts away, it does what Enter does on that row.
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, onTheThird);
        QTRY_COMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRowSaysWhatItsTaskHasTaken()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // No focus session has finished yet, so no row has anything to say.
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.taken(), (QStringList{"", ""}));

        // One runs out with the task list in sight: the current task's row
        // says so at once.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(w.taken(), (QStringList{"1 session · 25 min", ""}));

        // A longer one after the break: the sessions are counted and their
        // minutes added up, the hours apart.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        for (int minute = 0; minute < 15; ++minute)
            QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        w.rig.pass(40 * 60000);
        QTRY_COMPARE(w.taken(), (QStringList{"2 sessions · 1 h 5 min", ""}));

        // A session that was skipped is added to no task, and neither is one
        // that finished with no current task.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        w.rig.pass(40 * 60000);
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 3: 2"}));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.taken(), (QStringList{"2 sessions · 1 h 5 min", ""}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListPutsWorkInProgressFirst()
    {
        // Five tasks, added in this order; then sessions finished for the
        // third, twice for the first, for the fourth and for the third
        // again; and the second, not started yet, is the current task.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Write the report", "Buy a notebook"})
                rig.backend->setTask(name);
            finish(rig, "Read chapter 4");
            finish(rig, "Lecture 3", 2);
            finish(rig, "Write the report");
            finish(rig, "Read chapter 4");
            rig.backend->setTask("Problem set 2");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The current task comes first; then the tasks that were worked on,
        // the one whose latest session is the latest first; then the one
        // that wasn't.
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Read chapter 4", "Write the report", "Lecture 3", "Buy a notebook"}));
        QCOMPARE(w.taken(), (QStringList{"", "2 sessions · 50 min", "1 session · 25 min", "2 sessions · 50 min", ""}));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        // It is the order `pomo tasks` prints them in.
        QCOMPARE(openTasks(w.rig.dir), w.names());

        // A task named from a terminal is the current task, so it is first.
        // The one that was goes back among those not started, which are in
        // the order they were added.
        QVERIFY(w.control.handle("task Email the registrar"));
        QTRY_COMPARE(w.names(), (QStringList{"Email the registrar", "Read chapter 4", "Write the report", "Lecture 3",
                                             "Problem set 2", "Buy a notebook"}));
        // With no current task the newest of them is the last.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Write the report", "Lecture 3", "Problem set 2",
                                             "Buy a notebook", "Email the registrar"}));
        QCOMPARE(w.names("current"), QStringList());

        // A task picked from further down is first when the task list is
        // shown again, and a session that finishes for it is in its row.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names().first(), QString("Lecture 3"));
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(w.taken().first(), QString("3 sessions · 1 h 15 min"));

        // No longer the current task, it stays first: its session is the
        // latest there is.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4", "Write the report", "Problem set 2",
                                         "Buy a notebook", "Email the registrar"}));
        QCOMPARE(w.taken(), (QStringList{"3 sessions · 1 h 15 min", "2 sessions · 50 min", "1 session · 25 min", "", "", ""}));
        QCOMPARE(openTasks(w.rig.dir), w.names());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskWorkedOnLastComesFirstWhateverTheClockSaid()
    {
        // A session for one task, and then one for another after the clock
        // was set back two hours, as a traveller's is: the history has the
        // later session at the earlier time.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3");
            rig.now -= 2 * 3600000;
            finish(rig, "Problem set 2");
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList history = readFile(w.rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 2);
        QVERIFY(history[1].section('\t', 0, 0) < history[0].section('\t', 0, 0));

        // The latest session is the one that finished last.
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskNamedBeforeTheTaskListKeepsTheSessionsItHadThen()
    {
        // What a Pomo from before the task list left behind: a timer whose
        // task is a name, and a history whose sessions have a name and no
        // id. Two are of that task, one each of two names that are in no
        // timer any more, and one is of no task.
        Rig old;
        const QString timer = old.backend->stateFile(), history = old.backend->historyFile();
        old.backend.reset();
        write(timer, QString("{\"phase\":0,\"running\":false,\"endsAt\":0,\"remainingMs\":1500000,\"totalMs\":1500000,"
                             "\"completed\":0,\"savedAt\":%1,\"task\":\"Lecture 3\"}").arg(old.now).toUtf8());
        const QByteArray before = "2026-03-08T10:00:00\t25\tLecture 3\n"
                                  "2026-03-08T11:00:00\t50\tLecture 3\n"
                                  "2026-03-09T10:00:00\t25\tProblem set 1\n"
                                  "2026-03-09T11:00:00\t25\tOld essay\n"
                                  "2026-03-09T12:00:00\t25\n";
        write(history, before);

        // The Pomo that has a task list takes the task in, and its row says
        // what the task took before there was a list.
        Window w({}, &old);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList{"Lecture 3"});
        QCOMPARE(w.taken(), QStringList{"2 sessions · 1 h 15 min"});
        // The stats have one line for it. A name that no task was ever
        // added under is counted under the name alone, as it always was,
        // and puts no task on the list.
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 3: 2", "Old essay: 1", "Problem set 1: 1"}));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});

        // A task added under a name the old history has takes those
        // sessions too, and the order has it as a task that was worked on:
        // before one that was added earlier and has no session, and, with
        // no current task, before the one whose latest session is older.
        const auto add = [&](const QString &name) {
            QTest::keyClick(w.window, Qt::Key_A);
            if (!QTest::qWaitFor([&] { return w.line() && w.line()->hasActiveFocus(); }))
                return;
            w.type(name);
            QTest::keyClick(w.window, Qt::Key_Return);
        };
        add("Reading");
        add("Problem set 1");
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 1", "Reading"}));
        QCOMPARE(w.taken(), (QStringList{"2 sessions · 1 h 15 min", "1 session · 25 min", ""}));
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 1", "Lecture 3", "Reading"}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 3: 2", "Old essay: 1", "Problem set 1: 1"}));

        // The sessions follow their task through a rename, as the ones with
        // an id do, and a session finished now is added to them.
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 1"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("4");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 1", "Lecture 4", "Reading"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "2 sessions · 1 h 15 min", ""}));
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 4", "Problem set 1", "Reading"}));
        QCOMPARE(w.taken(), (QStringList{"3 sessions · 1 h 40 min", "1 session · 25 min", ""}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 4: 3", "Old essay: 1", "Problem set 1: 1"}));

        // Where a name was given to a second task, once the first was done,
        // the old sessions are those of the first, the one added earliest.
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 4"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 4", "Reading"}));
        add("Problem set 1");
        const QStringList rows{"Lecture 4", "Reading", "Problem set 1"};
        const QStringList taken{"3 sessions · 1 h 40 min", "", ""};
        QTRY_COMPARE(w.names(), rows);
        QCOMPARE(w.taken(), taken);
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 4: 3", "Old essay: 1", "Problem set 1: 1"}));

        // The history itself is as the old Pomo wrote it, with the one new
        // line after it, and the Pomo that is opened next reads it the same.
        QVERIFY(readFile(w.rig.backend->historyFile()).startsWith(QString::fromUtf8(before)));
        QCOMPARE(readFile(w.rig.backend->historyFile()).count('\n'), 6);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        Window next({}, &w.rig);
        QVERIFY(next.window);
        QVERIFY(QTest::qWaitForWindowExposed(next.window));
        QTRY_COMPARE(next.names(), rows);
        QCOMPARE(next.taken(), taken);
        QVERIFY2(next.warnings.isEmpty(), qPrintable(next.warnings.join('\n')));
    }

    void theCursorStaysOnItsTaskWhenTheOrderChanges()
    {
        // Three tasks: the first two were worked on, in that order, and the
        // third is the current task.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
            finish(rig, "Lecture 3");
            finish(rig, "Problem set 2");
            rig.backend->setTask("Read chapter 4");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2", "Lecture 3"}));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // Cleared, the current task goes from the first row to the last,
        // and the cursor goes with it.
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // The cursor on the row above, and a task picked from a terminal:
        // the rows change places under the cursor, which is still on its
        // task, and the keys go on from there.
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY(w.control.handle("task Read chapter 4"));
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2", "Lecture 3"}));
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        // So it is when a task that wasn't there is named, and takes the
        // first row.
        QVERIFY(w.control.handle("task Write the report"));
        QTRY_COMPARE(w.names(), (QStringList{"Write the report", "Problem set 2", "Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        // Enter picks the task the cursor is on, not the one that has its
        // old row.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorIsKeptInSightWhenItsTaskGoesFarDownTheList()
    {
        // Thirty tasks, more than the window has rows for, none started, and
        // the newest is the current task: the first row.
        Window w([](Rig &rig) {
            for (int task = 1; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return inSight(row, list);
            return false;
        };
        QTRY_COMPARE(w.names().mid(0, 3), (QStringList{"Task 30", "Task 1", "Task 2"}));
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        QTRY_VERIFY(sees("Task 30"));

        // Cleared, it is the last row, out of sight from the top of the
        // list. The list goes down to it.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_VERIFY(sees("Task 30"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        QVERIFY(sees("Task 29"));
        QVERIFY(!sees("Task 1"));

        // Picked again from a terminal, it is back at the top, and so is
        // the list.
        QVERIFY(w.control.handle("task Task 30"));
        QTRY_VERIFY(sees("Task 30") && sees("Task 1"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        QCOMPARE(w.names().mid(0, 3), (QStringList{"Task 30", "Task 1", "Task 2"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSmallWindowLeavesATasksNameItsRoom()
    {
        // A name as long as a name gets, with twelve sessions of 25 minutes.
        const QString longest = QString("Write the chapter on the history of timekeeping ").repeated(3).left(120);
        Window w([&](Rig &rig) { finish(rig, longest, 12); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto name = [&] { return item(w.rows().first(), "name"); };
        const auto sessions = [&] { return item(w.rows().first(), "sessions"); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };

        // At its usual size the window spells out what the task has taken,
        // after the name, which is cut short to leave it the room.
        QTRY_COMPARE(w.taken(), QStringList{"12 sessions · 5 h"});
        QTRY_VERIFY(name()->property("truncated").toBool());
        QVERIFY(!sessions()->property("truncated").toBool());
        QVERIFY(right(name()) <= left(sessions()) && right(sessions()) <= 460);

        // In the smallest window the count goes without its word, in German
        // as well, and the larger part of the row is still the name's.
        for (const char *language : {"en", "de"}) {
            write(w.rig.dir.filePath("language"), QByteArray(language) + "\n");
            QTRY_COMPARE(w.translator.language(), QString(language));
            w.window->resize(460, 600);
            QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 460.0 - 28);
            QTRY_COMPARE(w.taken(), QStringList{language == QByteArray("de") ? "12 Einheiten · 5 Std." : "12 sessions · 5 h"});
            w.window->resize(360, 480);
            QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);
            QTRY_COMPARE(w.taken(), QStringList{language == QByteArray("de") ? "12 · 5 Std." : "12 · 5 h"});
            QTRY_VERIFY(name()->property("truncated").toBool());
            QCOMPARE(name()->property("lineCount").toInt(), 1);
            QVERIFY(!sessions()->property("truncated").toBool());
            QVERIFY(left(name()) >= 0 && right(name()) <= left(sessions()) && right(sessions()) <= 360);
            QVERIFY(name()->width() > 2 * sessions()->width());
        }

        // Read from the right, the numbers are on the left of the name.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(w.rows().size() == 1 && right(sessions()) <= left(name()));
        QCOMPARE(w.taken(), QStringList{"۱۲ · ۵ h"});
        QVERIFY(left(sessions()) >= 0 && right(name()) <= 360);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatATaskHasTakenIsWrittenInTheLanguage()
    {
        // One session of 25 minutes, two of 30 and five of 30.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
            rig.backend->adjust(5);
            finish(rig, "Read chapter 4", 5);
            finish(rig, "Problem set 2", 2);
            rig.backend->adjust(-5);
            finish(rig, "Lecture 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "2 sessions · 1 h", "5 sessions · 2 h 30 min"}));

        // In German, with its word for one and for more than one.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.taken(), (QStringList{"1 Einheit · 25 Min.", "2 Einheiten · 1 Std.", "5 Einheiten · 2 Std. 30 Min."}));
        // Russian has a third word, for two to four.
        write(w.rig.dir.filePath("language"), "ru\n");
        QTRY_COMPARE(w.taken(), (QStringList{"1 сессия · 25 мин", "2 сессии · 1 ч", "5 сессий · 2 ч 30 мин"}));
        // And Persian, which Pomo has no words for, has digits of its own,
        // as the timer's are written.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(w.taken(), (QStringList{"۱ session · ۲۵ min", "۲ sessions · ۱ h", "۵ sessions · ۲ h ۳۰ min"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void nClearsTheCurrentTaskInEitherView()
    {
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("Problem set 2");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("current"), QStringList{"Problem set 2"});

        // In the task list: no row is marked any more, both tasks are still
        // there, and the bottom line says what happened.
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("No task"));
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.view(), QString("tasks"));

        // In the timer's view, with the task picked again, which the bottom
        // line no longer denies.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("No task"));
        QVERIFY(!task->isVisible());
        QCOMPARE(w.view(), QString("timer"));

        // A focus session that finishes now is added to no task.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"(no task): 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void xMarksTheTaskUnderTheCursorDone()
    {
        // Three tasks and no current task. The second row's has a finished
        // focus session, and the first row's a later one, which is what has
        // them in these rows.
        Window w([](Rig &rig) {
            finish(rig, "Problem set 2");
            finish(rig, "Lecture 3");
            rig.backend->setTask("Read chapter 4");
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));

        // X on the second row: the task leaves the task list at once, the
        // cursor is on the task that came after it, and the bottom line says
        // what was done.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.view(), QString("tasks"));
        // `pomo tasks` lists it no longer, and the stats still have what it
        // took.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1"}));

        // Under the shortcuts the task list's keys are off, X too.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_Question);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));

        // On the last row, the cursor goes up to the row that is the last
        // one now.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // After the only row there is nothing left to do, and nothing for X
        // to mark.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList());
        QVERIFY(item(w.window->contentItem(), "empty")->isVisible());
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theBottomLineNamesALongTaskInOneLine()
    {
        // A name as long as a name gets, in the smallest window.
        const QString longest = QString("Write the chapter on the history of timekeeping ").repeated(3).left(120);
        Window w([&](Rig &rig) { rig.backend->setTask(longest); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.window->resize(360, 480);
        QQuickItem *status = item(w.window->contentItem(), "status");
        QVERIFY(status);
        QTRY_COMPARE(status->width(), 360.0 - 2 * 28);
        const qreal oneLine = status->height();

        // What was done is said with the task's name, cut short where the
        // line ends: the views above it keep their room.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), "Done: " + longest);
        QTRY_VERIFY(status->property("truncated").toBool());
        QCOMPARE(status->property("lineCount").toInt(), 1);
        QCOMPARE(status->height(), oneLine);
        // A name is shown as it was typed, whatever is in it.
        QCOMPARE(status->property("textFormat").toInt(), int(Qt::PlainText));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void xInTheTimersViewMarksTheCurrentTaskDone()
    {
        // Two tasks, the second the current one, and nothing under way.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("Problem set 2");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));

        // The current task is done, and with no focus phase under way it is
        // the current task no longer. The timer's view stays up.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(!w.rig.backend->running());

        // With no current task there is nothing for X to mark.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});

        // The focus session that follows is added to no task, and the task
        // list shows what is left to do, none of it current.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"(no task): 1"});
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskMarkedDoneInAFocusPhaseStaysCurrentUntilThePhaseIsOver()
    {
        // Four tasks, the last the current one, and a focus phase that has
        // run for ten minutes.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Read chapter 4", "Essay outline", "Problem set 2"})
                rig.backend->setTask(name);
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());

        // Marked done while the phase runs, it has left the task list and is
        // still what the session under way is for.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4", "Essay outline"}));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));

        // The phase runs out: the session is added to the task, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());

        // A phase paused partway is under way as well, and a skip is the
        // other way for it to be over. A skipped session is added nowhere.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Essay outline"}));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});

        // A break is not a focus phase: a task marked done while one runs
        // stops being the current task at once.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(60000);
        QVERIFY(w.rig.backend->running());
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Essay outline"});

        // A focus phase that is restarted is over as well: the one that
        // waits in its place has not begun, and is for no task.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Essay outline"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.rig.backend->task(), QString("Essay outline"));
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskPickedAfterTheCurrentOneWasMarkedDoneGetsTheSession()
    {
        // Two tasks, the second the current one, ten minutes into focus.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("Problem set 2");
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // The task list has not been up yet. It loses a row all the same,
        // without a row it was still making getting in the way.
        QTest::failOnWarning(QRegularExpression("DelegateModel"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // The task list no longer has the done task, so no row is marked as
        // the current one, and the cursor starts on the first.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Picking another task makes it the current one, as always, and the
        // session under way is added to it whole.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY(w.rig.backend->running());
        w.rig.pass(15 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        // It is open, and so it stays the current task after the phase.
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZTakesADoneMarkBack()
    {
        // Three tasks and nothing under way. The second one added is the
        // current task, which the task list has first.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList all{"Problem set 2", "Lecture 3", "Read chapter 4"};
        QTRY_COMPARE(w.names(), all);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z in the task list: the task is open again, back in the row
        // it had, and the current task again, and the bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.status(), QString("Open again: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // Ctrl+Shift+Z marks it done once more, and Ctrl+Z takes that back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // A task that was not the current one comes back as that. The cursor
        // is on one: the task that came under it when the current task left
        // the list, which it has stayed on since.
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});

        // In the timer's view, five minutes into focus: the mark is taken
        // back from a task that the phase had kept as its own, so nothing
        // changes above the bottom line, which is where it is said.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Open again: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(w.view(), QString("timer"));
        // It is open, so the session is its own and it stays the current
        // task when the phase is over.
        w.rig.pass(20 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZTakesBackTheTimersAndTheTaskListsActionsInTheirOrder()
    {
        // Two tasks, the first the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };

        // Four actions, the timer's and the task list's in turn: a minute
        // more, the second task done, the focus phase skipped, the current
        // task done.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.rig.backend->total(), 5 * 60);
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z takes them back one at a time, the last one first,
        // whichever view is up.
        undo();
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        undo();
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        undo();
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        // There is nothing before the first.
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QTRY_COMPARE(w.names("current"), QStringList{"Lecture 3"});

        // Ctrl+Shift+Z puts them back in the order they happened.
        redo();
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        redo();
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        redo();
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        redo();
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.rig.backend->task(), QString());
        redo();
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));

        // `pomo undo` and the card in the bar take back the same things.
        QVERIFY(w.control.handle("undo"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QVERIFY(w.control.handle("undo"));
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QVERIFY(w.control.handle("redo"));
        QVERIFY(w.control.handle("redo"));
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aPhaseThatEndsForgetsTheTimersActionsAndKeepsTheTaskLists()
    {
        // Two tasks, the first the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // A minute more, and ten minutes into the phase the current task is
        // marked done. The phase keeps it, and runs out.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        w.rig.pass(16 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->completed(), 1);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Problem set 2"});

        // The mark can still be taken back: the task is open again, and the
        // current task as it was. The session it got stays its own.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});

        // The minute from before the phase ended is settled with it, and so
        // is the session: there is nothing more to take back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->completed(), 1);
        QCOMPARE(w.rig.backend->lengthMinutes(Backend::Focus), 26);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));

        // What was taken back before a phase ended is kept the same way:
        // the mark can be put back after it, the skip of the break cannot.
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aFocusPhaseThatIsBroughtBackIsForItsDoneTaskAgain()
    {
        // Three tasks, the first the current one, ten minutes into focus.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Lecture 3"})
                rig.backend->setTask(name);
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The task is marked done and kept by the phase, and then a slip of
        // the finger skips the phase, which lets the task go.
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z brings the phase back, and with it what it was for: the
        // task is as done as it was, and the session is added to it.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(w.rig.backend->remaining(), 15 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Read chapter 4"}));
        w.rig.pass(15 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        QCOMPARE(w.rig.backend->task(), QString());

        // A restart taken back does the same.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->remaining(), 20 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // Put back, the restart lets the task go again. A task picked after
        // that is the current one, and stays it when the phase comes back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->remaining(), 20 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aOpensALineAndEnterAddsTheTaskTypedIntoIt()
    {
        // Two tasks, the first the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY(!w.line());

        // A opens a line with nothing in it, and what is typed goes there.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        w.type("Read chapter 4");
        QCOMPARE(w.typed(), QString("Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));

        // Enter adds it as a task: the line is gone, the task is in the task
        // list with the cursor on it, and the bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.status(), QString("Added: Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        // Adding is not picking: the task list stays up, and the current
        // task is the one it was.
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(w.names("current"), QStringList{"Lecture 3"});

        // The keys are the task list's again: Enter picks the new task.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void escGivesUpTheLineAndAnEmptyNameAddsNothing()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        // The bottom line as it is while nothing has been said.
        const QString quiet("Press ? for shortcuts");

        // Esc gives up what was typed. It is the line's key meanwhile, and
        // not the task list's: the timer is not shown by it.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Not this one");
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.line());
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), quiet);

        // The line opens empty each time: what was given up is gone. Enter
        // on it adds nothing, and neither does a name that is only spaces.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("   ");
        QTest::keyClick(w.window, Qt::Key_Enter);
        QVERIFY(!w.line());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), quiet);
        QCOMPARE(w.view(), QString("tasks"));

        // With the line gone, Esc is the task list's again.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aClickOnATaskGivesUpTheNameBeingTyped()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QQuickItem *second = w.rows().at(1);
        const QPoint onTheSecond = second->mapToScene(QPointF(second->width() / 2, second->height() / 2)).toPoint();

        // A click on a row picks its task and shows the timer, with a name
        // half typed as without one. The name is given up by it.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Read chap");
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, onTheSecond);
        QTRY_COMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));

        // The keys are the window's again, in the timer's view and back in
        // the task list, where no line is left.
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(!w.line());
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void addingANameAnOpenTaskHasGoesToThatTask()
    {
        // Three tasks. The one added last is the current task, so the task
        // list has it first, with the cursor on it: the rows are not in the
        // order the tasks were added in.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList three{"Read chapter 4", "Lecture 3", "Problem set 2"};
        QTRY_COMPARE(w.names(), three);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // The name of the one added first, typed with spaces to spare: no
        // second task of that name is made, the cursor goes to the one there
        // is, in the row the task list has it in, and the bottom line says
        // why.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("  Lecture   3 ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.names(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        QCOMPARE(w.status(), QString("Already in the task list: Lecture 3"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));

        // A task that was marked done is open no longer: its name is free,
        // and adding it makes a new task, whose sessions are its own.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Lecture 3");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2", "Lecture 3"}));
        QCOMPARE(w.status(), QString("Added: Lecture 3"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskAddedOrFoundIsInSightInALongTaskList()
    {
        // Thirty tasks, more than the window has rows for, the first of
        // them the current one, with the cursor on it at the top.
        Window w([](Rig &rig) {
            for (int task = 1; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
            rig.backend->setTask("Task 1");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return inSight(row, list);
            return false;
        };
        QTRY_VERIFY(sees("Task 1"));
        QVERIFY(!sees("Task 30"));

        // The line takes its room from the list, and the cursor's row stays
        // in sight over it.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QVERIFY(sees("Task 1"));
        QVERIFY(w.line()->mapToScene(QPointF(0, w.line()->height())).y() <= w.window->height());

        // A task that is added is the last row, far out of sight. The list
        // goes down to it, and the cursor is on it.
        w.type("Task 31");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_VERIFY(sees("Task 31"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 31"});
        QVERIFY(!sees("Task 1"));

        // The line opened again leaves that last row in sight as well.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTRY_VERIFY(sees("Task 31"));

        // A name that a task out of sight has: the list goes to that task.
        w.type("Task 2");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_VERIFY(sees("Task 2"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 2"});
        QCOMPARE(w.status(), QString("Already in the task list: Task 2"));
        QVERIFY(!sees("Task 31"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTypedNameIsTidiedAsPomoTaskTidiesIt()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // Spaces before, after and in a row are not part of a name.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("  Write   the report ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), QStringList{"Write the report"});
        QCOMPARE(w.status(), QString("Added: Write the report"));
        // `pomo task` with the same spaces names that very task.
        QVERIFY(w.control.handle("task   Write   the report "));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Write the report"});
        QCOMPARE(w.rig.backend->task(), QString("Write the report"));

        // What is pasted may have tabs and more than one line in it. A name
        // is one line, without tabs.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QKeyEvent pasted(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString("Read\tchapter 4\n and 5"));
        QCoreApplication::sendEvent(w.window, &pasted);
        QCOMPARE(w.typed(), QString("Read\tchapter 4\n and 5"));
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Write the report", "Read chapter 4 and 5"}));

        // And it is no longer than 120 characters, however long it was typed.
        const QString typed = QString("Write the chapter on the history of timekeeping ").repeated(3);
        QCOMPARE(typed.size(), 144);
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type(typed);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names().size(), 3);
        QCOMPARE(w.names().last().size(), 120);
        QVERIFY(typed.startsWith(w.names().last()));
        QCOMPARE(openTasks(w.rig.dir).last(), w.names().last());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatIsTypedIntoTheLineIsTextAndNotAShortcut()
    {
        // Three tasks, the first row the current one, and the third just
        // marked done: something for Ctrl+Z to take back. The cursor is on
        // the second, the last row now.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        const QSignalSpy quit(&w.engine, &QQmlEngine::quit);

        // Every key that is a shortcut somewhere in the window, typed into
        // the line: each is a letter of the name and nothing else.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        const QString keys("q s r R x t n m d j k a e ? + = -");
        w.type(keys);
        QCOMPARE(w.typed(), keys);
        QVERIFY(w.window->isVisible());
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(!w.window->property("helpVisible").toBool());
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY(w.alarm.enabled());
        QVERIFY(w.quiet.enabled());
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));

        // The keys that are no letters leave the window alone as well: the
        // arrows move no cursor, F1 shows no shortcuts, and Ctrl+Z takes
        // back what was typed last, not what was done to the task list.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_F1);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));
        QVERIFY(w.typed() != keys);
        QVERIFY(w.line() && w.line()->hasActiveFocus());

        // With the name given up, all of those keys are the window's again.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.line());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_F1);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_F1);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());

        // Ctrl+Q is no letter of a name, and quits Pomo while one is typed
        // as at any other time.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(quit.count(), 0);
        QTest::keyClick(w.window, Qt::Key_Q, Qt::ControlModifier);
        QCOMPARE(quit.count(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void eRenamesTheTaskUnderTheCursorAndItsSessionsStayWithIt()
    {
        // Two tasks. One has a typo in its name, a finished focus session,
        // and is the current task.
        Window w([](Rig &rig) {
            rig.backend->setTask("Problem set 2");
            finish(rig, "Lectur 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lectur 3"});
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lectur 3: 1"});

        // E opens the line with the name in it, to be put right there.
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString("Lectur 3"));
        QTest::keyClick(w.window, Qt::Key_Backspace);
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("e 3");
        QCOMPARE(w.typed(), QString("Lecture 3"));
        // Nothing has changed before Enter.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lectur 3", "Problem set 2"}));

        // Enter renames the task: the row has the new name, with the cursor
        // still on it, and the bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Renamed: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.view(), QString("tasks"));

        // It is the task it was: its session is one line of the stats, under
        // the new name, and it is the current task still, by that name
        // wherever the name is given out.
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        QCOMPARE(w.names("current"), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(QJsonDocument::fromJson(readFile(w.control.statePath()).toUtf8()).object().value("task").toString(),
                 QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Lecture 3"));

        // The session after it goes on the same line.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 2"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskIsRenamedOnlyToANameOfItsOwn()
    {
        // Three tasks and no current one, the cursor on the first.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", ""})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList three{"Lecture 3", "Problem set 2", "Read chapter 4"};
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        const QString quiet("Press ? for shortcuts");
        // E, then the whole name typed over with another.
        const auto rename = [&](const QString &name) {
            QTest::keyClick(w.window, Qt::Key_E);
            QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
            QTest::keyClick(w.window, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(w.window, Qt::Key_Backspace);
            QCOMPARE(w.typed(), QString());
            w.type(name);
        };

        // Esc gives the new name up, and the task keeps the one it has.
        rename("Lecture 4");
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.line());
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.names(), three);
        // So it does with nothing typed in its place, and with only spaces.
        rename("");
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        rename("   ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.names(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        // And Enter on the name as it was renames nothing either: there is
        // nothing said, and nothing for Ctrl+Z to take back.
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.status(), quiet);
        QVERIFY(!w.rig.backend->canUndo());

        // A name another open task has stays that task's alone: the cursor
        // goes there, and the bottom line says why.
        rename("Read  chapter 4 ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QCOMPARE(w.names(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.status(), QString("Already in the task list: Read chapter 4"));
        QVERIFY(!w.rig.backend->canUndo());

        // A new name is tidied like any name.
        rename("  Read   chapter 5 ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 5"}));
        QCOMPARE(w.status(), QString("Renamed: Read chapter 5"));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 5"});

        // With no task under the cursor there is nothing for E to rename.
        for (int task = 0; task < 3; ++task)
            QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList());
        QTest::keyClick(w.window, Qt::Key_E);
        QVERIFY(!w.line());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZTakesARenameBack()
    {
        // Two tasks, the one with the typo the current one, with a finished
        // session and the break after it behind it.
        Window w([](Rig &rig) {
            rig.backend->setTask("Problem set 2");
            rig.backend->setTask("Lectur 3");
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->toggle();
            rig.pass(5 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lectur 3"});
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };

        // Three actions: the task renamed, a minute more on the timer, and
        // the other task marked done.
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Backspace);
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("e 3");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});

        // Ctrl+Z takes them back in their order, the rename last: the task
        // has the name it had, in the task list, as the current task and in
        // the stats, and the bottom line says so.
        undo();
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        undo();
        QTRY_COMPARE(w.names(), (QStringList{"Lectur 3", "Problem set 2"}));
        QCOMPARE(w.status(), QString("Renamed back: Lectur 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lectur 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->task(), QString("Lectur 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lectur 3: 1"});
        undo();
        QCOMPARE(w.names(), (QStringList{"Lectur 3", "Problem set 2"}));

        // Ctrl+Shift+Z renames it again, and the rest after it.
        redo();
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.status(), QString("Renamed: Lecture 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        redo();
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        redo();
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});

        // A phase that ends by itself leaves a rename to be taken back.
        undo();
        undo();
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 2"});
        undo();
        QCOMPARE(w.status(), QString("Renamed back: Lectur 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lectur 3: 2"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void deleteTakesTheTaskUnderTheCursorOffTheTaskList()
    {
        // Three tasks, a finished focus session of the second and one of
        // the first after it, and no current task.
        Window w([](Rig &rig) {
            finish(rig, "Problem set 2");
            finish(rig, "Lecture 3");
            rig.backend->setTask("Read chapter 4");
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));

        // Delete on the second row: the task is off the task list, the
        // cursor is on the task that came after it, and the bottom line
        // says what was done, which is not marking it done.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.view(), QString("tasks"));
        // `pomo tasks` lists it no longer, and the stats still have what it
        // took, under its name.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1"}));

        // Under the shortcuts the task list's keys are off, Delete too.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTest::keyClick(w.window, Qt::Key_Question);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));

        // Its name is free again: a task added by that name is a new one,
        // and the sessions of the removed one are not its own.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Problem set 2");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4", "Problem set 2"}));
        QCOMPARE(w.status(), QString("Added: Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1", "Problem set 2: 1"}));

        // On the last row, the cursor goes up to the row that is the last
        // one now. After the only row the task list is empty, and there is
        // nothing for Delete to take off it.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), QStringList());
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QVERIFY(item(w.window->contentItem(), "empty")->isVisible());
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1", "Problem set 2: 1"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRemovedTaskThatIsTheCurrentOneIsTreatedAsADoneOneIs()
    {
        // Three tasks, the last the current one, and a focus phase that has
        // run for ten minutes.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});

        // Removed while the phase runs, it is off the task list and still
        // what the session under way is for.
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));

        // The phase runs out: the session is added to the task, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());

        // With no focus phase under way, here a break that waits, a current
        // task that is removed stops being the current task at once.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Removed: Lecture 3"));
        QCOMPARE(w.rig.backend->task(), QString());
        QTRY_COMPARE(w.names(), QStringList{"Read chapter 4"});

        // A focus phase paused partway is under way as well, and a skip is
        // the other way for it to be over. A skipped session is added
        // nowhere.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZBringsARemovedTaskBack()
    {
        // Three tasks, the second the current one and so the first row, and
        // nothing under way.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList all{"Problem set 2", "Lecture 3", "Read chapter 4"};
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };
        QTRY_COMPARE(w.names(), all);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z: the task is back in the task list, and the current task
        // again, which is the row it had, and the bottom line says so. The
        // cursor stays on the task it was on meanwhile.
        undo();
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.status(), QString("Back in the task list: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Ctrl+Shift+Z removes it once more, and Ctrl+Z brings it back.
        redo();
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QCOMPARE(w.rig.backend->task(), QString());
        undo();
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // A task picked since the removal keeps its place as the current
        // one when the removed task comes back.
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        undo();
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));

        // Everything Ctrl+Z takes back is in one order. Four actions here,
        // the task list's and the timer's: the second row's task renamed, a
        // minute more, the third's removed, the first's marked done.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type(": inverses");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3: inverses"});
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3: inverses"});
        QCOMPARE(w.rig.backend->total(), 26 * 60);

        // They come back the last one first, each said in the bottom line.
        undo();
        QCOMPARE(w.status(), QString("Open again: Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses"}));
        undo();
        QCOMPARE(w.status(), QString("Back in the task list: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        undo();
        QCOMPARE(w.status(), QString("Renamed back: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3", "Problem set 2"}));

        // And are put back in the order they happened in.
        redo();
        QCOMPARE(w.status(), QString("Renamed: Lecture 3: inverses"));
        redo();
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        redo();
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        redo();
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3: inverses"});
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3: inverses"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZLeavesNoTwoOpenTasksOfOneName()
    {
        // Four tasks, none of them the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Essay", "Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Essay", "Lecture 3", "Problem set 2", "Read chapter 4"}));
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };
        const auto add = [&](const QString &name) {
            QTest::keyClick(w.window, Qt::Key_A);
            if (!QTest::qWaitFor([&] { return w.line() && w.line()->hasActiveFocus(); }))
                return;
            w.type(name);
            QTest::keyClick(w.window, Qt::Key_Return);
        };

        // The first two are marked done, the third is removed, and the
        // fourth renamed: four steps for Ctrl+Z, and the names of the last
        // three are given to new tasks after that.
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("5");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), QStringList{"Read chapter 5"});
        add("Read chapter 4");
        add("Problem set 2");
        add("Lecture 3");
        const QStringList four{"Read chapter 5", "Read chapter 4", "Problem set 2", "Lecture 3"};
        QTRY_COMPARE(w.names(), four);
        QCOMPARE(w.status(), QString("Added: Lecture 3"));

        // Ctrl+Z would give the renamed task the name it had, which another
        // open task has by now. It does not: the bottom line says why, and
        // the task list is as it was.
        undo();
        QCOMPARE(w.status(), QString("Already in the task list: Read chapter 4"));
        QCOMPARE(w.names(), four);
        // That step is forgotten, so the next Ctrl+Z is for the one before
        // it, the removal, and the one after that for the second done mark.
        // Neither brings back a task whose name another open task has.
        undo();
        QCOMPARE(w.status(), QString("Already in the task list: Problem set 2"));
        undo();
        QCOMPARE(w.status(), QString("Already in the task list: Lecture 3"));
        QCOMPARE(w.names(), four);
        QCOMPARE(openTasks(w.rig.dir), four);
        // The first done mark is of a name nobody else has, and is taken
        // back as ever. Nothing that was refused is there to put back.
        undo();
        QCOMPARE(w.status(), QString("Open again: Essay"));
        const QStringList five{"Essay", "Read chapter 5", "Read chapter 4", "Problem set 2", "Lecture 3"};
        QTRY_COMPARE(w.names(), five);
        redo();
        QCOMPARE(w.status(), QString("Done: Essay"));
        QTRY_COMPARE(w.names(), four);
        redo();
        QCOMPARE(w.status(), QString("Done: Essay"));
        undo();
        QTRY_COMPARE(w.names(), five);

        // Ctrl+Shift+Z is held to the same: a rename that was taken back is
        // not made again once another open task has the name.
        for (int row = 0; row < 4; ++row)
            QTest::keyClick(w.window, Qt::Key_Up);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Essay"});
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type(" 1");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.status(), QString("Renamed: Essay 1"));
        undo();
        QCOMPARE(w.status(), QString("Renamed back: Essay"));
        add("Essay 1");
        const QStringList six = five + QStringList{"Essay 1"};
        QTRY_COMPARE(w.names(), six);
        redo();
        QCOMPARE(w.status(), QString("Already in the task list: Essay 1"));
        QCOMPARE(w.names(), six);
        QCOMPARE(openTasks(w.rig.dir), six);
        // And that step is forgotten as well.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        redo();
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(w.names(), six);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListFollowsTheThemeTheLayoutAndTheLanguage()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("current"), QStringList{"Lecture 3"});
        // The row's parts as they are now: a list that turns around makes
        // its rows anew.
        const auto mark = [&] { return item(w.rows().first(), "current"); };
        const auto name = [&] { return item(w.rows().first(), "name"); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };

        // The current task's mark and name are in the theme's accent, and
        // in another theme's as soon as there is one.
        QCOMPARE(mark()->property("color").value<QColor>(), QColor("#FFD60A"));
        QCOMPARE(name()->property("color").value<QColor>(), QColor("#FFD60A"));
        QVERIFY(QDir(w.rig.dir.path()).mkpath("theme"));
        write(w.rig.dir.filePath("theme/colors.toml"), "accent = \"#112233\"\nbackground = \"#fafafa\"\nforeground = \"#202020\"\n");
        QTRY_COMPARE(mark()->property("color").value<QColor>(), QColor("#112233"));
        QCOMPARE(name()->property("color").value<QColor>(), QColor("#112233"));

        // Left to right the mark comes before the name, which starts beside
        // it. Persian is read from the right, and there the mark is on the
        // right, and the name starts from there, whatever it is written in.
        const auto startsFrom = [&] { return name()->property("effectiveHorizontalAlignment").toInt(); };
        QVERIFY(left(mark()) >= 0 && right(mark()) <= left(name()));
        QCOMPARE(startsFrom(), int(Qt::AlignLeft));
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(w.rows().size() == 1 && left(mark()) >= right(name()));
        QVERIFY(left(name()) >= 0 && right(mark()) <= w.window->width());
        QCOMPARE(startsFrom(), int(Qt::AlignRight));

        // And what the view says is in the language.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.status(), QString("? zeigt die Tastenkürzel"));
        QTRY_VERIFY(w.rows().size() == 1 && right(mark()) <= left(name()));
        QCOMPARE(startsFrom(), int(Qt::AlignLeft));
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.status(), QString("Keine Aufgabe"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theShortcutsListTheKeysOfBothViews()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const auto keys = [&] {
            QStringList keys;
            for (QQuickItem *key : items(item(w.window->contentItem(), "shortcuts"), "key"))
                keys << key->property("text").toString();
            return keys;
        };

        // Over the task list, the task list's keys come first.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_COMPARE(keys().mid(0, 8), (QStringList{"↑ ↓ / K J", "Enter", "Esc", "X", "A", "E", "Delete", "F5"}));
        for (const char *key : {"Space", "S", "T", "N", "M", "?", "Q", "Ctrl+Q"})
            QVERIFY2(keys().contains(key), key);
        // X is a key of each view: of the task under the cursor in the one,
        // of the current task in the other.
        QCOMPARE(keys().count("X"), 2);
        // Undo and redo are keys of neither: they come with the window's.
        QCOMPARE(keys().mid(keys().indexOf("T"), 4), (QStringList{"T", "N", "Ctrl+Z", "Ctrl+Shift+Z"}));

        // Over the timer, the timer's do.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_COMPARE(keys().first(), QString("Space"));
        for (const char *key : {"↑ ↓ / K J", "Enter", "Esc", "T", "N"})
            QVERIFY2(keys().contains(key), key);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListStaysReadableInTheSmallestWindow()
    {
        // Thirty tasks, more than the window has rows for, the first with a
        // name as long as a name gets.
        const QString longest = QString("Write the chapter on the history of timekeeping ").repeated(3).left(120);
        Window w([&](Rig &rig) {
            rig.backend->setTask(longest);
            for (int task = 2; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.window->resize(360, 480);
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);

        // The long name is cut short in its one line, inside the window.
        QTRY_COMPARE(w.names("cursor"), QStringList{longest});
        QQuickItem *name = item(w.rows().first(), "name");
        QTRY_VERIFY(name->property("truncated").toBool());
        QCOMPARE(name->property("lineCount").toInt(), 1);
        QVERIFY(name->mapToScene(QPointF()).x() >= 0);
        QVERIFY(name->mapToScene(QPointF(name->width(), 0)).x() <= 360);
        QVERIFY(w.rows().at(1)->mapToScene(QPointF()).y() >= w.rows().first()->mapToScene(QPointF(0, w.rows().first()->height())).y());

        // The rows further down come into sight as the cursor reaches them.
        // Where the cursor's row is, from the top of the window, or -1 when
        // it is out of sight.
        const auto cursorAt = [&] {
            for (QQuickItem *row : w.rows())
                if (item(row, "cursor")->isVisible() && inSight(row, list))
                    return row->mapToScene(QPointF()).y();
            return -1.0;
        };
        QVERIFY(w.names().size() < 30);
        for (int press = 0; press < 29; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 30"});
        QVERIFY(cursorAt() > 0);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Task 28"});

        // The list stays where it is when its rows change places under the
        // cursor. Here the task in the row above the cursor's is picked from
        // a terminal, which takes it to the top of the list, out of sight:
        // the cursor's row is where it was.
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return inSight(row, list);
            return false;
        };
        const qreal place = cursorAt();
        QVERIFY(place > 0);
        QVERIFY(sees("Task 27"));
        QVERIFY(w.control.handle("task Task 27"));
        QTRY_VERIFY(!sees("Task 27") && cursorAt() == place);
        QCOMPARE(w.names("cursor"), QStringList{"Task 28"});
        // Then one more is named, which is first as the current task, and
        // the one before is back above the cursor: every row is one further
        // down, the cursor's among them.
        const QList<QQuickItem *> rows = w.rows();
        const qreal aRow = rows.last()->mapToScene(QPointF()).y() - rows.at(rows.size() - 2)->mapToScene(QPointF()).y();
        QVERIFY(w.control.handle("task One more"));
        QTRY_VERIFY(sees("Task 27") && cursorAt() == place + aRow);
        QCOMPARE(w.names("cursor"), QStringList{"Task 28"});
        for (int press = 0; press < 3; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 30"});
        QVERIFY(cursorAt() > 0);

        // Nor is the cursor lost when a language read from the right turns
        // the list around, and back.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(QGuiApplication::layoutDirection(), Qt::RightToLeft);
        QTRY_VERIFY(cursorAt() > 0);
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        write(w.rig.dir.filePath("language"), "en\n");
        QTRY_COMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);
        QTRY_VERIFY(cursorAt() > 0);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theIssuesAssignedToMeAreInTheTaskListOnceTheSourceIsSwitchedOn()
    {
        // A local task, and two open issues assigned to me, in two
        // repositories.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The task list is what a new Pomo shows, and showing it asks GitHub:
        // the issues are tasks in the one list, after the local one that was
        // there before them.
        QCOMPARE(w.view(), QString("tasks"));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        // It took one search, for the open issues assigned to whoever is
        // signed in to gh, in any repository.
        QCOMPARE(w.gh.said(), QStringList{"search issues --assignee @me --state open --sort created --order asc"
                                          " --limit 1000 --json number,title,url,repository"});

        // Pomo writes pomo.conf itself when the alarm is muted, and the
        // source is still switched on in what it wrote.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        const QSettings conf(w.rig.dir.filePath("pomo.conf"), QSettings::IniFormat);
        QCOMPARE(conf.value("alarm/enabled").toBool(), false);
        QCOMPARE(conf.value("github/enabled").toBool(), true);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssuesRowCarriesItsRepositoryAndNumber()
    {
        // A local task that was worked on, and two issues, the second in a
        // repository with a long name and with a title too long for a row.
        const QString longTitle = QString("Write up what the meeting decided about the release ").repeated(3).left(120);
        Window w([&](Rig &rig) {
            finish(rig, "Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("bekzodrakhmonov7/pomo-omarchy", 1047, longTitle)});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", longTitle}));

        // Each issue's row says where the issue is, the way GitHub writes
        // it, and a local task's row has nothing of the kind.
        QCOMPARE(w.marks(), (QStringList{"", "acme/app#12", "bekzodrakhmonov7/pomo-omarchy#1047"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));

        // The mark is under the name, in the row, and leaves the name the
        // row's width: a long title is cut short as any long name is.
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto part = [&](int row, const char *name) { return item(w.rows().at(row), name); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        for (const QSize &size : {QSize(460, 600), QSize(360, 480)}) {
            w.window->resize(size);
            QTRY_COMPARE(right(list), size.width() - 28.0);
            for (int row : {1, 2}) {
                QTRY_VERIFY(bottom(part(row, "name")) <= top(part(row, "mark")));
                QVERIFY(top(w.rows().at(row)) <= top(part(row, "name")));
                QVERIFY(bottom(part(row, "mark")) <= bottom(w.rows().at(row)));
                QCOMPARE(left(part(row, "mark")), left(part(row, "name")));
                QVERIFY(right(part(row, "mark")) <= right(w.rows().at(row)));
                QCOMPARE(part(row, "mark")->property("lineCount").toInt(), 1);
                QCOMPARE(part(row, "name")->property("lineCount").toInt(), 1);
            }
            QVERIFY(!part(1, "mark")->property("truncated").toBool());
            QVERIFY(part(2, "name")->property("truncated").toBool());
            // A local task's name stays in the middle of its row, to the
            // pixel that an odd height leaves over.
            const qreal above = top(part(0, "name")) - top(w.rows().at(0));
            QVERIFY(qAbs(above - (bottom(w.rows().at(0)) - bottom(part(0, "name")))) <= 1);
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void enterOnAnIssueMakesItTheCurrentTaskAndItsSessionsAreAddedToIt()
    {
        // A local task that was worked on, and two issues.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));

        // Enter on the second issue, as on any task: it is the current task,
        // and the timer shows, under its title and not started.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Write up the meeting"));
        QVERIFY(!w.rig.backend->running());

        // A focus session that finishes is added to it. The history has the
        // title, and the id its sessions are counted by: the issue's
        // repository and number.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QVERIFY(readFile(w.rig.backend->historyFile()).endsWith("\t25\tWrite up the meeting\tbeka/notes#3\n"));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Write up the meeting: 1"}));

        // The task list has it first, as the current task, and its row says
        // what it has taken beside where it is.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Write up the meeting", "Lecture 3", "Fix the crash on resume"}));
        QCOMPARE(w.names("current"), QStringList{"Write up the meeting"});
        QCOMPARE(w.marks(), (QStringList{"beka/notes#3", "", "acme/app#12"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "1 session · 25 min", ""}));

        // A Pomo opened on these files finds the issue its current task.
        {
            Rig::Reopen again(w.rig);
            QCOMPARE(again->task(), QString("Write up the meeting"));
        }

        // Issues and local tasks are in the one order. With no current task
        // that is the task worked on last first, here the issue, and the
        // local task once it has the later session; the issue nobody has
        // worked on stays last.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), (QStringList{"Write up the meeting", "Lecture 3", "Fix the crash on resume"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting", "Fix the crash on resume"}));
        QCOMPARE(w.marks(), (QStringList{"", "beka/notes#3", "acme/app#12"}));
        QCOMPARE(w.taken(), (QStringList{"2 sessions · 50 min", "1 session · 25 min", ""}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 2", "Write up the meeting: 1"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueIsRenamedAndRemovedOnGitHubAndNotWithEOrDelete()
    {
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Lecture 3", "Fix the crash on resume"};
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});

        // With the cursor on the issue, each of the two keys leaves the
        // issue as it is and says why in the bottom line, which said
        // something else the moment before.
        for (const Qt::Key key : {Qt::Key_E, Qt::Key_Delete}) {
            QTest::keyClick(w.window, Qt::Key_M);
            QVERIFY(w.status().startsWith("Alarm o"));
            QTest::keyClick(w.window, key);
            QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
            // E opened no line to type a name into.
            QVERIFY(!w.line());
            QCOMPARE(w.names(), both);
            QCOMPARE(w.marks(), (QStringList{"", "acme/app#12"}));
            QCOMPARE(openTasks(w.rig.dir), both);
        }
        // Nothing was done, so there is nothing for Ctrl+Z to take back, and
        // gh was asked for the issues and told of nothing.
        QVERIFY(!w.rig.backend->canUndo());
        QCOMPARE(w.gh.told(), QStringList());

        // In another language the line is in that language.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.translator.language(), QString("de"));
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Issues werden auf GitHub geändert"));

        // The local task beside it is Pomo's own to change, as ever.
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.status(), QString("Entfernt: Lecture 3"));
        QCOMPARE(w.gh.told(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aAndPomoTaskOnlyEverAddLocalTasks()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});

        // A task typed in with A is a local one, whatever it is called: its
        // row has no mark, and it is Pomo's own to rename and to remove.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("acme/app#13 Tidy the settings");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "acme/app#13 Tidy the settings"}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", ""}));
        QCOMPARE(w.names("cursor"), QStringList{"acme/app#13 Tidy the settings"});
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_A, Qt::ControlModifier);
        w.type("Tidy the settings");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));

        // So is one named with `pomo task` from a terminal.
        QVERIFY(w.control.handle("task Read chapter 4"));
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Fix the crash on resume", "Tidy the settings"}));
        QCOMPARE(w.marks(), (QStringList{"", "acme/app#12", ""}));
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));
        QCOMPARE(w.status(), QString("Removed: Read chapter 4"));

        // The title of an issue, typed in, adds nothing: the task list has
        // no two tasks of one name, and the cursor goes to the issue.
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Tidy the settings"});
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Fix the crash on resume");
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.status(), QString("Already in the task list: Fix the crash on resume"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));
        // And `pomo task` with that title picks the issue.
        QVERIFY(w.control.handle("task Tidy the settings"));
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", ""}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Fix the crash on resume", "Tidy the settings"}));

        // gh was asked for the issues and told of nothing.
        QCOMPARE(w.gh.said().filter("search issues").size(), w.gh.said().size());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void askingGitHubDoesNotHoldTheWindowUp()
    {
        // An issue is assigned to me, and gh is slow: asked, it says nothing
        // for as long as it is held.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            const Gh gh(rig.dir);
            gh.assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
            writeFile(gh.held, "");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.gh.said().size(), 1);

        // The window is there with what it has, and does as it is told
        // meanwhile: a task is added, and the timer is started and paused.
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Read chapter 4");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        w.rig.pass(60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());

        // The task list is shown again while GitHub is still being asked,
        // which is no reason to ask a second time.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // When the answer comes, the issue joins the task list. The cursor
        // is on the task it was on, and the timer as it was left.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4", "Fix the crash on resume"}));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.gh.said().size(), 1);
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 24 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSearchThatFailsLeavesTheTaskListAsItWas()
    {
        // An issue is assigned to me, and gh is broken, one way at a time.
        struct Way { const char *what; std::function<void(const Gh &)> breaks; };
        const QList<Way> ways{
            {"nobody is signed in to gh", [](const Gh &gh) { writeFile(gh.broken, "4"); }},
            {"gh fails, as it does with no network", [](const Gh &gh) { writeFile(gh.broken, "1"); }},
            {"gh says it is fine and prints nothing", [](const Gh &gh) { writeFile(gh.answer, ""); }},
            {"gh prints what is no list of issues", [](const Gh &gh) { writeFile(gh.answer, "{\"message\":\"Bad credentials\"}\n"); }},
            {"gh is not there to run", [](const Gh &gh) { QFile::remove(gh.program); }},
        };
        const QJsonObject issue = Gh::issue("acme/app", 12, "Fix the crash on resume");
        for (const Way &way : ways) {
            Window w([&](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                rig.backend->setTask("");
                switchGitHubOn(rig);
                const Gh gh(rig.dir);
                gh.assign({issue});
                way.breaks(gh);
            });
            QVERIFY2(w.window, way.what);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));

            // The task list shows, which asks GitHub, and nothing comes of
            // it: once the search has ended, badly, the list is the one it
            // was, and its tasks are there to pick as ever.
            QTRY_VERIFY2(!w.github->error().isEmpty(), way.what);
            QVERIFY2(!w.github->refreshing(), way.what);
            QVERIFY2(w.gh.said().size() == (QFile::exists(w.gh.program) ? 1 : 0), way.what);
            QVERIFY2(w.names() == QStringList{"Lecture 3"}, way.what);
            QVERIFY2(openTasks(w.rig.dir) == QStringList{"Lecture 3"}, way.what);
            QTest::keyClick(w.window, Qt::Key_Return);
            QVERIFY2(w.view() == "timer" && w.rig.backend->task() == "Lecture 3", way.what);
            QTest::keyClick(w.window, Qt::Key_N);

            // Mended, gh answers when the task list is shown again, and the
            // issue is in it: nothing is left of the failure.
            const Gh mended(w.rig.dir);
            QFile::remove(mended.broken);
            mended.assign({issue});
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY2(w.view() == "tasks", way.what);
            QTRY_VERIFY2(w.names() == (QStringList{"Lecture 3", "Fix the crash on resume"}), way.what);
            QVERIFY2(w.github->error().isEmpty(), way.what);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void aGhThatDoesNotAnswerIsGivenUpOn()
    {
        // Pomo opens on a break, so the timer is what shows, and nothing has
        // been asked of GitHub yet.
        Window w([](Rig &rig) {
            rig.backend->skip();
            switchGitHubOn(rig);
            const Gh gh(rig.dir);
            gh.assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
            writeFile(gh.held, "");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(!w.github->refreshing());
        QCOMPARE(w.gh.said(), QStringList());
        w.github->setPatience(100);

        // The task list is shown, and gh, asked, hangs. It is not waited for
        // for ever: the search ends with no answer, and no issue.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.github->refreshing());
        QTRY_COMPARE(w.gh.said().size(), 1);
        QVERIFY(w.answered());
        QCOMPARE(w.github->error(), QString("Couldn't refresh the issues: GitHub didn't answer."));
        QCOMPARE(w.names(), QStringList());

        // Shown again, the task list asks again, and a gh that answers by
        // then is heard. It is given the time to this once.
        QVERIFY(QFile::remove(w.gh.held));
        w.github->setPatience(30000);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.said().size(), 2);
        QCOMPARE(w.github->error(), QString());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatGhAnswersIsTakenInAsFarAsItNamesIssues()
    {
        // Among what gh prints are entries that name no issue: one with no
        // repository, one with no number, one with no title, and one in a
        // repository of a name GitHub gives to none. Two titles are not fit
        // for a row as they come: one is in two lines, with a tab, and one
        // is longer than a name gets.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({
                Gh::issue("acme/app", 12, "Fix\tthe crash\n  on resume"),
                QJsonObject{{"number", 5}, {"title", "In no repository"}},
                Gh::issue("acme/app", 0, "With no number"),
                Gh::issue("acme/app", 13, " \n "),
                Gh::issue("acme app/x\ty", 14, "In a repository of no name"),
                Gh::issue("Acme-Corp/app.js_2", 15, QString("x").repeated(200)),
            });
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The issues are taken in, their titles tidied as a task's name is,
        // and the rest is left out.
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", QString("x").repeated(120)}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", "Acme-Corp/app.js_2#15"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Fix the crash on resume", QString("x").repeated(120)}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void leftOutOfPomoConfTheGitHubSourceIsOffAndGhIsNeverRun()
    {
        // An issue is assigned to me, and pomo.conf says nothing of GitHub,
        // or says no. gh is held: asked, it would be at it for as long as
        // this takes.
        for (const char *conf : {"", "[github]\nenabled=false\n"}) {
            Window w([&](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                writeFile(rig.dir.filePath("pomo.conf"), conf);
                const Gh gh(rig.dir);
                gh.assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
                writeFile(gh.held, "");
            });
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QCOMPARE(w.view(), QString("tasks"));

            // The task list is shown, left and shown again, and F5 pressed:
            // no search is under way, and gh was not once run.
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            QCOMPARE(w.view(), QString("tasks"));
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(!w.github->refreshing());
            QCOMPARE(w.gh.said(), QStringList());
            QCOMPARE(w.names(), QStringList{"Lecture 3"});
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void anIssueThatGitHubNoLongerGivesLeavesTheTaskListAndKeepsItsSessions()
    {
        // A local task, and two open issues assigned to me.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));

        // A focus session is spent on the first issue. With no current task
        // after it, the task list has that issue first, as the task worked
        // on last.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QVERIFY(w.answered());
        QVERIFY(!w.rig.backend->canUndo());

        // On GitHub that issue is closed, or assigned to someone else: what
        // gh answers from here on has it no longer. At the next refresh, when
        // the task list is shown again, it has left the list.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 3);
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.marks(), (QStringList{"", "beka/notes#3"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Write up the meeting"}));
        // Its session is in the stats as before, under its title.
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        // Nobody marked it done here, so there is no mark for Ctrl+Z to
        // take back.
        QVERIFY(!w.rig.backend->canUndo());

        // A Pomo opened on these files has the list without it as well.
        {
            Rig::Reopen again(w.rig);
            QStringList rows;
            for (const Backend::TaskRow &row : again->taskRows())
                rows << row.task.name;
            QCOMPARE(rows, (QStringList{"Lecture 3", "Write up the meeting"}));
        }

        // Opened again on GitHub, or assigned to me again, it is back with
        // the next answer: the task it was, with the session it had.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", "", "beka/notes#3"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});

        // An answer of no issues at all takes every issue off the list, and
        // leaves the local task where it was.
        w.gh.assign({});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueGivenAnotherTitleOnGitHubShowsItAndKeepsItsSessions()
    {
        // An issue that a focus session was spent on, and is the current
        // task still, with the timer on the break after it.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY(w.answered());

        // On GitHub the issue is given another title. The next refresh
        // brings it: the row has the new title, and the session the issue
        // had under the old one.
        w.gh.assign({Gh::issue("acme/app", 12, "Fix the crash when the lid opens")});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), QStringList{"Fix the crash when the lid opens"});
        QCOMPARE(w.marks(), QStringList{"acme/app#12"});
        QCOMPARE(w.taken(), QStringList{"1 session · 25 min"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash when the lid opens"});
        // The stats have one line for it, under the new title.
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash when the lid opens: 1"});

        // It is the current task as before, and the timer's view and the
        // bar are told its new name.
        QCOMPARE(w.names("current"), QStringList{"Fix the crash when the lid opens"});
        QTest::keyClick(w.window, Qt::Key_T);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash when the lid opens"));
        QVERIFY(readFile(w.control.statePath()).contains("\"task\":\"Fix the crash when the lid opens\""));
        // The timer itself is as it was: the break is still waiting.
        QVERIFY(w.rig.backend->waiting());

        // A session finished from here on is written down under the new
        // title, for the same task.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QVERIFY(readFile(w.rig.backend->historyFile()).endsWith("\t25\tFix the crash when the lid opens\tacme/app#12\n"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash when the lid opens: 2"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueThatLeavesAsTheCurrentTaskIsTreatedAsADoneOneIs()
    {
        // A local task and two issues. The first issue is the current task,
        // and its focus phase has run for ten minutes.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QVERIFY(w.answered());
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        const auto published = [&] {
            return QJsonDocument::fromJson(readFile(w.control.statePath()).toUtf8()).object().value("task").toString();
        };

        // The issue is closed on GitHub while the phase runs. At the next
        // refresh it is off the task list, and still what the session under
        // way is for.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(published(), QString("Fix the crash on resume"));
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash on resume"));

        // X finds nothing to mark there, as with a task marked done: the
        // issue is closed already, or someone else's, and GitHub is told
        // nothing of it.
        QSignalSpy said(w.rig.backend.get(), &Backend::announced);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(said.count(), 0);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(!w.rig.backend->canUndo());

        // The phase runs out: the session is added to the issue, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(published(), QString());
        QVERIFY(!task->isVisible());

        // With no focus phase under way, here a break that waits, an issue
        // that leaves stops being the current task at once: the timer's
        // view, the bar and a Pomo opened later all have none.
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Write up the meeting"));
        QCOMPARE(published(), QString("Write up the meeting"));
        w.gh.assign({});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(published(), QString());
        {
            Rig::Reopen again(w.rig);
            QCOMPARE(again->task(), QString());
        }
        // The break is still waiting to be started: nobody touched the timer.
        QVERIFY(w.rig.backend->waiting());

        // A focus phase paused partway is under way as well, and a skip is
        // the other way for it to be over. A skipped session is added
        // nowhere.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // Given again by GitHub before the phase is over, it is in the task
        // list again as the current task it never stopped being.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.names("current"), QStringList{"Fix the crash on resume"});

        // Gone once more, and the phase skipped: no current task, and no
        // session more than the one it had.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.gh.told(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void f5BringsTheIssuesUpToDateAndAsksOnlyOnceAtATime()
    {
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume"}));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);

        // An issue I assigned to myself a moment ago is not in the task list
        // yet. F5 asks GitHub there and then: the issue is in the list, which
        // stayed up meanwhile, with the cursor on the task it was on.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.github->refreshing());
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.said().size(), 2);
        QCOMPARE(w.gh.said().at(1), w.gh.said().at(0));

        // gh is slow. While it is being asked, neither F5 again nor the task
        // list shown again asks a second time.
        writeFile(w.gh.held, "");
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_F5);
        QTRY_COMPARE(w.gh.said().size(), 3);
        QTest::keyClick(w.window, Qt::Key_F5);
        QTest::keyClick(w.window, Qt::Key_F5);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.github->refreshing());
        QVERIFY(QFile::remove(w.gh.held));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        // Asked once more after that, gh was called four times in all: a
        // call started meanwhile would have been noted by now.
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 4);

        // F5 held asks once, and not again each time it repeats.
        for (int i = 0; i < 5; ++i) {
            QKeyEvent repeat(QEvent::KeyPress, Qt::Key_F5, Qt::NoModifier, QString(), true);
            QCoreApplication::sendEvent(w.window, &repeat);
        }
        QVERIFY(!w.github->refreshing());
        QTest::keyRelease(w.window, Qt::Key_F5);

        // It is a key of the task list. Under the shortcuts it asks nothing,
        // like the list's other keys, and while a name is typed neither.
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github->refreshing());
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github->refreshing());
        QVERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Escape);
        // In the timer's view it asks nothing either.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github->refreshing());
        QCOMPARE(w.gh.said().size(), 4);

        // The timer was never touched by any of it.
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRefreshThatFailsLeavesTheLastAnswerAndSaysWhatIsWrong()
    {
        // The three things that can be wrong, and the line for each. The
        // second and third last for as long as the stand-in's marker file is
        // there, with the exit code gh has for each in it.
        struct Way {
            const char *what;
            std::function<void(const Gh &)> breaks;
            QString line, german;
        };
        const QList<Way> ways{
            {"gh is not installed", [](const Gh &gh) { QFile::remove(gh.program); },
             "Couldn't refresh the issues: gh is not installed.",
             "Issues nicht aktualisiert: gh ist nicht installiert."},
            {"nobody is signed in to gh", [](const Gh &gh) { writeFile(gh.broken, "4"); },
             "Couldn't refresh the issues: gh is not signed in.",
             "Issues nicht aktualisiert: gh ist nicht angemeldet."},
            {"gh fails, as it does with no network", [](const Gh &gh) { writeFile(gh.broken, "1"); },
             "Couldn't refresh the issues: GitHub didn't answer.",
             "Issues nicht aktualisiert: GitHub hat nicht geantwortet."},
        };
        const QString hint("Press ? for shortcuts");
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        for (const Way &way : ways) {
            // A local task and an issue, which GitHub has answered with.
            Window w([&](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                rig.backend->setTask("");
                switchGitHubOn(rig);
                Gh(rig.dir).assign({crash});
            });
            QVERIFY2(w.window, way.what);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            const QStringList lastTime{"Lecture 3", "Fix the crash on resume"};
            QTRY_VERIFY2(w.names() == lastTime, way.what);
            QVERIFY(w.answered());
            QVERIFY2(w.status() == hint, way.what);

            // gh breaks. What its answer would be now is no issue at all,
            // which the stand-in prints before it fails: Pomo goes by how
            // gh ended. The refresh fails, the bottom line says what is
            // wrong, and the task list is as the last answer left it.
            way.breaks(w.gh);
            w.gh.assign({});
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(w.answered());
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));
            QVERIFY2(w.names() == lastTime, way.what);
            QVERIFY2(openTasks(w.rig.dir) == lastTime, way.what);

            // For as long as it is broken, every refresh ends the same way.
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY(w.answered());
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));
            QVERIFY2(w.names() == lastTime, way.what);

            // The line is in the language of the moment.
            write(w.rig.dir.filePath("language"), "de\n");
            QTRY_VERIFY2(w.status() == way.german, qPrintable(w.status()));
            write(w.rig.dir.filePath("language"), "en\n");
            QTRY_VERIFY2(w.status() == way.line, qPrintable(w.status()));

            // Local tasks work as usual, and so does the timer: a task is
            // added and picked, and a focus session started for it. The
            // line is one of the bottom line's notes, with the others.
            QTest::keyClick(w.window, Qt::Key_A);
            QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
            w.type("Read chapter 4");
            QTest::keyClick(w.window, Qt::Key_Return);
            QTRY_VERIFY2(w.names() == (QStringList{"Lecture 3", "Fix the crash on resume", "Read chapter 4"}), way.what);
            QVERIFY2(w.names("cursor") == QStringList{"Read chapter 4"}, way.what);
            QTest::keyClick(w.window, Qt::Key_Return);
            QVERIFY2(w.view() == "timer" && w.rig.backend->task() == "Read chapter 4", way.what);
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));
            QTest::keyClick(w.window, Qt::Key_Space);
            QVERIFY(w.rig.backend->running());
            QTRY_VERIFY2(w.status() == "Notifications silenced · " + way.line, qPrintable(w.status()));
            w.rig.pass(60000);
            QTest::keyClick(w.window, Qt::Key_Space);
            QVERIFY2(w.rig.backend->remaining() == 24 * 60, way.what);
            QTRY_VERIFY2(w.status() == way.line, qPrintable(w.status()));
            // An issue from last time is there to pick as well.
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY(w.answered());
            QVERIFY2(w.names() == (QStringList{"Read chapter 4", "Lecture 3", "Fix the crash on resume"}), way.what);
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Return);
            QVERIFY2(w.rig.backend->task() == "Fix the crash on resume", way.what);
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));

            // Mended, gh answers the next refresh: the issues are up to
            // date, and the line has gone.
            const Gh mended(w.rig.dir);
            QFile::remove(mended.broken);
            mended.assign({crash, meeting});
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY(w.answered());
            QVERIFY2(w.names() == (QStringList{"Fix the crash on resume", "Lecture 3", "Read chapter 4", "Write up the meeting"}),
                     qPrintable(w.names().join(", ")));
            QVERIFY2(w.status() == hint, qPrintable(w.status()));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void aSourceToldToStayOfflineAsksNothingAndSaysNothing()
    {
        // What a look at the window does: its source is on, and shows the
        // issues its files have, but it is not to go on the network.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);

        // From here on the task list shown again asks nothing, and F5
        // neither: the list keeps the issues it has, and the bottom line has
        // nothing to say of GitHub.
        w.github->stayOffline();
        w.gh.assign({});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(!w.github->refreshing());
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github->refreshing());
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));
        QCOMPARE(w.gh.said().size(), 1);

        // Nor is GitHub told anything. With nobody to close it there, an
        // issue is not Pomo's to mark done: X is refused, in the task list
        // and in the timer's view, and the issue stays the open task it is.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QVERIFY(!w.rig.backend->canUndo());
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.said().size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListOpensWithTheIssuesFromLastTime()
    {
        // A Pomo that has GitHub's answer: two issues, beside a local task.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        const QJsonObject settings = Gh::issue("acme/app", 20, "Tidy the settings");
        auto first = std::make_unique<Window>([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        const QStringList lastTime{"Lecture 3", "Fix the crash on resume", "Write up the meeting"};
        QTRY_COMPARE(first->names(), lastTime);
        QVERIFY(first->answered());

        // Pomo is opened again later, on what that one saved. gh is slow
        // this time: asked, it says nothing yet. What it will say is another
        // list, with the first issue closed and a new one assigned.
        auto second = std::make_unique<Window>([&](Rig &rig) {
            const Gh gh(rig.dir);
            gh.assign({meeting, settings});
            writeFile(gh.held, "");
        }, &first->rig);
        first.reset();
        {
            Window &w = *second;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));

            // The task list is there at once, with the issues from last
            // time, while GitHub is being asked and has not answered.
            QCOMPARE(w.view(), QString("tasks"));
            QCOMPARE(w.names(), lastTime);
            QCOMPARE(w.marks(), (QStringList{"", "acme/app#12", "beka/notes#3"}));
            QVERIFY(w.github->refreshing());
            QTRY_COMPARE(w.gh.said().size(), 1);
            QCOMPARE(w.names(), lastTime);
            // They are tasks to move among meanwhile, like any.
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Down);
            QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});

            // When the answer comes, the list is brought up to date under
            // the cursor, which stays on its task.
            QVERIFY(QFile::remove(w.gh.held));
            QVERIFY(w.answered());
            QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting", "Tidy the settings"}));
            QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
            QCOMPARE(w.gh.said().size(), 1);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Opened once more, with no network: the issues from last time are
        // in the list all the same, and stay, with a line saying why they
        // are not up to date.
        Window w([&](Rig &rig) {
            const Gh gh(rig.dir);
            gh.assign({});
            writeFile(gh.broken, "1");
        }, &second->rig);
        second.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList upToDate{"Lecture 3", "Write up the meeting", "Tidy the settings"};
        QCOMPARE(w.names(), upToDate);
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);
        QCOMPARE(w.names(), upToDate);
        QCOMPARE(w.status(), QString("Couldn't refresh the issues: GitHub didn't answer."));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void gitHubIsAskedNothingWhileTheWindowIsClosed()
    {
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume"}));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);

        // A focus session is started, and the window closed with the task
        // list up: Pomo goes on in the background. The list shown again was
        // the second time GitHub was asked.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 2);
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QVERIFY(w.rig.backend->running());

        // With the window closed an issue is assigned to me on GitHub, the
        // session runs out, and commands come from a terminal: a task is
        // named and cleared, the break skipped. None of it asks GitHub.
        w.gh.assign({crash, meeting});
        w.rig.pass(25 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(w.control.handle("task Read chapter 4"));
        QVERIFY(w.control.handle("task"));
        QVERIFY(w.control.handle("skip"));
        QVERIFY(!w.window->isVisible());
        QVERIFY(!w.github->refreshing());
        QCOMPARE(w.gh.said().size(), 2);

        // Brought back, the window opens on the task list, which asks: the
        // new issue is in it. That was the third call and no more, and one
        // started behind the closed window would have been noted by now.
        w.window->show();
        QTRY_COMPARE(w.view(), QString("tasks"));
        QTRY_COMPARE(w.gh.said().size(), 3);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Read chapter 4", "Write up the meeting"}));
        QCOMPARE(w.gh.said().size(), 3);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withTheSourceSwitchedOffTheTaskListHoldsLocalTasksOnly()
    {
        // A Pomo with the source on: a local task and two issues. A focus
        // session was spent on the first issue, which is the current task
        // still, with the break after it waiting.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        auto first = std::make_unique<Window>([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        QTRY_COMPARE(first->names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QVERIFY(first->answered());
        QTest::keyClick(first->window, Qt::Key_Down);
        QTest::keyClick(first->window, Qt::Key_Return);
        QTest::keyClick(first->window, Qt::Key_Space);
        first->rig.pass(25 * 60000);
        QCOMPARE(first->rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(openTasks(first->rig.dir), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));

        // The source is switched off in pomo.conf, and Pomo opened again.
        // gh is held: asked, it would be at it for as long as this takes.
        auto second = std::make_unique<Window>([&](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=false\n");
            const Gh gh(rig.dir);
            gh.assign({});
            writeFile(gh.held, "");
        }, &first->rig);
        first.reset();
        {
            Window &w = *second;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));

            // The task list holds the local task and no issue, in the window
            // and for `pomo tasks`, and nothing is asked of gh: not when the
            // list is shown, and not with F5.
            QTest::keyClick(w.window, Qt::Key_T);
            QCOMPARE(w.view(), QString("tasks"));
            QCOMPARE(w.names(), QStringList{"Lecture 3"});
            QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(!w.github->refreshing());
            QCOMPARE(w.gh.said(), QStringList());
            QCOMPARE(w.status(), QString("Press ? for shortcuts"));

            // An issue that was the current task is treated as a done one
            // is: with no focus phase under way, there is no current task.
            QCOMPARE(w.rig.backend->task(), QString());
            // What the issue took is in the stats as before.
            QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});

            // An issue's title is a name like any other now: `pomo task`
            // with it picks no issue, and adds a local task of that name.
            QVERIFY(w.control.handle("task Write up the meeting"));
            QTRY_COMPARE(w.names(), (QStringList{"Write up the meeting", "Lecture 3"}));
            QCOMPARE(w.marks(), (QStringList{"", ""}));
            QTest::keyClick(w.window, Qt::Key_Up);
            QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
            QTest::keyClick(w.window, Qt::Key_Delete);
            QCOMPARE(w.status(), QString("Removed: Write up the meeting"));
            QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Switched on again, the issues are back as the last answer left
        // them, at once and before GitHub has answered: they were set aside,
        // not taken for closed. The one that was worked on has its session.
        Window w([&](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=true\n");
            const Gh gh(rig.dir);
            gh.assign({crash, meeting});
            writeFile(gh.held, "");
        }, &second->rig);
        second.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        const QStringList back{"Fix the crash on resume", "Lecture 3", "Write up the meeting"};
        QCOMPARE(w.names(), back);
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", "", "beka/notes#3"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QCOMPARE(openTasks(w.rig.dir), back);
        QVERIFY(w.github->refreshing());
        QVERIFY(QFile::remove(w.gh.held));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), back);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueKeptByItsFocusPhaseOutlastsTheSourceBeingSwitchedOff()
    {
        // An issue is the current task, and its focus phase is paused ten
        // minutes in, when Pomo is quit.
        auto first = std::make_unique<Window>([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        QTRY_COMPARE(first->names(), (QStringList{"Lecture 3", "Fix the crash on resume"}));
        QVERIFY(first->answered());
        QTest::keyClick(first->window, Qt::Key_Down);
        QTest::keyClick(first->window, Qt::Key_Return);
        QTest::keyClick(first->window, Qt::Key_Space);
        first->rig.pass(10 * 60000);
        QTest::keyClick(first->window, Qt::Key_Space);
        QVERIFY(!first->rig.backend->running());

        // Opened again with the source switched off, Pomo shows the timer
        // where it was left, for the issue still: the session under way has
        // its task. The task list has no issue in it.
        // gh is held: asked, it would be at it for as long as this takes.
        Window w([](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=false\n");
            writeFile(Gh(rig.dir).held, "");
        }, &first->rig);
        first.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->remaining(), 15 * 60);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList());
        QTest::keyClick(w.window, Qt::Key_T);

        // X marks nothing done, and closes nothing: with the source off an
        // issue is not Pomo's to mark, which the bottom line says.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(!w.rig.backend->canUndo());

        // The phase runs out: the session is added to the issue, and after
        // it there is no current task. gh was never run.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(readFile(w.rig.backend->historyFile()).endsWith("\t25\tFix the crash on resume\tacme/app#12\n"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());
        QVERIFY(!w.github->refreshing());
        QCOMPARE(w.gh.said(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void xOnAnIssueClosesItOnGitHubAndMarksTheTaskDone()
    {
        // A local task, and two issues, the first of which has a finished
        // focus session and so comes first.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});

        // X on the issue: it is closed on GitHub, through gh and by its
        // address, and with that the task is done. It leaves the task list,
        // and the bottom line says what was done.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.view(), QString("tasks"));
        // `pomo tasks` lists it no longer, and the stats still have what it
        // took.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});

        // A local task beside it is marked done as ever, and GitHub is told
        // nothing of it.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QCOMPARE(w.status(), QString("Done: Lecture 3"));
        QCOMPARE(w.gh.told().size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void closingAnIssueDoesNotHoldTheWindowUp()
    {
        // Two issues, and a gh that is slow from here on: told to close one,
        // it says nothing for as long as it is held.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Write up the meeting"};
        QTRY_COMPARE(w.names(), both);
        writeFile(w.gh.held, "");

        // X: the bottom line says at once that GitHub is being told, and
        // until GitHub has answered the issue is the open task it was.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Closing on GitHub: Fix the crash on resume"));
        QTRY_COMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        QCOMPARE(w.names(), both);
        QCOMPARE(openTasks(w.rig.dir), both);
        QVERIFY(!w.rig.backend->canUndo());

        // The window does as it is told meanwhile: a task is added, and the
        // timer is started and paused.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Read chapter 4");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        w.rig.pass(60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());

        // X on the issue once more is no reason to tell GitHub a second
        // time: the bottom line says again what is under way.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Closing on GitHub: Fix the crash on resume"));

        // The other issue is closed without waiting for the first.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Closing on GitHub: Write up the meeting"));
        QTRY_COMPARE(w.gh.told(), (QStringList{"issue close https://github.com/acme/app/issues/12",
                                               "issue close https://github.com/beka/notes/issues/3"}));
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting", "Read chapter 4"}));

        // When GitHub answers, both are done, each closed once, and the
        // timer is as it was left.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), QStringList{"Read chapter 4"});
        QVERIFY2(w.status().startsWith("Done: "), qPrintable(w.status()));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Read chapter 4"});
        QCOMPARE(w.gh.told().size(), 2);
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 24 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueThatCouldNotBeClosedStaysTheTaskItWas()
    {
        // gh is broken when it is told to close an issue, one way at a time.
        struct Way { const char *what; std::function<void(const Gh &)> breaks; };
        const QList<Way> ways{
            {"nobody is signed in to gh", [](const Gh &gh) { writeFile(gh.broken, "4"); }},
            {"gh fails, as it does with no network", [](const Gh &gh) { writeFile(gh.broken, "1"); }},
            {"gh is not there to run", [](const Gh &gh) { QFile::remove(gh.program); }},
        };
        for (const Way &way : ways) {
            // A local task and an issue, which is the current task.
            Window w([](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                rig.backend->setTask("");
                switchGitHubOn(rig);
                Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
            });
            QVERIFY2(w.window, way.what);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            const QStringList both{"Fix the crash on resume", "Lecture 3"};
            QTRY_VERIFY2(w.names().size() == 2, way.what);
            QVERIFY(w.control.handle("task Fix the crash on resume"));
            QTRY_VERIFY2(w.names() == both, way.what);
            QTest::keyClick(w.window, Qt::Key_Up);
            QTRY_VERIFY2(w.names("cursor") == QStringList{"Fix the crash on resume"}, way.what);
            way.breaks(w.gh);

            // X: the bottom line says that the issue could not be closed,
            // and the task is as it was: open, in the task list, and the
            // current task. There is nothing for Ctrl+Z to take back.
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_VERIFY2(w.status() == "Couldn't close on GitHub: Fix the crash on resume", way.what);
            QVERIFY2(w.names() == both, way.what);
            QVERIFY2(w.names("current") == QStringList{"Fix the crash on resume"}, way.what);
            QVERIFY2(openTasks(w.rig.dir) == both, way.what);
            QVERIFY2(w.rig.backend->task() == "Fix the crash on resume", way.what);
            QVERIFY2(!w.rig.backend->canUndo(), way.what);
            QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
            QVERIFY2(openTasks(w.rig.dir) == both, way.what);
            // A gh that is there was told to close it, once.
            if (QFile::exists(w.gh.program))
                QVERIFY2(w.gh.told() == QStringList{"issue close https://github.com/acme/app/issues/12"}, way.what);

            // Mended, gh closes it at the next X, and nothing is left of
            // the failure.
            const Gh mended(w.rig.dir);
            QFile::remove(mended.broken);
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_VERIFY2(w.names() == QStringList{"Lecture 3"}, way.what);
            QVERIFY2(w.status() == "Done: Fix the crash on resume", way.what);
            QVERIFY2(w.rig.backend->task().isEmpty(), way.what);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void xInTheTimersViewClosesTheCurrentIssueWhichItsFocusPhaseKeeps()
    {
        // Two issues. The first is the current task, and its focus phase has
        // run for ten minutes.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());

        // X in the timer's view: the issue is closed on GitHub and the task
        // done. It has left the task list, and as for any task marked done
        // in a focus phase, it is still what the session under way is for.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Write up the meeting"});
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash on resume"));
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(w.rig.backend->running());
        // A closed issue is not among those GitHub gives from here on.
        w.gh.assign({Gh::issue("beka/notes", 3, "Write up the meeting")});

        // The phase runs out: the session is added to the issue, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());

        // With no focus phase under way, an issue marked done is the current
        // task no longer, from the moment it is closed.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Write up the meeting"));
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.status(), QString("Done: Write up the meeting"));
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.gh.told(), (QStringList{"issue close https://github.com/acme/app/issues/12",
                                           "issue close https://github.com/beka/notes/issues/3"}));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZOpensAnIssueAgainOnGitHubAndPutsTheTaskBack()
    {
        // A local task, and an issue that is the current task.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Lecture 3"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names().size(), 2);
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z: the issue is opened again on GitHub, and with that the
        // task is open again: back in the task list, in the row it had, and
        // the current task again. The bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QCOMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // Ctrl+Shift+Z closes it once more, and Ctrl+Z opens it again.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, close}));
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, close, reopen}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // A local task's mark is taken back as ever, and GitHub is told
        // nothing of it.
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(w.gh.told().size(), 4);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueThatCouldNotBeOpenedAgainStaysDone()
    {
        // A local task, and an issue that was the current task when it was
        // marked done.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Lecture 3"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names().size(), 2);
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});

        // gh fails when Ctrl+Z is pressed: the bottom line says that the
        // issue could not be opened again, and the task is as it was, done.
        writeFile(w.gh.broken, "1");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.status(), QString("Couldn't reopen on GitHub: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());

        // The mark is still there to take back. With gh mended, Ctrl+Z opens
        // the issue again, and the task is back as the current one.
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, reopen}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // Nor is the mark put back by a Ctrl+Shift+Z at which gh fails: the
        // issue stays open, and the mark is there to put back once gh is
        // mended.
        writeFile(w.gh.broken, "4");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.status(), QString("Couldn't close on GitHub: Fix the crash on resume"));
        QCOMPARE(w.names(), both);
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, reopen, close, close, reopen}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void onlyAnIssuesOwnMarkWaitsForGitHubToBeTakenBack()
    {
        // A local task that was just marked done, and an issue. From here on
        // gh is slow.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        const QStringList both{"Lecture 3", "Fix the crash on resume"};
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        writeFile(w.gh.held, "");

        // X on the issue, and before GitHub has answered a phase is skipped.
        // The timer is not held up by GitHub: Ctrl+Z takes the skip back
        // there and then, and Ctrl+Shift+Z skips again.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.gh.told(), QStringList{close});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));

        // Nor is a local task: the next Ctrl+Z takes its mark back, and
        // Ctrl+Shift+Z puts it back, while the issue is still being closed.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.status(), QString("Done: Lecture 3"));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.told(), QStringList{close});

        // Once the issue is closed, its mark is the latest thing done, and
        // Ctrl+Z is for it: GitHub is told to open it again.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), QStringList());
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        writeFile(w.gh.held, "");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Reopening on GitHub: Fix the crash on resume"));
        QTRY_COMPARE(w.gh.told(), (QStringList{close, reopen}));

        // That mark is GitHub's to take back, and until GitHub has answered
        // Ctrl+Z goes no further: GitHub is not told a second time, the
        // bottom line says what is under way, and the local task, whose
        // mark comes before the issue's, stays done.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Reopening on GitHub: Fix the crash on resume"));
        QCOMPARE(openTasks(w.rig.dir), QStringList());

        // The timer goes on being its user's meanwhile.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));

        // Opened again, the issue is back, and the next Ctrl+Z is for the
        // local task: nothing was lost, and the order is the one things
        // were done in.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withTheGitHubSourceOffAnIssueIsNotPomosToMarkDone()
    {
        // An issue that the task list has from a time the source was on. It
        // is the current task, five minutes into focus, and pomo.conf says
        // nothing of GitHub now: the issue is set aside, in no row of the
        // task list, and the current task still, which its focus phase
        // keeps.
        Window w([](Rig &rig) {
            rig.backend->takeIssues({{"acme/app", 12, "Fix the crash on resume", "https://github.com/acme/app/issues/12"}});
            rig.backend->setTask("Fix the crash on resume");
            rig.backend->toggle();
            rig.pass(5 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(openTasks(w.rig.dir), QStringList());

        // X leaves it as it is, and the bottom line says where issues are
        // changed. So does `pomo task --done`, which is told that the task
        // was not marked.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QTest::keyClick(w.window, Qt::Key_M);
        QStringList answers;
        QVERIFY(w.control.handle("task --done", [&](bool done) { answers << (done ? "done" : "not done"); }));
        QCOMPARE(answers, QStringList{"not done"});
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(!w.rig.backend->canUndo());

        // The session is the issue's all the same, and gh was not once run:
        // a Pomo that was not asked to go to GitHub tells it nothing.
        w.rig.pass(20 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.gh.said(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatIsSaidOfTellingGitHubIsInTheLanguage()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.translator.language(), QString("de"));

        // Closing, and failing to: both are said in German. gh is held so
        // that the first can be read before the second takes its place.
        writeFile(w.gh.broken, "1");
        writeFile(w.gh.held, "");
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Wird auf GitHub geschlossen: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.status(), QString("Auf GitHub nicht geschlossen: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.status(), QString("Erledigt: Fix the crash on resume"));

        // And so are opening again, and failing to.
        writeFile(w.gh.broken, "1");
        writeFile(w.gh.held, "");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Wird auf GitHub wieder geöffnet: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.status(), QString("Auf GitHub nicht wieder geöffnet: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.status(), QString("Wieder offen: Fix the crash on resume"));
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void pomoTaskDoneClosesTheCurrentIssueAndAnswersWhenGitHubHas()
    {
        // A local task, and an issue that is the current task. From here on
        // gh is slow.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Lecture 3"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names().size(), 2);
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names(), both);
        writeFile(w.gh.held, "");
        // A command from a terminal waits for its answer, so the Pomo it is
        // sent to needs the event loop running meanwhile.
        const QString run = w.rig.dir.filePath("run");
        const auto sent = [&](const QString &command) {
            return QtConcurrent::run([=] { return Control::ask(command, run); });
        };

        // `pomo task --done`: GitHub is told to close the issue, and the
        // command is not answered before GitHub has answered.
        QFuture<Control::Answer> asked = sent("task --done");
        QTRY_COMPARE(w.gh.told(), QStringList{close});
        QVERIFY(!asked.isFinished());
        QCOMPARE(openTasks(w.rig.dir), both);
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Done);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));

        // `pomo undo` is answered at once, like any command to the timer,
        // and the issue is opened again behind it.
        asked = sent("undo");
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Done);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // With a gh that fails, the answer is that it failed, and the issue
        // is still the open task and the current task it was.
        writeFile(w.gh.broken, "1");
        asked = sent("task --done");
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Failed);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, close}));
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(w.status(), QString("Couldn't close on GitHub: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));

        // A local task is marked done there and then, as ever, and GitHub
        // is told nothing of it.
        QVERIFY(w.control.handle("task Lecture 3"));
        asked = sent("task --done");
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Done);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.told().size(), 3);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatGitHubAnswersAfterACloseNeitherBringsTheIssueBackNorTakesItAwayAgain()
    {
        // Two issues, the first of which is marked done, and so closed.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
        QVERIFY(w.answered());
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QSignalSpy said(w.rig.backend.get(), &Backend::announced);
        // The task list shown again asks GitHub; what it holds once GitHub
        // has answered.
        const auto askedAgain = [&] {
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            return w.answered() ? w.names() : QStringList{"GitHub has not answered"};
        };

        // GitHub's search can go on naming an issue for a while after it
        // was closed. The answer still has the issue, beside one that is
        // new: the task marked done is not back.
        const QJsonObject settings = Gh::issue("acme/app", 13, "Tidy the settings");
        const QJsonObject docs = Gh::issue("acme/app", 14, "Write the docs");
        w.gh.assign({crash, meeting, settings});
        QCOMPARE(askedAgain(), (QStringList{"Write up the meeting", "Tidy the settings"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Write up the meeting", "Tidy the settings"}));

        // Then GitHub's answer has the closed issue no longer. Nothing is
        // left for that to take away: the task is done as it was, and no
        // word is said of it.
        w.gh.assign({meeting, settings, docs});
        const QStringList three{"Write up the meeting", "Tidy the settings", "Write the docs"};
        QCOMPARE(askedAgain(), three);
        QCOMPARE(said.count(), 0);

        // And when GitHub names it once more, so soon after the mark, it is
        // not back either: of an issue that was just marked done here, the
        // search is taken to be running behind. One that left by itself is
        // open again the moment GitHub gives it again.
        w.gh.assign({crash, meeting, settings, docs});
        QCOMPARE(askedAgain(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        QCOMPARE(said.count(), 0);

        // Ctrl+Z still takes the mark back, by opening the issue again, and
        // the one mark is all there is to take back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting", "Tidy the settings", "Write the docs"}));
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{"issue close https://github.com/acme/app/issues/12",
                                           "issue reopen https://github.com/acme/app/issues/12"}));
        QVERIFY(!w.rig.backend->canUndo());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueMarkedDoneHereAndOpenedAgainOnGitHubIsAnOpenTaskAgain()
    {
        // A local task and two issues. The first issue has a finished focus
        // session, and nothing is the current task.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        const QString close = "issue close https://github.com/acme/app/issues/12";
        auto first = std::make_unique<Window>([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        {
            Window &w = *first;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Return);
            QTest::keyClick(w.window, Qt::Key_Space);
            w.rig.pass(25 * 60000);
            QTest::keyClick(w.window, Qt::Key_Space);
            w.rig.pass(5 * 60000);
            QTest::keyClick(w.window, Qt::Key_N);
            QTest::keyClick(w.window, Qt::Key_T);
            const QStringList all{"Fix the crash on resume", "Lecture 3", "Write up the meeting"};
            QTRY_COMPARE(w.names(), all);
            QVERIFY(w.answered());

            // The local task is marked done, and then the issue, which
            // closes it on GitHub.
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
            QTest::keyClick(w.window, Qt::Key_Up);
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
            QCOMPARE(w.gh.told(), QStringList{close});
            QSignalSpy said(w.rig.backend.get(), &Backend::announced);
            const auto refreshed = [&] {
                QTest::keyClick(w.window, Qt::Key_F5);
                return w.answered() ? w.names() : QStringList{"GitHub has not answered"};
            };

            // A minute later GitHub's answer still names the issue: that is
            // its search running behind, and the task stays done.
            w.rig.pass(60000);
            QCOMPARE(refreshed(), QStringList{"Write up the meeting"});

            // Six minutes after the mark the search has long caught up. An
            // answer that names the issue now names an open issue: someone
            // opened it again on GitHub. It is a task again, the one it was,
            // with the session it had, and nothing is said of it.
            w.rig.pass(5 * 60000);
            QCOMPARE(refreshed(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
            QCOMPARE(w.marks(), (QStringList{"acme/app#12", "beka/notes#3"}));
            QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", ""}));
            QCOMPARE(openTasks(w.rig.dir), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
            QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
            QCOMPARE(said.count(), 0);

            // Its done mark is no longer there for Ctrl+Z to take back, and
            // GitHub is not told to open an issue that is open: Ctrl+Z is
            // for what was done before it, the local task's mark, and after
            // that there is nothing left to take back.
            QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
            QCOMPARE(w.status(), QString("Open again: Lecture 3"));
            QTRY_COMPARE(w.names(), all);
            QVERIFY(!w.rig.backend->canUndo());
            QCOMPARE(w.gh.told(), QStringList{close});

            // It is marked done once more, and Pomo is closed.
            QTest::keyClick(w.window, Qt::Key_Up);
            QTest::keyClick(w.window, Qt::Key_Up);
            QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
            QCOMPARE(w.gh.told(), (QStringList{close, close}));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // The Pomo that is opened after it goes by the time of the mark as
        // well. Opened at once, it is answered by a search that is still
        // behind, and the issue stays done.
        Window w([&](Rig &rig) { Gh(rig.dir).assign({crash, meeting}); }, &first->rig);
        first.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));

        // Six minutes later the answer is taken at its word: the issue is
        // open on GitHub, and an open task again, with what it took.
        w.rig.pass(6 * 60000);
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QCOMPARE(w.gh.told(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueWithoutAnAddressIsNamedToNoGh()
    {
        // gh closes the issue at the address it is given, and takes anything
        // that is no address for a number in the repository of the folder it
        // runs in. An issue that came without its address is so not closed:
        // gh is told nothing, and the task stays as it was.
        for (const QString &url : {QString(), QString("12"), QString("#12"), QString("acme/app#12"),
                                   QString("--repo=acme/app"), QString("github.com/acme/app/issues/12")}) {
            QJsonObject issue = Gh::issue("acme/app", 12, "Fix the crash on resume");
            issue.insert("url", url);
            Window w([&](Rig &rig) {
                switchGitHubOn(rig);
                Gh(rig.dir).assign({issue});
            });
            QVERIFY2(w.window, qPrintable(url));
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTRY_VERIFY2(w.names() == QStringList{"Fix the crash on resume"}, qPrintable(url));

            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_VERIFY2(w.status() == "Couldn't close on GitHub: Fix the crash on resume", qPrintable(url));
            QVERIFY2(w.gh.told().isEmpty(), qPrintable(url + ": " + w.gh.told().join(", ")));
            QVERIFY2(openTasks(w.rig.dir) == QStringList{"Fix the crash on resume"}, qPrintable(url));
            QVERIFY2(!w.rig.backend->canUndo(), qPrintable(url));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void anAnswerThatWasOnItsWayWhileAnIssueWasOpenedAgainDoesNotTakeItAway()
    {
        // Two issues. The first is the current task, and is marked done, and
        // so closed: what GitHub answers from here on has it no longer.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Write up the meeting"};
        QTRY_COMPARE(w.names(), both);
        QVERIFY(w.answered());
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        w.gh.assign({meeting});

        // The task list is shown again, which asks GitHub, and GitHub is
        // slow to answer. Meanwhile Ctrl+Z has the issue opened again, which
        // GitHub does at once: the task is back, and the current task again.
        writeFile(w.gh.searchHeld, "");
        const int calls = w.gh.said().size();
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.github->refreshing());
        QTRY_COMPARE(w.gh.said().size(), calls + 1);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(w.github->refreshing());
        QSignalSpy said(w.rig.backend.get(), &Backend::announced);

        // The answer that was on its way comes now. It was asked for while
        // the issue was closed, and has it not, which takes the issue away
        // from nobody: of an issue GitHub was told of meanwhile, that answer
        // knows nothing.
        QVERIFY(QFile::remove(w.gh.searchHeld));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), both);
        QCOMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(said.count(), 0);

        // GitHub's search can be as slow to name an issue that was opened
        // again as to drop one that was closed. An answer asked for a minute
        // later that still lacks the issue is that search, running behind,
        // and takes the issue away from nobody either.
        const auto askedAgain = [&] {
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            return w.answered() ? w.names() : QStringList{"GitHub has not answered"};
        };
        w.rig.pass(60000);
        QCOMPARE(askedAgain(), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(said.count(), 0);

        // Six minutes after it was opened again, an answer is taken at its
        // word. With the issue in it, the issue stays; without it, closed
        // on GitHub by someone else this time, the issue leaves the task
        // list as any does.
        w.rig.pass(5 * 60000);
        w.gh.assign({crash, meeting});
        QCOMPARE(askedAgain(), both);
        w.gh.assign({meeting});
        QCOMPARE(askedAgain(), QStringList{"Write up the meeting"});
        QCOMPARE(w.rig.backend->task(), QString());
        const QStringList told{"issue close https://github.com/acme/app/issues/12",
                               "issue reopen https://github.com/acme/app/issues/12"};
        QCOMPARE(w.gh.told(), told);

        // Its mark is no longer there for Ctrl+Shift+Z to put back: GitHub
        // is not told to close an issue that left the task list by itself.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!w.rig.backend->canRedo());
        QCOMPARE(said.count(), 0);
        QCOMPARE(w.gh.told(), told);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anAnswerThatComesWhileAnIssueIsBeingClosedLeavesItToBeMarkedDone()
    {
        // Two issues. X on the first: GitHub is told to close it, and gh is
        // slow to say that it has.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Write up the meeting"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names(), both);
        QVERIFY(w.answered());
        writeFile(w.gh.tellingHeld, "");
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.gh.told(), QStringList{close});
        QCOMPARE(w.status(), QString("Closing on GitHub: Fix the crash on resume"));

        // GitHub has closed it by then, and what it answers to F5 has the
        // issue no longer. That is not for the answer to act on: the issue
        // is being marked done, and is in the task list until it is.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.github->refreshing());
        QVERIFY(w.answered());
        QCOMPARE(w.names(), both);
        QCOMPARE(openTasks(w.rig.dir), both);

        // gh says that the issue is closed: the task is done by its user's
        // mark, said as ever, and the mark is there to take back.
        QVERIFY(QFile::remove(w.gh.tellingHeld));
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QVERIFY(w.rig.backend->canUndo());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

private:
    // Where a gh that Pomo finds by itself is found, in place of the real one.
    QTemporaryDir m_guard;

    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(PomoTests)
#include "pomo_tests.moc"
