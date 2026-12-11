#include "rig.h"

// What other programs hear from Pomo and tell it: the hooks, the commands
// over the control channel, and the state it publishes for the bar.
class ControlTests : public PomoTest {
    Q_OBJECT

private slots:
    void hooksHearWhatTheTimerDoes()
    {
        Rig rig;
        // A pomo hook in the hooks' folder, and a runner that notes what it
        // heard. What the hook holds doesn't matter: the runner is what is
        // started, and it is what runs the hook.
        const QString folder = rig.dir.filePath("hooks"), heard = rig.dir.filePath("heard");
        QVERIFY(QDir().mkpath(folder));
        script(folder + "/pomo", "exit 0\n");
        const QString runner = script(rig.dir.filePath("runner"), "echo \"$@\" >> '" + heard.toUtf8() + "'\n");
        Hooks hooks(rig.backend.get(), runner, folder);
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

    void withNoHookInTheFolderTheRunnerIsNeverStarted()
    {
        Rig rig;
        // Another of Omarchy's hooks in the folder, and none of Pomo's, and a
        // runner that notes each time it is started.
        const QString folder = rig.dir.filePath("hooks"), started = rig.dir.filePath("started");
        QVERIFY(QDir().mkpath(folder));
        script(folder + "/theme-set", "exit 0\n");
        const QString runner = script(rig.dir.filePath("runner"), "echo \"$@\" >> '" + started.toUtf8() + "'\n");
        Hooks hooks(rig.backend.get(), runner, folder);
        auto said = [&] { return readFile(started).split('\n', Qt::SkipEmptyParts); };

        // Started, paused, started again and run out.
        rig.backend->toggle();
        rig.backend->toggle();
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QTest::qWait(200);
        QVERIFY(!QFile::exists(started));

        // The folder is looked in at each event, so hooks put in pomo.d while
        // Pomo is open hear the next one.
        QVERIFY(QDir().mkpath(folder + "/pomo.d"));
        script(folder + "/pomo.d/music", "exit 0\n");
        rig.backend->toggle();
        QTRY_COMPARE(said(), QStringList{"pomo start short_break"});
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
};

QTEST_MAIN(ControlTests)
#include "control_tests.moc"
