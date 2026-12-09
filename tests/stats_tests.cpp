#include "rig.h"

// The stats by repository of what a Pomo saved in that directory, a line
// for each group in the order the stats give them, named the way
// `pomo stats --by-repository` names them: "acme/app: 2 sessions, 50 min".
static QStringList byRepository(const QTemporaryDir &dir)
{
    QStringList lines;
    for (const Stats::Group &group : Stats::byRepository(dir.path())) {
        const QString name = group.kind == Stats::Group::Repository ? group.name
                             : group.kind == Stats::Group::LocalTasks ? "(local tasks)" : "(no task)";
        lines << QString("%1: %2 %3, %4 min").arg(name).arg(group.sessions)
                     .arg(group.sessions == 1 ? "session" : "sessions").arg(group.minutes);
    }
    return lines;
}

// The stats, asked of their module the way the commands and the window ask:
// given the files a Pomo saved, what its finished focus sessions add up to.
class StatsTests : public PomoTest {
    Q_OBJECT

private slots:
    void theLocalTasksAreCountedTogetherAndNoTaskOnItsOwn()
    {
        Rig rig;
        // A new Pomo has no history, and nothing to count.
        QCOMPARE(byRepository(rig.dir), QStringList());

        // Two local tasks are one group, whatever each of them took.
        finish(rig, "Lecture 3", 2);
        finish(rig, "Problem set 1");
        QCOMPARE(byRepository(rig.dir), QStringList{"(local tasks): 3 sessions, 75 min"});

        // A session of no task is in a group of its own. This one is long,
        // and the most minutes come first, not the most sessions.
        rig.backend->setTask("");
        rig.backend->adjust(55);
        rig.backend->toggle();
        rig.pass(80 * 60000);
        QCOMPARE(byRepository(rig.dir),
                 (QStringList{"(no task): 1 session, 80 min", "(local tasks): 3 sessions, 75 min"}));
    }

    void anIssuesSessionsCountForItsRepository()
    {
        // Three issues assigned to me, in two repositories.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("acme/app", 15, "Draw the icon"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "acme/app#15", "home/notes#3"}));

        // Focus sessions for each of them, for a local task and for no
        // task. The two issues of one repository are counted together, under
        // its owner and name.
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Draw the icon");
        finish(w.rig, "Write up the meeting", 4);
        finish(w.rig, "Lecture 3", 2);
        finish(w.rig, "");
        QCOMPARE(byRepository(w.rig.dir),
                 (QStringList{"home/notes: 4 sessions, 100 min", "acme/app: 3 sessions, 75 min",
                              "(local tasks): 2 sessions, 50 min", "(no task): 1 session, 25 min"}));

        // Every session is in one group and no other: together they are
        // what the stats count for all time.
        const Stats::Counts counts = Stats::counts(w.rig.dir.path(), w.rig.now);
        QCOMPARE(counts.all, 10);
        QCOMPARE(counts.allMinutes, 250);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSessionFromBeforeTheTaskListCountsForTheLocalTasks()
    {
        Rig rig;
        finish(rig, "Lecture 3");
        rig.backend->setTask("");

        // Sessions as an older Pomo left them in the history, with a name
        // and no id: under the name a task was added under since, under a
        // name no task ever had, and under one that reads like an issue's
        // id and is a name all the same. The last is of no task.
        QFile history(rig.backend->historyFile());
        QVERIFY(history.open(QIODevice::Append));
        history.write("2026-03-08T10:00:00\t40\tLecture 3\n"
                      "2026-03-08T11:00:00\t50\tSeminar\n"
                      "2026-03-08T12:00:00\t10\tacme/app#12\n"
                      "2026-03-08T13:00:00\t30\n");
        history.close();
        QCOMPARE(byRepository(rig.dir),
                 (QStringList{"(local tasks): 4 sessions, 125 min", "(no task): 1 session, 30 min"}));
    }

    void aLocalTaskThatIsDoneOrRemovedStaysWithTheLocalTasks()
    {
        Rig rig;
        finish(rig, "Lecture 3", 2);
        const QString lecture = rig.backend->taskId();
        finish(rig, "Problem set 1");
        const QString problems = rig.backend->taskId();
        const QStringList counted{"(local tasks): 3 sessions, 75 min"};
        QCOMPARE(byRepository(rig.dir), counted);

        // One is marked done and the other removed. Both have left the task
        // list, and what they took is where it was.
        rig.backend->markDone(lecture);
        rig.backend->removeTask(problems);
        QCOMPARE(openTasks(rig.dir), QStringList());
        QCOMPARE(byRepository(rig.dir), counted);
    }

    void anIssueThatIsDoneGoneOrSetAsideStaysWithItsRepository()
    {
        // Focus sessions for three issues, in two repositories.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject icon = Gh::issue("acme/app", 15, "Draw the icon");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        auto first = std::make_unique<Window>([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, icon, meeting});
        });
        const QStringList counted{"acme/app: 3 sessions, 75 min", "home/notes: 2 sessions, 50 min"};
        {
            Window &w = *first;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "acme/app#15", "home/notes#3"}));
            QVERIFY(w.answered());
            finish(w.rig, "Write up the meeting", 2);
            finish(w.rig, "Draw the icon");
            finish(w.rig, "Fix the crash on resume", 2);
            QCOMPARE(byRepository(w.rig.dir), counted);

            // The current task, the first issue, is marked done, which
            // closes it on GitHub.
            QVERIFY(w.control.handle("task --done"));
            QTRY_COMPARE(openTasks(w.rig.dir), (QStringList{"Draw the icon", "Write up the meeting"}));
            QCOMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
            QCOMPARE(byRepository(w.rig.dir), counted);

            // The second is assigned to someone else: GitHub gives it no
            // longer, and with the next answer it is gone.
            w.gh.assign({meeting});
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(w.answered());
            QCOMPARE(openTasks(w.rig.dir), QStringList{"Write up the meeting"});
            QCOMPARE(byRepository(w.rig.dir), counted);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // The source is switched off in pomo.conf, and Pomo opened again:
        // the third is set aside, off the task list like the other two.
        Window w([](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=false\n");
        }, &first->rig);
        first.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(byRepository(w.rig.dir), counted);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSessionWhoseTaskTheTaskListLostCountsForTheRepositoryInItsId()
    {
        // Focus sessions for an issue and for a local task.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), QStringList{"acme/app#12"});
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Lecture 3");
        const QStringList counted{"acme/app: 2 sessions, 50 min", "(local tasks): 1 session, 25 min"};
        QCOMPARE(byRepository(w.rig.dir), counted);

        // The history on its own, as it is where the task list was lost. A
        // session's line still has the id of its task, and an issue's id is
        // made of its repository and its number: the sessions count where
        // they counted.
        QTemporaryDir alone;
        QVERIFY(QFile::copy(w.rig.backend->historyFile(), alone.filePath("history.log")));
        QCOMPARE(byRepository(alone), counted);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(StatsTests)
#include "stats_tests.moc"
