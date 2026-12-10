#include "rig.h"

// Sessions and their minutes as the tests here write them: "2 sessions, 50
// min".
static QString tally(int sessions, int minutes)
{
    return QString("%1 %2, %3 min").arg(sessions).arg(sessions == 1 ? "session" : "sessions").arg(minutes);
}

// A group with what it took, named the way `pomo stats --by-repository`
// names it: "acme/app: 2 sessions, 50 min".
static QString tally(const Stats::Group &group)
{
    const QString name = group.kind == Stats::Group::Repository ? group.name
                         : group.kind == Stats::Group::LocalTasks ? "(local tasks)" : "(no task)";
    return name + ": " + tally(group.sessions, group.minutes);
}

// The stats by repository of what a Pomo saved in that directory, a line
// for each group in the order the stats give them.
static QStringList byRepository(const QTemporaryDir &dir)
{
    QStringList lines;
    for (const Stats::Group &group : Stats::byRepository(dir.path()))
        lines << tally(group);
    return lines;
}

// The groups of a period with the tasks in each, of what a Pomo saved in that
// directory, asked at that moment: a line for each group as statsOf() has it,
// and under it a line for each of its tasks in the order the stats give them,
// indented, with its name, what it took and its share of the period's total,
// as in "  Fix the crash on resume: 2 sessions, 50 min, 40%".
static QStringList tasksOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    QStringList lines;
    for (const Stats::Group &group : stats.groups) {
        lines << QString("%1, %2%").arg(tally(group)).arg(stats.share(group.minutes));
        for (const Stats::TaskTotal &task : group.tasks)
            lines << QString("  %1: %2, %3%").arg(task.task, tally(task.sessions, task.minutes)).arg(stats.share(task.minutes));
    }
    return lines;
}

// The stats of a period of what a Pomo saved in that directory, asked at
// that moment: the total first, and then a line for each group in the order
// the stats give them, which ends with the group's share of the total.
static QStringList statsOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    QStringList lines{tally(stats.sessions, stats.minutes)};
    for (const Stats::Group &group : stats.groups)
        lines << QString("%1, %2%").arg(tally(group)).arg(stats.share(group.minutes));
    return lines;
}

static QStringList lastSevenDays(const QTemporaryDir &dir, qint64 now)
{
    return statsOf(Stats::LastSevenDays, dir, now);
}

static QStringList lastThirtyDays(const QTemporaryDir &dir, qint64 now)
{
    return statsOf(Stats::LastThirtyDays, dir, now);
}

static QStringList allTime(const QTemporaryDir &dir, qint64 now)
{
    return statsOf(Stats::AllTime, dir, now);
}

// The bars of a period of what a Pomo saved in that directory, asked at that
// moment: a line for each bar in the order the stats give them, with the day
// the bar begins on and its minutes, as in "2026-03-10: 50". A bar of more
// days than one says the day it ends on as well: "2026-03-04 to 2026-03-10:
// 50".
static QStringList barsOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    QStringList lines;
    for (const Stats::Bar &bar : Stats::summary(dir.path(), period, now).bars) {
        const QString days = bar.begins.toString(Qt::ISODate)
                             + (bar.ends == bar.begins ? QString() : " to " + bar.ends.toString(Qt::ISODate));
        lines << QString("%1: %2").arg(days).arg(bar.minutes);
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

    void theLastSevenDaysAreTodayAndTheSixDaysBefore()
    {
        Rig rig;
        // A new Pomo has no history: nothing in the last seven days.
        QCOMPARE(lastSevenDays(rig.dir, rig.now), QStringList{"0 sessions, 0 min"});

        // Two focus sessions on the 10th of March, one on the 16th and one,
        // of no task, on the 17th.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 6);
        finish(rig, "Problem set 1");
        daysLater(rig, 1);
        finish(rig, "");
        QCOMPARE(readFile(rig.backend->historyFile()).count('\n'), 4);

        // On the 10th the last seven days have that day's two.
        QCOMPARE(lastSevenDays(rig.dir, march(10, 23)),
                 (QStringList{"2 sessions, 50 min", "(local tasks): 2 sessions, 50 min, 100%"}));
        // The 16th is the last day that still has them: it is today, and
        // the 10th is the sixth day before it.
        QCOMPARE(lastSevenDays(rig.dir, march(16, 23)),
                 (QStringList{"3 sessions, 75 min", "(local tasks): 3 sessions, 75 min, 100%"}));
        // On the 17th they are a day too old.
        const QStringList without{"2 sessions, 50 min", "(local tasks): 1 session, 25 min, 50%",
                                  "(no task): 1 session, 25 min, 50%"};
        QCOMPARE(lastSevenDays(rig.dir, march(17, 23)), without);
        QCOMPARE(lastSevenDays(rig.dir, march(22, 23)), without);
        QCOMPARE(lastSevenDays(rig.dir, march(23, 23)),
                 (QStringList{"1 session, 25 min", "(no task): 1 session, 25 min, 100%"}));
        // After the 23rd nothing is left in them, though the history has
        // all four.
        QCOMPARE(lastSevenDays(rig.dir, march(24, 23)), QStringList{"0 sessions, 0 min"});
        QCOMPARE(Stats::counts(rig.dir.path(), march(24, 23)).all, 4);

        // The total is what `pomo stats` counts for the last seven days,
        // whichever day it is asked on.
        for (int day = 9; day <= 25; ++day) {
            const Stats::Counts counts = Stats::counts(rig.dir.path(), march(day, 12));
            QCOMPARE(lastSevenDays(rig.dir, march(day, 12)).first(), tally(counts.week, counts.weekMinutes));
        }
    }

    void aDayOfTheLastSevenTurnsAtFourInTheMorning()
    {
        // Two focus sessions late in the night of the 10th of March: one
        // ends five minutes before four, and still belongs to the 10th; the
        // other runs through the turn of the day, and belongs to the 11th.
        Rig rig;
        rig.sleep(march(11, 3, 30) - rig.now);
        finish(rig, "Lecture 3");
        finish(rig, "Problem set 1");
        const QStringList history = readFile(rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 2);
        QVERIFY(history[0].startsWith("2026-03-11T03:55:00"));
        QVERIFY(history[1].startsWith("2026-03-11T04:20:00"));
        const QString both = "2 sessions, 50 min", later = "1 session, 25 min", neither = "0 sessions, 0 min";
        QCOMPARE(lastSevenDays(rig.dir, rig.now).first(), both);

        // Until four in the morning of the 17th it is the 16th, whose last
        // seven days begin with the 10th.
        QCOMPARE(lastSevenDays(rig.dir, march(17, 3, 59)).first(), both);
        // At four the 17th begins, and the session of the 10th is too old.
        QCOMPARE(lastSevenDays(rig.dir, march(17, 4)).first(), later);
        // The one of the 11th is in them a day longer, to the minute.
        QCOMPARE(lastSevenDays(rig.dir, march(18, 3, 59)).first(), later);
        QCOMPARE(lastSevenDays(rig.dir, march(18, 4)).first(), neither);

        // And a day begins at four as well: before it, the session that
        // ended at twenty past four of the 11th is not of today yet.
        QCOMPARE(lastSevenDays(rig.dir, march(11, 3, 59)).first(), QString("1 session, 25 min"));
        QCOMPARE(lastSevenDays(rig.dir, march(11, 4)).first(), both);
    }

    void theLastThirtyDaysAreTodayAndTheTwentyNineDaysBefore()
    {
        Rig rig;
        // A new Pomo has no history: nothing in the last thirty days.
        QCOMPARE(lastThirtyDays(rig.dir, rig.now), QStringList{"0 sessions, 0 min"});

        // Two focus sessions on the 10th of March, one on the 11th and one,
        // of no task, on the 9th of April.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 1);
        finish(rig, "Problem set 1");
        daysLater(rig, 29);
        finish(rig, "");
        const QStringList history = readFile(rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 4);
        QVERIFY(history[2].startsWith("2026-03-11T"));
        QVERIFY(history[3].startsWith("2026-04-09T"));

        // On the 10th the last thirty days have that day's two, and from
        // the 11th on the three there are by then. The seven days let go of
        // them after a week, and the thirty keep them.
        QCOMPARE(lastThirtyDays(rig.dir, march(10, 23)),
                 (QStringList{"2 sessions, 50 min", "(local tasks): 2 sessions, 50 min, 100%"}));
        const QStringList three{"3 sessions, 75 min", "(local tasks): 3 sessions, 75 min, 100%"};
        QCOMPARE(lastThirtyDays(rig.dir, march(11, 23)), three);
        QCOMPARE(lastThirtyDays(rig.dir, march(18, 23)), three);
        QCOMPARE(lastSevenDays(rig.dir, march(18, 23)), QStringList{"0 sessions, 0 min"});
        // The 8th of April is the last day that still has the 10th of
        // March: it is today, and the 10th is the twenty-ninth day before
        // it.
        QCOMPARE(lastThirtyDays(rig.dir, april(8, 23)), three);
        // On the 9th the two of the 10th are a day too old. The one of the
        // 11th is in them for that day still, with the one of the 9th.
        QCOMPARE(lastThirtyDays(rig.dir, april(9, 23)),
                 (QStringList{"2 sessions, 50 min", "(local tasks): 1 session, 25 min, 50%",
                              "(no task): 1 session, 25 min, 50%"}));
        QCOMPARE(lastSevenDays(rig.dir, april(9, 23)),
                 (QStringList{"1 session, 25 min", "(no task): 1 session, 25 min, 100%"}));
        // From the 10th on only the last one is left, though the history
        // has all four.
        QCOMPARE(lastThirtyDays(rig.dir, april(10, 23)),
                 (QStringList{"1 session, 25 min", "(no task): 1 session, 25 min, 100%"}));
        QCOMPARE(Stats::counts(rig.dir.path(), april(10, 23)).all, 4);
    }

    void aDayOfTheLastThirtyTurnsAtFourInTheMorning()
    {
        // Two focus sessions late in the night of the 10th of March: one
        // ends five minutes before four, and still belongs to the 10th; the
        // other runs through the turn of the day, and belongs to the 11th.
        Rig rig;
        rig.sleep(march(11, 3, 30) - rig.now);
        finish(rig, "Lecture 3");
        finish(rig, "Problem set 1");
        const QStringList history = readFile(rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 2);
        QVERIFY(history[0].startsWith("2026-03-11T03:55:00"));
        QVERIFY(history[1].startsWith("2026-03-11T04:20:00"));
        const QString both = "2 sessions, 50 min", later = "1 session, 25 min", neither = "0 sessions, 0 min";

        // Until four in the morning of the 9th of April it is the 8th,
        // whose last thirty days begin with the 10th of March.
        QCOMPARE(lastThirtyDays(rig.dir, april(9, 3, 59)).first(), both);
        // At four the 9th begins, and the session of the 10th is too old.
        QCOMPARE(lastThirtyDays(rig.dir, april(9, 4)).first(), later);
        // The one of the 11th is in them a day longer, to the minute.
        QCOMPARE(lastThirtyDays(rig.dir, april(10, 3, 59)).first(), later);
        QCOMPARE(lastThirtyDays(rig.dir, april(10, 4)).first(), neither);
    }

    void allTimeIsEveryLineOfTheHistory()
    {
        Rig rig;
        // A new Pomo has no history: nothing in all time either.
        QCOMPARE(allTime(rig.dir, rig.now), QStringList{"0 sessions, 0 min"});

        // Two focus sessions on the 10th of March, one of no task forty
        // days later, and three more than a year after that.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 40);
        finish(rig, "");
        daysLater(rig, 400);
        finish(rig, "Problem set 1", 3);
        const QStringList history = readFile(rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 6);
        QVERIFY(history[2].startsWith("2026-04-19T"));
        QVERIFY(history[3].startsWith("2027-05-24T"));

        // All time has every one of them, however long ago it was, where
        // the last thirty days have the three of today.
        const QStringList all{"6 sessions, 150 min", "(local tasks): 5 sessions, 125 min, 83%",
                              "(no task): 1 session, 25 min, 17%"};
        QCOMPARE(allTime(rig.dir, rig.now), all);
        QCOMPARE(lastThirtyDays(rig.dir, rig.now),
                 (QStringList{"3 sessions, 75 min", "(local tasks): 3 sessions, 75 min, 100%"}));
        // The total is what `pomo stats` counts for all time, and the
        // groups are those of `pomo stats --by-repository`.
        const Stats::Counts counts = Stats::counts(rig.dir.path(), rig.now);
        QCOMPARE(all.first(), tally(counts.all, counts.allMinutes));
        QStringList groups;
        for (const QString &line : all.mid(1))
            groups << line.section(", ", 0, 1);
        QCOMPARE(groups, byRepository(rig.dir));

        // No day is too late for it either: the days go by, and one turns
        // at four, with nothing leaving all time.
        const QDateTime today = QDateTime::fromMSecsSinceEpoch(rig.now);
        const QDate tomorrow = today.date().addDays(1);
        QCOMPARE(allTime(rig.dir, QDateTime(tomorrow, QTime(3, 59)).toMSecsSinceEpoch()), all);
        QCOMPARE(allTime(rig.dir, QDateTime(tomorrow, QTime(4, 0)).toMSecsSinceEpoch()), all);
        QCOMPARE(allTime(rig.dir, today.addYears(10).toMSecsSinceEpoch()), all);
        // And where the clock was set back since, to a day before most of
        // the history was written, all time has all of it still. The days
        // that end with that day have only what is of them.
        QCOMPARE(allTime(rig.dir, march(10, 23)), all);
        QCOMPARE(lastThirtyDays(rig.dir, march(10, 23)),
                 (QStringList{"2 sessions, 50 min", "(local tasks): 2 sessions, 50 min, 100%"}));
    }

    void theLastSevenDaysShowWhatTheFocusWentToInThem()
    {
        // Two issues assigned to me, in two repositories.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "home/notes#3"}));

        // On the 10th of March most of the focus goes to the one
        // repository, and some to a local task.
        finish(w.rig, "Fix the crash on resume", 4);
        finish(w.rig, "Lecture 3");
        // Eight days later it goes to the other repository, to two local
        // tasks and, in one long session, to no task.
        daysLater(w.rig, 8);
        finish(w.rig, "Write up the meeting");
        finish(w.rig, "Lecture 3");
        finish(w.rig, "Problem set 1");
        w.rig.backend->setTask("");
        w.rig.backend->adjust(55);
        w.rig.backend->toggle();
        w.rig.pass(80 * 60000);

        // All time has all of it.
        QCOMPARE(byRepository(w.rig.dir),
                 (QStringList{"acme/app: 4 sessions, 100 min", "(no task): 1 session, 80 min",
                              "(local tasks): 3 sessions, 75 min", "home/notes: 1 session, 25 min"}));
        // The last seven days have the groups with a session in those days,
        // each with what it took in them, the most minutes first. A share
        // is a group's minutes out of the total's, as a whole percent.
        QCOMPARE(lastSevenDays(w.rig.dir, w.rig.now),
                 (QStringList{"4 sessions, 155 min", "(no task): 1 session, 80 min, 52%",
                              "(local tasks): 2 sessions, 50 min, 32%", "home/notes: 1 session, 25 min, 16%"}));
        // Asked on the 10th, they were these.
        QCOMPARE(lastSevenDays(w.rig.dir, march(10, 23)),
                 (QStringList{"5 sessions, 125 min", "acme/app: 4 sessions, 100 min, 80%",
                              "(local tasks): 1 session, 25 min, 20%"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aShareIsAWholePercentAndTheSharesNeedNotAddUpToAHundred()
    {
        // Three groups of one session each: a third of the total is 33%.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), QStringList{"acme/app#12"});
        finish(w.rig, "Fix the crash on resume");
        finish(w.rig, "Lecture 3");
        finish(w.rig, "");
        QCOMPARE(lastSevenDays(w.rig.dir, w.rig.now),
                 (QStringList{"3 sessions, 75 min", "acme/app: 1 session, 25 min, 33%",
                              "(local tasks): 1 session, 25 min, 33%", "(no task): 1 session, 25 min, 33%"}));

        // A longer one for the local task: 55 of 105 minutes are 52%, and
        // 25 are 24%.
        w.rig.backend->setTask("Lecture 3");
        w.rig.backend->adjust(5);
        w.rig.backend->toggle();
        w.rig.pass(30 * 60000);
        QCOMPARE(lastSevenDays(w.rig.dir, w.rig.now),
                 (QStringList{"4 sessions, 105 min", "(local tasks): 2 sessions, 55 min, 52%",
                              "acme/app: 1 session, 25 min, 24%", "(no task): 1 session, 25 min, 24%"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLastSevenDaysHaveABarForEachDayWithTodayLast()
    {
        Rig rig;
        // A new Pomo has no history. The last seven days have their seven
        // bars all the same, one for each day up to today, the 10th of
        // March, with nothing in any.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"2026-03-04: 0", "2026-03-05: 0", "2026-03-06: 0", "2026-03-07: 0", "2026-03-08: 0",
                              "2026-03-09: 0", "2026-03-10: 0"}));

        // Two focus sessions on the 10th, one on the 12th, and a long one
        // of no task on the 16th.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 2);
        finish(rig, "Problem set 1");
        daysLater(rig, 4);
        rig.backend->setTask("");
        rig.backend->adjust(55);
        rig.backend->toggle();
        rig.pass(80 * 60000);
        QCOMPARE(readFile(rig.backend->historyFile()).count('\n'), 4);

        // On the 16th each of those days has its minutes, whatever task
        // they were for, and a day with no session is a bar all the same,
        // with nothing in it. Today is the last bar.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"2026-03-10: 50", "2026-03-11: 0", "2026-03-12: 25", "2026-03-13: 0", "2026-03-14: 0",
                              "2026-03-15: 0", "2026-03-16: 80"}));
        // A day later the 10th has no bar any more, and the others have
        // moved up a place.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, march(17, 12)),
                 (QStringList{"2026-03-11: 0", "2026-03-12: 25", "2026-03-13: 0", "2026-03-14: 0", "2026-03-15: 0",
                              "2026-03-16: 80", "2026-03-17: 0"}));
        // The bars add up to the total of the period, whichever day they
        // are asked on.
        for (int day = 9; day <= 24; ++day) {
            const Stats::Summary stats = Stats::summary(rig.dir.path(), Stats::LastSevenDays, march(day, 12));
            QCOMPARE(stats.bars.size(), 7);
            int minutes = 0;
            for (const Stats::Bar &bar : stats.bars)
                minutes += bar.minutes;
            QCOMPARE(minutes, stats.minutes);
        }
    }

    void theLastThirtyDaysHaveABarForEachDayWithTodayLast()
    {
        // Two focus sessions on the 10th of March, one on the 11th, and one
        // of no task on the 9th of April.
        Rig rig;
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 1);
        finish(rig, "Problem set 1");
        daysLater(rig, 29);
        finish(rig, "");
        QCOMPARE(readFile(rig.backend->historyFile()).count('\n'), 4);

        // On the 9th of April the thirty days begin with the 11th of
        // March: a bar each, today the last, with the minutes of the two
        // days that have them and nothing in the twenty-eight between.
        QStringList bars;
        for (QDate day(2026, 3, 11); day <= QDate(2026, 4, 9); day = day.addDays(1))
            bars << day.toString(Qt::ISODate) + ": 0";
        bars.first() = "2026-03-11: 25";
        bars.last() = "2026-04-09: 25";
        QCOMPARE(bars.size(), 30);
        QCOMPARE(barsOf(Stats::LastThirtyDays, rig.dir, rig.now), bars);

        // A day before, the 10th of March was their first day, with its
        // two sessions, and the 8th of April the last, with none.
        bars.prepend("2026-03-10: 50");
        bars.removeLast();
        bars.last() = "2026-04-08: 0";
        QCOMPARE(barsOf(Stats::LastThirtyDays, rig.dir, april(8, 23)), bars);
    }

    void aSessionsBarIsTheDayItsEndBelongsToWhichTurnsAtFour()
    {
        // Two focus sessions late in the night of the 10th of March: one
        // ends five minutes before four, and belongs to the 10th; the other
        // runs through the turn of the day, and belongs to the 11th.
        Rig rig;
        rig.sleep(march(11, 3, 30) - rig.now);
        finish(rig, "Lecture 3");
        finish(rig, "Problem set 1");
        const QStringList history = readFile(rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 2);
        QVERIFY(history[0].startsWith("2026-03-11T03:55:00"));
        QVERIFY(history[1].startsWith("2026-03-11T04:20:00"));
        const QStringList week{"2026-03-05: 0", "2026-03-06: 0", "2026-03-07: 0", "2026-03-08: 0",
                               "2026-03-09: 0", "2026-03-10: 25", "2026-03-11: 25"};
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, rig.now), week);

        // Until four in the morning of the 12th it is the 11th, whose bar
        // is the last.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, march(12, 3, 59)), week);
        // At four the 12th begins, and the bars move on by a day.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, march(12, 4)),
                 (QStringList{"2026-03-06: 0", "2026-03-07: 0", "2026-03-08: 0", "2026-03-09: 0", "2026-03-10: 25",
                              "2026-03-11: 25", "2026-03-12: 0"}));
        // Asked before four on the 11th, it was the 10th still: the one
        // that ended at twenty past four was of a day to come, in no bar.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, march(11, 3, 59)),
                 (QStringList{"2026-03-04: 0", "2026-03-05: 0", "2026-03-06: 0", "2026-03-07: 0", "2026-03-08: 0",
                              "2026-03-09: 0", "2026-03-10: 25"}));
        // The thirty days put each in the same day's bar.
        const QStringList thirty = barsOf(Stats::LastThirtyDays, rig.dir, rig.now);
        QCOMPARE(thirty.size(), 30);
        QCOMPARE(thirty.mid(27), (QStringList{"2026-03-09: 0", "2026-03-10: 25", "2026-03-11: 25"}));
    }

    void allTimeHasABarForEverySevenDaysFromTheSevenOfTheEarliestSession()
    {
        Rig rig;
        // A new Pomo has no history. All time has one bar, the seven days
        // that end today, the 10th of March, with nothing in it.
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, rig.now), QStringList{"2026-03-04 to 2026-03-10: 0"});

        // Two focus sessions on the 10th of March, one of no task on the
        // 30th, and three on the 8th of April.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 20);
        finish(rig, "");
        daysLater(rig, 9);
        finish(rig, "Problem set 1", 3);
        QCOMPARE(readFile(rig.backend->historyFile()).count('\n'), 6);

        // On the 8th of April the sevens are counted back from today, and
        // begin with the one the 10th of March is in. A seven with no
        // session is a bar all the same, with nothing in it.
        const QStringList eighth{"2026-03-05 to 2026-03-11: 50", "2026-03-12 to 2026-03-18: 0",
                                 "2026-03-19 to 2026-03-25: 0", "2026-03-26 to 2026-04-01: 25",
                                 "2026-04-02 to 2026-04-08: 75"};
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, rig.now), eighth);
        // The last bar is the last seven days, as their total has it.
        QCOMPARE(lastSevenDays(rig.dir, rig.now).first(), QString("3 sessions, 75 min"));

        // Each day the sevens move on by a day. On the 13th the earliest
        // session is the first day of the first seven, and until four in
        // the morning of the 14th it is the 13th still.
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, april(9, 12)),
                 (QStringList{"2026-03-06 to 2026-03-12: 50", "2026-03-13 to 2026-03-19: 0",
                              "2026-03-20 to 2026-03-26: 0", "2026-03-27 to 2026-04-02: 25",
                              "2026-04-03 to 2026-04-09: 75"}));
        const QStringList thirteenth{"2026-03-10 to 2026-03-16: 50", "2026-03-17 to 2026-03-23: 0",
                                     "2026-03-24 to 2026-03-30: 25", "2026-03-31 to 2026-04-06: 0",
                                     "2026-04-07 to 2026-04-13: 75"};
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, april(13, 12)), thirteenth);
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, april(14, 3, 59)), thirteenth);
        // At four the 14th begins: a seven that begins on the 11th of March
        // has not got the 10th, and a sixth bar begins the sevens.
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, april(14, 4)),
                 (QStringList{"2026-03-04 to 2026-03-10: 50", "2026-03-11 to 2026-03-17: 0",
                              "2026-03-18 to 2026-03-24: 0", "2026-03-25 to 2026-03-31: 25",
                              "2026-04-01 to 2026-04-07: 0", "2026-04-08 to 2026-04-14: 75"}));

        // Where the clock was set back since, to the 10th of March, the
        // bars end with that day: the sessions of the days after it are in
        // none, though all time counts them in its total.
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, march(10, 23)), QStringList{"2026-03-04 to 2026-03-10: 50"});
        QCOMPARE(allTime(rig.dir, march(10, 23)).first(), QString("6 sessions, 150 min"));
    }

    void aGroupHasTheTasksOfThePeriodInItTheMostMinutesFirst()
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

        // On the 10th of March three focus sessions for an issue. Ten days
        // later two for another issue of its repository, four for the issue
        // of the other, two for a local task and one for another, and one of
        // no task.
        finish(w.rig, "Draw the icon", 3);
        daysLater(w.rig, 10);
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Lecture 3");
        finish(w.rig, "Write up the meeting", 4);
        finish(w.rig, "Problem set 1", 2);
        finish(w.rig, "");

        // Each group has its tasks, the most minutes first, with what each
        // took and its share of the whole period. No task has none.
        QCOMPARE(tasksOf(Stats::LastSevenDays, w.rig.dir, w.rig.now),
                 (QStringList{"home/notes: 4 sessions, 100 min, 40%", "  Write up the meeting: 4 sessions, 100 min, 40%",
                              "(local tasks): 3 sessions, 75 min, 30%", "  Problem set 1: 2 sessions, 50 min, 20%",
                              "  Lecture 3: 1 session, 25 min, 10%",
                              "acme/app: 2 sessions, 50 min, 20%", "  Fix the crash on resume: 2 sessions, 50 min, 20%",
                              "(no task): 1 session, 25 min, 10%"}));
        // A task with no session in the period is not among them: all time
        // has the issue of ten days ago, and first in its repository.
        QCOMPARE(tasksOf(Stats::AllTime, w.rig.dir, w.rig.now),
                 (QStringList{"acme/app: 5 sessions, 125 min, 38%", "  Draw the icon: 3 sessions, 75 min, 23%",
                              "  Fix the crash on resume: 2 sessions, 50 min, 15%",
                              "home/notes: 4 sessions, 100 min, 31%", "  Write up the meeting: 4 sessions, 100 min, 31%",
                              "(local tasks): 3 sessions, 75 min, 23%", "  Problem set 1: 2 sessions, 50 min, 15%",
                              "  Lecture 3: 1 session, 25 min, 8%",
                              "(no task): 1 session, 25 min, 8%"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskInItsGroupGoesByTheNameItHasNow()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), QStringList{"acme/app#12"});
        QVERIFY(w.answered());

        // Two focus sessions for an issue and two for a local task. The
        // local task is renamed in Pomo, and has one more session under its
        // new name; the issue is given another title on GitHub, which the
        // next refresh brings.
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Lecture 3", 2);
        QCOMPARE(w.rig.backend->renameTask(w.rig.backend->taskId(), "Lecture 3: inverses"), w.rig.backend->taskId());
        finish(w.rig, "Lecture 3: inverses");
        w.gh.assign({Gh::issue("acme/app", 12, "Fix the crash when the lid opens")});
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.answered());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3: inverses", "Fix the crash when the lid opens"}));

        // Each is one task in its group, under the name it has now.
        QCOMPARE(tasksOf(Stats::LastSevenDays, w.rig.dir, w.rig.now),
                 (QStringList{"(local tasks): 3 sessions, 75 min, 60%", "  Lecture 3: inverses: 3 sessions, 75 min, 60%",
                              "acme/app: 2 sessions, 50 min, 40%",
                              "  Fix the crash when the lid opens: 2 sessions, 50 min, 40%"}));

        // The history on its own, as it is where the task list was lost: a
        // task is one still, by its id, and keeps the name its last session
        // was written with. The issue's were written under its old title.
        QTemporaryDir alone;
        QVERIFY(QFile::copy(w.rig.backend->historyFile(), alone.filePath("history.log")));
        QCOMPARE(tasksOf(Stats::LastSevenDays, alone, w.rig.now),
                 (QStringList{"(local tasks): 3 sessions, 75 min, 60%", "  Lecture 3: inverses: 3 sessions, 75 min, 60%",
                              "acme/app: 2 sessions, 50 min, 40%", "  Fix the crash on resume: 2 sessions, 50 min, 40%"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTasksThatAreDoneRemovedOrGoneStayInTheirGroupsWithTheirSessions()
    {
        // Focus sessions for three issues, in two repositories, and for two
        // local tasks.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("acme/app", 15, "Draw the icon"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "acme/app#15", "home/notes#3"}));
        QVERIFY(w.answered());
        finish(w.rig, "Lecture 3", 3);
        const QString lecture = w.rig.backend->taskId();
        finish(w.rig, "Problem set 1");
        const QString problems = w.rig.backend->taskId();
        finish(w.rig, "Write up the meeting");
        finish(w.rig, "Draw the icon", 2);
        finish(w.rig, "Fix the crash on resume", 3);
        const QStringList counted{"acme/app: 5 sessions, 125 min, 50%", "  Fix the crash on resume: 3 sessions, 75 min, 30%",
                                  "  Draw the icon: 2 sessions, 50 min, 20%",
                                  "(local tasks): 4 sessions, 100 min, 40%", "  Lecture 3: 3 sessions, 75 min, 30%",
                                  "  Problem set 1: 1 session, 25 min, 10%",
                                  "home/notes: 1 session, 25 min, 10%", "  Write up the meeting: 1 session, 25 min, 10%"};
        QCOMPARE(tasksOf(Stats::LastSevenDays, w.rig.dir, w.rig.now), counted);

        // One local task is marked done and the other removed. The current
        // task, an issue, is marked done, which closes it on GitHub, and
        // another is assigned to someone else, and gone with the next
        // answer. Only the third is left in the task list.
        w.rig.backend->markDone(lecture);
        w.rig.backend->removeTask(problems);
        QVERIFY(w.control.handle("task --done"));
        QTRY_COMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        w.gh.assign({Gh::issue("home/notes", 3, "Write up the meeting")});
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.answered());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Write up the meeting"});

        // Each of them is in its group still, with its sessions.
        QCOMPARE(tasksOf(Stats::LastSevenDays, w.rig.dir, w.rig.now), counted);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(StatsTests)
#include "stats_tests.moc"
