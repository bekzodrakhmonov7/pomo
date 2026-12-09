#include "rig.h"

// The task list without the window: what pomo task and Pomo's files say of
// the tasks, whose the finished focus sessions are, and what done and
// removed keep.
class TaskListTests : public PomoTest {
    Q_OBJECT

private slots:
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
};

QTEST_MAIN(TaskListTests)
#include "tasklist_tests.moc"
