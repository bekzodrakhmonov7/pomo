#include <QDir>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include <QtConcurrent>
#include <memory>

#include "alarm.h"
#include "backend.h"
#include "control.h"
#include <QJsonDocument>
#include <QJsonObject>
#include "quiet.h"
#include "theme.h"
#include "translator.h"

// A fake clock and notifier, so a 25-minute phase passes instantly.
struct Rig {
    QTemporaryDir dir;
    qint64 now = 1000000;
    QStringList notes;
    bool notifierWorks = true;
    std::function<void()> onNote;
    std::unique_ptr<Backend> backend;
    Rig() {
        backend = std::make_unique<Backend>(dir.filePath("pomo.conf"), [this] { return now; },
            [this](const QString &title, const QString &) {
                if (onNote)
                    onNote();
                notes << title;
                return notifierWorks;
            });
    }
    void pass(qint64 ms) { now += ms; backend->tick(); }

    // A new Pomo started on the same files and clock.
    struct Reopen : std::unique_ptr<Backend> {
        explicit Reopen(Rig &rig)
            : std::unique_ptr<Backend>(std::make_unique<Backend>(rig.dir.filePath("pomo.conf"),
                  [&rig] { return rig.now; },
                  [&rig](const QString &title, const QString &) { rig.notes << title; return true; })) {}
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

// The real Main.qml on a Rig's timer, with a theme and a language of its own
// rather than the desktop's, collecting anything the QML warns about.
struct Window {
    Rig rig;
    Translator translator{rig.dir.filePath("language"), ":/i18n"};
    Theme theme{rig.dir.path()};
    Alarm alarm{rig.backend.get(), "true"};
    Quiet quiet{rig.backend.get(), "true"};
    QStringList warnings;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;
    Window() {
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", rig.backend.get());
        engine.rootContext()->setContextProperty("alarm", &alarm);
        engine.rootContext()->setContextProperty("quiet", &quiet);
        engine.load(QUrl("qrc:/Main.qml"));
        window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    }

    // The line at the bottom of the window.
    QString status() const {
        const QObject *label = window->findChild<QObject *>("status");
        return label ? label->property("text").toString() : QString();
    }
};

class PomoTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle("Material");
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
        rig.backend->adjust(-100);
        QCOMPARE(rig.backend->total(), 60);
        QCOMPARE(rig.backend->remaining(), 1);

        Backend reopened(rig.dir.filePath("pomo.conf"), [] { return qint64(0); }, [](auto &, auto &) { return true; });
        QCOMPARE(reopened.lengthMinutes(Backend::Focus), 1);
        QCOMPARE(reopened.remaining(), 60);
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
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsTheTerminalBackground()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\naccent = \"#112233\"\nbackground = \"#fafafa\"\nforeground = \"#222222\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.background(), QString("#fafafa"));
        QCOMPARE(theme.foreground(), QString("#222222"));
        QVERIFY(!theme.dark());

        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#0c0b0c\"\n");
        QTRY_COMPARE(theme.background(), QString("#0c0b0c"));
        QVERIFY(theme.dark());
    }

    void themeFallsBackToADarkBackground()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.background(), QString("#0e0e10"));
        QVERIFY(theme.dark());
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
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

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

    void theWindowSaysWhenNotificationsAreSilenced()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));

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

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(PomoTests)
#include "pomo_tests.moc"
