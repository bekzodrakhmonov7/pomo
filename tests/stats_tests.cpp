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

// How long the row of each group and of each of its tasks is in a period,
// of what a Pomo saved in that directory, asked at that moment: a line for
// each in the order the stats give them, a task's indented, with its length
// in hundredths, as in "  Lecture 3: 50".
static QStringList lengthsOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    const auto hundredths = [&](int minutes) { return QString::number(qRound(100 * stats.length(minutes))); };
    QStringList lines;
    for (const Stats::Group &group : stats.groups) {
        lines << tally(group).section(':', 0, 0) + ": " + hundredths(group.minutes);
        for (const Stats::TaskTotal &task : group.tasks)
            lines << "  " + task.task + ": " + hundredths(task.minutes);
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

// The days of a bar: the one it is of, as in "2026-03-10", or the first and
// the last of a bar of more days than one, "2026-03-04 to 2026-03-10".
static QString daysIn(const Stats::Bar &bar)
{
    return bar.begins.toString(Qt::ISODate) + (bar.ends == bar.begins ? QString() : " to " + bar.ends.toString(Qt::ISODate));
}

// The bars of a period of what a Pomo saved in that directory, asked at that
// moment: a line for each bar in the order the stats give them, with its days
// and its minutes, as in "2026-03-10: 50" or "2026-03-04 to 2026-03-10: 50".
static QStringList barsOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    QStringList lines;
    for (const Stats::Bar &bar : Stats::summary(dir.path(), period, now).bars)
        lines << QString("%1: %2").arg(daysIn(bar)).arg(bar.minutes);
    return lines;
}

// The same bars with their sessions as well: "2026-03-10: 2 sessions, 50
// min".
static QStringList barsWithSessionsOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    QStringList lines;
    for (const Stats::Bar &bar : Stats::summary(dir.path(), period, now).bars)
        lines << QString("%1: %2").arg(bar.begins.toString(Qt::ISODate), tally(bar.sessions, bar.minutes));
    return lines;
}

// How many of the bars of a period had any focus, of what a Pomo saved in
// that directory, asked at that moment, and how many bars the period has:
// "3 of 7".
static QString barsWithFocusOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    return QString("%1 of %2").arg(stats.barsWithFocus).arg(stats.barsInPeriod);
}

// What each group and each of its tasks took in each bar of a period, of
// what a Pomo saved in that directory, asked at that moment: a line for each
// in the order the stats give them, a task's indented, with the minutes of
// each bar, the first day's first, as in "  Lecture 3: 50 0 0 75".
static QStringList barsByGroupOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    const auto minutes = [](const QVector<int> &bars) {
        QStringList each;
        for (const int bar : bars)
            each << QString::number(bar);
        return each.join(' ');
    };
    QStringList lines;
    for (const Stats::Group &group : Stats::summary(dir.path(), period, now).groups) {
        lines << tally(group).section(':', 0, 0) + ": " + minutes(group.bars);
        for (const Stats::TaskTotal &task : group.tasks)
            lines << "  " + task.task + ": " + minutes(task.bars);
    }
    return lines;
}

// The lengths of some bars in hundredths, the earliest first. Bars of one
// length side by side are written once, with how many of them there are:
// "0×13 100×60".
static QString inRuns(const QVector<double> &lengths)
{
    QList<int> hundredths;
    for (const double length : lengths)
        hundredths << qRound(100 * length);
    QStringList runs;
    for (qsizetype bar = 0, next = 0; bar < hundredths.size(); bar = next) {
        for (next = bar + 1; next < hundredths.size() && hundredths.at(next) == hundredths.at(bar); ++next) {}
        runs << QString::number(hundredths.at(bar)) + (next - bar > 1 ? QString("×%1").arg(next - bar) : QString());
    }
    return runs.join(' ');
}

// What the chart of a period shows of what a Pomo saved in that directory,
// asked at that moment, where it has room for `room` bars: how many bars are
// in sight and the days they run over, the length of each as inRuns() writes
// them, the tallest with its days and its minutes, and the length the line
// across them stands at, in hundredths: {"7 bars, 2026-03-10 to 2026-03-16",
// "100 0 50 0 100 0×2", "tallest 2026-03-14: 50", "average 36"}. Where no bar
// is the tallest, "no tallest".
static QStringList chartOf(Stats::Period period, const QTemporaryDir &dir, qint64 now, int room)
{
    const Stats::InSight sight = Stats::summary(dir.path(), period, now).inSight(room, 0);
    QString bars = QString("%1 %2").arg(sight.bars.size()).arg(sight.bars.size() == 1 ? "bar" : "bars");
    if (!sight.bars.isEmpty())
        bars += QString(", %1 to %2").arg(sight.bars.first().begins.toString(Qt::ISODate),
                                          sight.bars.last().ends.toString(Qt::ISODate));
    QVector<double> lengths;
    QStringList tallest;
    for (const Stats::InSight::Bar &bar : sight.bars) {
        lengths << bar.length;
        if (bar.tallest)
            tallest << QString("%1: %2").arg(daysIn(bar)).arg(bar.minutes);
    }
    return {bars, inRuns(lengths), tallest.isEmpty() ? QString("no tallest") : "tallest " + tallest.join(", "),
            QString("average %1").arg(qRound(100 * sight.averageLength))};
}

// Which of the period's bars a chart has in sight where it has room for
// `room` bars, of what a Pomo saved in that directory, asked at that moment:
// a line for each bar in sight, the earliest first, with the place it says
// it has among the period's bars, the first of those being 0, and the days
// and the minutes of the period's bar at that place, as in "119: 2026-03-04
// to 2026-03-10: 25". A bar in sight that isn't that bar has its own days
// and minutes after "but".
static QStringList placesOf(Stats::Period period, const QTemporaryDir &dir, qint64 now, int room)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    const auto said = [](const Stats::Bar &bar) { return QString("%1: %2").arg(daysIn(bar)).arg(bar.minutes); };
    QStringList lines;
    for (const Stats::InSight::Bar &bar : stats.inSight(room, 0).bars) {
        const QString there = said(stats.bars.value(bar.place));
        lines << QString("%1: %2").arg(bar.place).arg(there) + (said(bar) == there ? QString() : " but " + said(bar));
    }
    return lines;
}

// The sparks of a period, of what a Pomo saved in that directory, asked at
// that moment, where a chart has room for `room` bars and a spark for
// `sparkRoom`: a line for each group and each of its tasks in the order the
// stats give them, a task's indented, with the lengths of the bars of its
// spark as inRuns() writes them: "  Lecture 3: 0×13 100×60".
static QStringList sparksOf(Stats::Period period, const QTemporaryDir &dir, qint64 now, int room, int sparkRoom)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    const Stats::InSight sight = stats.inSight(room, sparkRoom);
    const auto lengths = [&](const QVector<int> &minutes) { return inRuns(sight.spark(minutes)); };
    QStringList lines;
    for (const Stats::Group &group : stats.groups) {
        lines << tally(group).section(':', 0, 0) + ": " + lengths(group.bars);
        for (const Stats::TaskTotal &task : group.tasks)
            lines << "  " + task.task + ": " + lengths(task.bars);
    }
    return lines;
}

// When the focus of a period was, of what a Pomo saved in that directory,
// asked at that moment: a line for each hour that has minutes on a day of
// the week, in the order the stats give the hours, with the day, the hour
// of the clock and the minutes, as in "Tue 12:00: 40".
static QStringList hoursOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    static const QStringList weekdays{"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    QStringList lines;
    for (const Stats::Hour &hour : Stats::summary(dir.path(), period, now).hours) {
        for (int weekday = 0; weekday < 7; ++weekday) {
            if (hour.minutes.at(weekday) > 0)
                lines << QString("%1 %2:00: %3").arg(weekdays.at(weekday)).arg(hour.clock).arg(hour.minutes.at(weekday));
        }
    }
    return lines;
}

// The hours a period's grid shows, of what a Pomo saved in that directory,
// asked at that moment: each by the hour of the clock it begins at, in the
// order the stats give them.
static QList<int> clocksOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    QList<int> clocks;
    for (const Stats::Hour &hour : Stats::summary(dir.path(), period, now).hours)
        clocks << hour.clock;
    return clocks;
}

// How each hour a period's grid shows measures up, of what a Pomo saved in
// that directory, asked at that moment: a line for each hour with a length
// or a strength, in the order the stats give the hours, with the hour of
// the clock, its length and then its strength on each day that has one, in
// hundredths, as in "12:00: 100, Tue 50, Wed 50".
static QStringList measuresOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    static const QStringList weekdays{"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    const auto hundredths = [](double share) { return QString::number(qRound(100 * share)); };
    QStringList lines;
    for (const Stats::Hour &hour : Stats::summary(dir.path(), period, now).hours) {
        QStringList measures{QString("%1:00: %2").arg(hour.clock).arg(hundredths(hour.length))};
        for (int weekday = 0; weekday < 7; ++weekday) {
            if (hour.strengths.at(weekday) != 0)
                measures << weekdays.at(weekday) + " " + hundredths(hour.strengths.at(weekday));
        }
        if (hour.length != 0 || measures.size() > 1)
            lines << measures.join(", ");
    }
    return lines;
}

// The two busiest hours of a period, as the hours of the clock they run
// from and to, and their minutes: "12:00 to 14:00: 50". Nothing where no
// hour has any.
static QString busiestOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    const Stats::Summary stats = Stats::summary(dir.path(), period, now);
    if (stats.busiestClock < 0)
        return {};
    const int from = stats.busiestClock;
    return QString("%1:00 to %2:00: %3").arg(from).arg((from + 2) % 24).arg(stats.busiestMinutes);
}

// The hours of a period that are marked as the two busiest, of what a Pomo
// saved in that directory, asked at that moment: each by the hour of the
// clock it begins at, in the order the stats give the hours.
static QList<int> markedOf(Stats::Period period, const QTemporaryDir &dir, qint64 now)
{
    QList<int> marked;
    for (const Stats::Hour &hour : Stats::summary(dir.path(), period, now).hours) {
        if (hour.busiest)
            marked << hour.clock;
    }
    return marked;
}

// A history longer than a window has room for: a focus session of 25
// minutes for a local task every seven days, for a hundred and twenty
// sevens up to the rig's today, the 10th of March 2026, more than two years;
// none in the twenty sevens from sixty sevens ago to seventy-nine. All time
// has a bar for each of the sevens: forty with focus, twenty without and
// sixty with.
static void aHundredAndTwentySevens(Rig &rig)
{
    QByteArray history;
    for (int seven = 119; seven >= 0; --seven) {
        if (seven < 60 || seven >= 80)
            history += QString("%1T12:00:00\t25\tLecture 3\n")
                           .arg(QDate(2026, 3, 10).addDays(-7 * seven).toString(Qt::ISODate))
                           .toUtf8();
    }
    writeHistory(rig, history);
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

    void aLengthIsTheMinutesAsAShareOfTheMostAndNothingAgainstNothing()
    {
        // The most is as long as anything gets, 1, a quarter of it a
        // quarter as long, and no minutes no length.
        QCOMPARE(Stats::lengthOf(100, 100), 1.0);
        QCOMPARE(Stats::lengthOf(25, 100), 0.25);
        QCOMPARE(Stats::lengthOf(0, 100), 0.0);
        // Where the most is 0, as where nothing has any minutes, there is
        // nothing to measure against, and the length is 0.
        QCOMPARE(Stats::lengthOf(0, 0), 0.0);
    }

    void theGroupsAndTheirTasksAreMeasuredAgainstTheLongestGroup()
    {
        // A new Pomo has no group to measure against: a length is 0.
        Rig rig;
        QCOMPARE(Stats::summary(rig.dir.path(), Stats::LastSevenDays, rig.now).length(0), 0.0);

        // Four focus sessions of no task on the 10th of March, two for a
        // local task and one for another; and on the 9th, two for the
        // issues of a repository, of 30 minutes and of 20.
        finish(rig, "", 4);
        finish(rig, "Lecture 3", 2);
        finish(rig, "Problem set 1");
        writeHistory(rig, "2026-03-09T10:00:00\t30\tFix the crash on resume\tacme/app#12\n"
                          "2026-03-09T11:00:00\t20\tDraw the icon\tacme/app#15\n");

        // The longest group is as long as a row gets, and each other group
        // as much shorter as it took less. A task is measured against the
        // longest group too, not against its own: a task that took as long
        // as a group is as long as that group, whichever group it is in.
        QCOMPARE(lengthsOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"(no task): 100", "(local tasks): 75", "  Lecture 3: 50", "  Problem set 1: 25",
                              "acme/app: 50", "  Fix the crash on resume: 30", "  Draw the icon: 20"}));
        // The longest group is the period's: on the 9th the repository was
        // the only one, and its tasks were measured against it.
        QCOMPARE(lengthsOf(Stats::LastSevenDays, rig.dir, march(9, 23)),
                 (QStringList{"acme/app: 100", "  Fix the crash on resume: 60", "  Draw the icon: 40"}));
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

    void aBarHasTheSessionsOfItsDaysAsWellAsTheirMinutes()
    {
        // Two focus sessions on the 10th of March, one on the 12th, and a
        // long one of no task on the 16th.
        Rig rig;
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 2);
        finish(rig, "Problem set 1");
        writeHistory(rig, "2026-03-16T13:20:00\t80\n");
        rig.sleep(march(16, 14) - rig.now);
        QCOMPARE(barsWithSessionsOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"2026-03-10: 2 sessions, 50 min", "2026-03-11: 0 sessions, 0 min",
                              "2026-03-12: 1 session, 25 min", "2026-03-13: 0 sessions, 0 min",
                              "2026-03-14: 0 sessions, 0 min", "2026-03-15: 0 sessions, 0 min",
                              "2026-03-16: 1 session, 80 min"}));
        // A bar of seven days has the sessions of all seven.
        QCOMPARE(barsWithSessionsOf(Stats::AllTime, rig.dir, rig.now),
                 QStringList{"2026-03-10: 4 sessions, 155 min"});
    }

    void aPeriodCountsItsBarsWithFocusAndAllItsBars()
    {
        // A new Pomo has no history: none of the seven days had focus, none
        // of the thirty, and not the one seven of all time.
        Rig rig;
        QCOMPARE(barsWithFocusOf(Stats::LastSevenDays, rig.dir, rig.now), QString("0 of 7"));
        QCOMPARE(barsWithFocusOf(Stats::LastThirtyDays, rig.dir, rig.now), QString("0 of 30"));
        QCOMPARE(barsWithFocusOf(Stats::AllTime, rig.dir, rig.now), QString("0 of 1"));

        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and three on Monday the 16th, which is today: three of
        // the seven days had focus, and three of the thirty. All time has
        // one seven so far, which had.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 2);
        finish(rig, "Problem set 1");
        daysLater(rig, 4);
        finish(rig, "Lecture 3", 3);
        QCOMPARE(barsWithFocusOf(Stats::LastSevenDays, rig.dir, rig.now), QString("3 of 7"));
        QCOMPARE(barsWithFocusOf(Stats::LastThirtyDays, rig.dir, rig.now), QString("3 of 30"));
        QCOMPARE(barsWithFocusOf(Stats::AllTime, rig.dir, rig.now), QString("1 of 1"));

        // On the 17th the 10th is one of the thirty days, and no longer of
        // the seven. All time's sevens are counted back from the 17th: two,
        // and both had focus. A week later the latest of three has had
        // none, and so have the seven days.
        QCOMPARE(barsWithFocusOf(Stats::LastSevenDays, rig.dir, march(17, 12)), QString("2 of 7"));
        QCOMPARE(barsWithFocusOf(Stats::LastThirtyDays, rig.dir, march(17, 12)), QString("3 of 30"));
        QCOMPARE(barsWithFocusOf(Stats::AllTime, rig.dir, march(17, 12)), QString("2 of 2"));
        QCOMPARE(barsWithFocusOf(Stats::AllTime, rig.dir, march(24, 12)), QString("2 of 3"));
        QCOMPARE(barsWithFocusOf(Stats::LastSevenDays, rig.dir, march(24, 12)), QString("0 of 7"));
    }

    void allTimeCountsEverySevenOfALongHistory()
    {
        // A focus session every seven days for a hundred and twenty sevens,
        // more than two years, up to today, the 10th of March 2026: none in
        // the twenty sevens from sixty sevens ago to seventy-nine.
        Rig rig;
        aHundredAndTwentySevens(rig);

        // All time counts every one of the hundred and twenty sevens, the
        // earliest as well as today's, and the hundred that had focus.
        QCOMPARE(barsWithFocusOf(Stats::AllTime, rig.dir, rig.now), QString("100 of 120"));
        // Of the same history the seven days had focus today alone, and the
        // thirty on the five days a seven apart that end with today.
        QCOMPARE(barsWithFocusOf(Stats::LastSevenDays, rig.dir, rig.now), QString("1 of 7"));
        QCOMPARE(barsWithFocusOf(Stats::LastThirtyDays, rig.dir, rig.now), QString("5 of 30"));
    }

    void eachGroupAndEachOfItsTasksHaveTheirMinutesInEachBar()
    {
        // Two focus sessions for a local task on Tuesday the 10th of March,
        // one for another local task and one of no task on the 12th, and
        // three for the first task on the 16th. And one from before the task
        // list on the 13th, with a name no task was added under.
        Rig rig;
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 2);
        finish(rig, "Problem set 1");
        finish(rig, "");
        writeHistory(rig, "2026-03-13T10:00:00\t40\tSeminar\n");
        daysLater(rig, 4);
        finish(rig, "Lecture 3", 3);

        // Each has its minutes in the bar of each day, the days with none
        // as well; a task's add up to its group's, as the group's add up to
        // the bars'.
        QCOMPARE(barsOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"2026-03-10: 50", "2026-03-11: 0", "2026-03-12: 50", "2026-03-13: 40", "2026-03-14: 0",
                              "2026-03-15: 0", "2026-03-16: 75"}));
        QCOMPARE(barsByGroupOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"(local tasks): 50 0 25 40 0 0 75", "  Lecture 3: 50 0 0 0 0 0 75",
                              "  Seminar: 0 0 0 40 0 0 0", "  Problem set 1: 0 0 25 0 0 0 0",
                              "(no task): 0 0 25 0 0 0 0"}));

        // Four days later all time has two sevens, from the 7th to the 13th
        // and from the 14th to today, and the last seven days have the 16th
        // alone.
        QCOMPARE(barsByGroupOf(Stats::AllTime, rig.dir, march(20, 12)),
                 (QStringList{"(local tasks): 115 75", "  Lecture 3: 50 75", "  Seminar: 40 0", "  Problem set 1: 25 0",
                              "(no task): 25 0"}));
        QCOMPARE(barsByGroupOf(Stats::LastSevenDays, rig.dir, march(20, 12)),
                 (QStringList{"(local tasks): 0 0 75 0 0 0 0", "  Lecture 3: 0 0 75 0 0 0 0"}));
    }

    void allTimeHasTheLatestSevensThereIsRoomForAndTheTallestOfThose()
    {
        // Twenty-five minutes every seven days for a hundred and twenty
        // sevens, up to today, the 10th of March 2026, and none in the twenty
        // from sixty sevens ago to seventy-nine. And more on two days: the
        // seven of a hundred and ten sevens ago has a hundred minutes, the
        // most of any, and the seven of thirty sevens ago has fifty.
        Rig rig;
        aHundredAndTwentySevens(rig);
        writeHistory(rig, "2024-01-30T13:00:00\t75\tLecture 3\n"
                          "2025-08-12T13:00:00\t25\tLecture 3\n");

        // A chart with room for a hundred and one has the latest hundred and
        // one sevens, from the one of a hundred sevens ago to the one that
        // ends today. The tallest of those is the seven of thirty sevens
        // ago: the one of a hundred and ten is out of sight. Each bar is as
        // long as its minutes are against the tallest's fifty, and the line
        // across them stands at what they have on average, against the same
        // fifty: the twenty-five minutes of eighty sevens and the fifty of
        // one, over a hundred and one.
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, rig.now, 101),
                 (QStringList{"101 bars, 2024-04-03 to 2026-03-10", "50×21 0×20 50×29 100 50×30",
                              "tallest 2025-08-06 to 2025-08-12: 50", "average 41"}));
        // With room for a hundred and eleven, the seven of a hundred and ten
        // sevens ago is in sight, and the tallest: the others are measured
        // against its hundred minutes, and so is their average.
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, rig.now, 111),
                 (QStringList{"111 bars, 2024-01-24 to 2026-03-10", "100 25×30 0×20 25×29 50 25×30",
                              "tallest 2024-01-24 to 2024-01-30: 100", "average 21"}));
    }

    void ofBarsAsTallTheLatestIsTheTallest()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th and two on Saturday the 14th, asked on Monday the 16th.
        Rig rig;
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 2);
        finish(rig, "Problem set 1");
        daysLater(rig, 2);
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 2);

        // The 10th and the 14th are as tall, and the later of them, the
        // 14th, is the tallest.
        QCOMPARE(chartOf(Stats::LastSevenDays, rig.dir, rig.now, 93),
                 (QStringList{"7 bars, 2026-03-10 to 2026-03-16", "100 0 50 0 100 0×2", "tallest 2026-03-14: 50",
                              "average 36"}));
        // Two more today make today as tall as those, and the tallest.
        finish(rig, "", 2);
        QCOMPARE(chartOf(Stats::LastSevenDays, rig.dir, rig.now, 93),
                 (QStringList{"7 bars, 2026-03-10 to 2026-03-16", "100 0 50 0 100 0 100", "tallest 2026-03-16: 50",
                              "average 50"}));
    }

    void withNoMinutesNoBarIsTheTallestAndEveryLengthAndTheAverageAreNothing()
    {
        // A new Pomo has no history. No bar of any period has any minutes,
        // so none is the tallest, each is as long as nothing, and the line
        // across them stands at nothing.
        Rig rig;
        QCOMPARE(chartOf(Stats::LastSevenDays, rig.dir, rig.now, 93),
                 (QStringList{"7 bars, 2026-03-04 to 2026-03-10", "0×7", "no tallest", "average 0"}));
        QCOMPARE(chartOf(Stats::LastThirtyDays, rig.dir, rig.now, 93),
                 (QStringList{"30 bars, 2026-02-09 to 2026-03-10", "0×30", "no tallest", "average 0"}));
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, rig.now, 93),
                 (QStringList{"1 bar, 2026-03-04 to 2026-03-10", "0", "no tallest", "average 0"}));

        // A focus session on the 10th of March, asked three weeks later: all
        // time has four sevens, the session in the first. A chart with room
        // for the latest two has no minutes in either, whatever the sevens
        // before them had: neither is the tallest, and both are as long as
        // nothing, as is their average. With room for all four, the first is
        // the tallest.
        finish(rig, "Lecture 3");
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, march(31, 12), 2),
                 (QStringList{"2 bars, 2026-03-18 to 2026-03-31", "0×2", "no tallest", "average 0"}));
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, march(31, 12), 4),
                 (QStringList{"4 bars, 2026-03-04 to 2026-03-31", "100 0×3", "tallest 2026-03-04 to 2026-03-10: 25",
                              "average 25"}));
    }

    void aLongHistoryInANarrowRoomHasMoreBarsInThePeriodThanInSight()
    {
        Rig rig;
        aHundredAndTwentySevens(rig);

        // A chart with room for sixty-eight sevens, as the smallest window
        // has, has the latest sixty-eight: the last eight of the twenty with
        // no focus, and the sixty after them. The line over the chart counts
        // every seven of the period all the same, a hundred and twenty, and
        // the hundred of them that had focus.
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, rig.now, 68),
                 (QStringList{"68 bars, 2024-11-20 to 2026-03-10", "0×8 100×60", "tallest 2026-03-04 to 2026-03-10: 25",
                              "average 88"}));
        QCOMPARE(barsWithFocusOf(Stats::AllTime, rig.dir, rig.now), QString("100 of 120"));
    }

    void eachBarInSightSaysWhichOfThePeriodsBarsItIs()
    {
        Rig rig;
        aHundredAndTwentySevens(rig);

        // A chart with room for three sevens has the latest three of the
        // hundred and twenty that all time has, and each says which of them
        // it is: its place among them, the earliest's being 0.
        QCOMPARE(placesOf(Stats::AllTime, rig.dir, rig.now, 3),
                 (QStringList{"117: 2026-02-18 to 2026-02-24: 25", "118: 2026-02-25 to 2026-03-03: 25",
                              "119: 2026-03-04 to 2026-03-10: 25"}));
        // With room for every bar of the period, each is at its own place:
        // the last seven days, which had focus today alone.
        QCOMPARE(placesOf(Stats::LastSevenDays, rig.dir, rig.now, 93),
                 (QStringList{"0: 2026-03-04: 0", "1: 2026-03-05: 0", "2: 2026-03-06: 0", "3: 2026-03-07: 0",
                              "4: 2026-03-08: 0", "5: 2026-03-09: 0", "6: 2026-03-10: 25"}));
    }

    void onlyTheLastSevenDaysNameTheirBars()
    {
        // Each bar of the last seven days has the name of its day under it.
        // The bars of the thirty days are too many for that, and so are all
        // time's, even where it has only one.
        Rig rig;
        QVERIFY(Stats::summary(rig.dir.path(), Stats::LastSevenDays, rig.now).barsNamed);
        QVERIFY(!Stats::summary(rig.dir.path(), Stats::LastThirtyDays, rig.now).barsNamed);
        QCOMPARE(barsOf(Stats::AllTime, rig.dir, rig.now), QStringList{"2026-03-04 to 2026-03-10: 0"});
        QVERIFY(!Stats::summary(rig.dir.path(), Stats::AllTime, rig.now).barsNamed);
    }

    void aSparkHasTheLatestBarsItHasRoomForAndNeverMoreThanTheChart()
    {
        Rig rig;
        aHundredAndTwentySevens(rig);

        // A chart with room for ninety-three sevens, and sparks with room for
        // seventy-three: each spark has the latest seventy-three, from the
        // seven of seventy-two sevens ago to the one that ends today. The
        // first thirteen of those had no focus, and the sixty after them had.
        QCOMPARE(sparksOf(Stats::AllTime, rig.dir, rig.now, 93, 73),
                 (QStringList{"(local tasks): 0×13 100×60", "  Lecture 3: 0×13 100×60"}));
        // A chart with room for fifty has the latest fifty, and a spark has
        // no more than those, whatever room it has.
        QCOMPARE(sparksOf(Stats::AllTime, rig.dir, rig.now, 50, 73),
                 (QStringList{"(local tasks): 100×50", "  Lecture 3: 100×50"}));

        // The thirty days had focus on the five days a seven apart that end
        // with today: a spark with room for twenty of them has the latest
        // twenty, from the 19th of February, and one with room for more has
        // all thirty, from the 9th.
        QCOMPARE(sparksOf(Stats::LastThirtyDays, rig.dir, rig.now, 93, 20),
                 (QStringList{"(local tasks): 0×5 100 0×6 100 0×6 100", "  Lecture 3: 0×5 100 0×6 100 0×6 100"}));
        QCOMPARE(sparksOf(Stats::LastThirtyDays, rig.dir, rig.now, 93, 73),
                 (QStringList{"(local tasks): 0 100 0×6 100 0×6 100 0×6 100 0×6 100",
                              "  Lecture 3: 0 100 0×6 100 0×6 100 0×6 100 0×6 100"}));
        // The last seven days have seven bars, and focus today alone.
        QCOMPARE(sparksOf(Stats::LastSevenDays, rig.dir, rig.now, 93, 73),
                 (QStringList{"(local tasks): 0×6 100", "  Lecture 3: 0×6 100"}));
    }

    void aRoomOfNoneKeepsEveryBar()
    {
        Rig rig;
        aHundredAndTwentySevens(rig);

        // Where no room was given, as before a window gives one, the chart
        // has every bar of the period: all a hundred and twenty sevens, each
        // against the twenty-five minutes of the sevens with focus, of which
        // the latest is the tallest.
        QCOMPARE(chartOf(Stats::AllTime, rig.dir, rig.now, 0),
                 (QStringList{"120 bars, 2023-11-22 to 2026-03-10", "100×40 0×20 100×60",
                              "tallest 2026-03-04 to 2026-03-10: 25", "average 83"}));
        // And so has a spark.
        QCOMPARE(sparksOf(Stats::AllTime, rig.dir, rig.now, 0, 0),
                 (QStringList{"(local tasks): 100×40 0×20 100×60", "  Lecture 3: 100×40 0×20 100×60"}));
        // A chart given no room keeps every bar, and a spark with room for
        // seventy-three has the latest seventy-three of them.
        QCOMPARE(sparksOf(Stats::AllTime, rig.dir, rig.now, 0, 73),
                 (QStringList{"(local tasks): 0×13 100×60", "  Lecture 3: 0×13 100×60"}));
        // A spark given no room has every bar of the chart: the latest
        // ninety-three, from the seven of ninety-two sevens ago.
        QCOMPARE(sparksOf(Stats::AllTime, rig.dir, rig.now, 93, 0),
                 (QStringList{"(local tasks): 100×13 0×20 100×60", "  Lecture 3: 100×13 0×20 100×60"}));
    }

    void everySparkIsMeasuredAgainstTheMostAGroupHasInOneOfItsBars()
    {
        // Four focus sessions of no task on Tuesday the 10th of March; two
        // for a local task and one of no task on Thursday the 12th; and one
        // for another local task on Monday the 16th, which is today.
        Rig rig;
        finish(rig, "", 4);
        daysLater(rig, 2);
        finish(rig, "Lecture 3", 2);
        finish(rig, "");
        daysLater(rig, 4);
        finish(rig, "Problem set 1");
        QCOMPARE(barsByGroupOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"(no task): 100 0 25 0 0 0 0", "(local tasks): 0 0 50 0 0 0 25",
                              "  Lecture 3: 0 0 50 0 0 0 0", "  Problem set 1: 0 0 0 0 0 0 25"}));

        // With room for all seven days, every spark is measured against the
        // most minutes a group had in one of them: the hundred of no task on
        // the 10th. A task's spark is too, and not against a most of its own.
        QCOMPARE(sparksOf(Stats::LastSevenDays, rig.dir, rig.now, 93, 73),
                 (QStringList{"(no task): 100 0 25 0×4", "(local tasks): 0×2 50 0×3 25", "  Lecture 3: 0×2 50 0×4",
                              "  Problem set 1: 0×6 25"}));
        // With room for the latest five days, from the 12th, the 10th is in
        // no spark, and nor is its most: they are all measured against the
        // fifty minutes of the local tasks on the 12th, and not against the
        // seventy-five of that day's groups together.
        QCOMPARE(sparksOf(Stats::LastSevenDays, rig.dir, rig.now, 93, 5),
                 (QStringList{"(no task): 50 0×4", "(local tasks): 100 0×3 50", "  Lecture 3: 100 0×4",
                              "  Problem set 1: 0×4 50"}));
        // Four days later the seven days have the 16th's twenty-five minutes
        // alone, and the latest two of them had no focus: there is no most
        // to measure against, and every bar of those sparks is nothing.
        QCOMPARE(sparksOf(Stats::LastSevenDays, rig.dir, march(20, 12), 93, 2),
                 (QStringList{"(local tasks): 0×2", "  Problem set 1: 0×2"}));
    }

    void theLastSevenAndThirtyDaysAreComparedWithAsManyDaysBefore()
    {
        // Two focus sessions on the 10th of March, and one a week later.
        Rig rig;
        QCOMPARE(Stats::summary(rig.dir.path(), Stats::LastSevenDays, rig.now).before, 0);
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 7);
        finish(rig, "Problem set 1");

        // On the 17th the seven days before the last seven, from the 4th to
        // the 10th, have the two sessions of the 10th. The thirty before
        // the last thirty have none, and nothing is before all time.
        const auto before = [&](Stats::Period period, qint64 now) {
            return Stats::summary(rig.dir.path(), period, now).before;
        };
        QCOMPARE(before(Stats::LastSevenDays, rig.now), 50);
        QCOMPARE(before(Stats::LastThirtyDays, rig.now), 0);
        QCOMPARE(before(Stats::AllTime, rig.now), 0);
        // A week later the seven days before are the 11th to the 17th. They
        // turn at four in the morning, as the days of the period do: until
        // then they are the 10th to the 16th.
        QCOMPARE(before(Stats::LastSevenDays, march(24, 12)), 25);
        QCOMPARE(before(Stats::LastSevenDays, march(24, 3, 59)), 50);
        QCOMPARE(before(Stats::LastSevenDays, march(24, 4)), 25);
        // On the 9th of April the thirty days before the last thirty end
        // with the 10th of March, and a week later with the 17th.
        QCOMPARE(before(Stats::LastThirtyDays, april(9, 12)), 50);
        QCOMPARE(before(Stats::LastThirtyDays, april(16, 12)), 75);
    }

    void allTimeBeginsOnTheDayOfTheEarliestSessionAndADayHasItsShareOfThePeriod()
    {
        // A new Pomo has no earliest session, and nothing a day.
        Rig rig;
        QVERIFY(!Stats::summary(rig.dir.path(), Stats::AllTime, rig.now).first.isValid());
        QCOMPARE(Stats::summary(rig.dir.path(), Stats::AllTime, rig.now).daily, 0);
        QCOMPARE(Stats::summary(rig.dir.path(), Stats::LastSevenDays, rig.now).daily, 0);

        // Two focus sessions on the 10th of March, and one a week later.
        finish(rig, "Lecture 3", 2);
        daysLater(rig, 7);
        finish(rig, "Problem set 1");
        const auto summary = [&](Stats::Period period) { return Stats::summary(rig.dir.path(), period, rig.now); };
        // All time begins with the 10th, whichever period is asked for.
        QCOMPARE(summary(Stats::AllTime).first, QDate(2026, 3, 10));
        QCOMPARE(summary(Stats::LastSevenDays).first, QDate(2026, 3, 10));
        // A day of the last seven has 25 minutes over 7, rounded, and one of
        // the last thirty 75 over 30. All time is the eight days from the
        // 10th to today, the 17th: 75 over 8.
        QCOMPARE(summary(Stats::LastSevenDays).daily, 4);
        QCOMPARE(summary(Stats::LastThirtyDays).daily, 3);
        QCOMPARE(summary(Stats::AllTime).daily, 9);

        // A session that runs past midnight is the evening's: on its own in
        // a history, all time begins on the day before the one it ended on.
        QTemporaryDir late;
        QVERIFY(writeFile(late.filePath("history.log"), "2026-03-12T00:20:00\t25\n"));
        QCOMPARE(Stats::summary(late.path(), Stats::AllTime, march(12, 12)).first, QDate(2026, 3, 11));
        QCOMPARE(Stats::summary(late.path(), Stats::AllTime, march(12, 12)).daily, 13);
    }

    void theDaysInARowRunUpToTodayOrYesterdayAndTheLongestRunIsKept()
    {
        Rig rig;
        const auto runs = [&](Stats::Period period, qint64 now) {
            const Stats::Summary stats = Stats::summary(rig.dir.path(), period, now);
            return QString("%1 in a row, %2 the longest").arg(stats.run).arg(stats.longest);
        };
        // A new Pomo has none.
        QCOMPARE(runs(Stats::AllTime, rig.now), QString("0 in a row, 0 the longest"));

        // Focus sessions on the 10th, 11th and 12th of March, none on the
        // 13th, and one each on the 14th and the 15th, which is today.
        finish(rig, "Lecture 3");
        for (const int days : {1, 1, 2, 1}) {
            daysLater(rig, days);
            finish(rig, "Lecture 3");
        }
        // Two days in a row run up to today, and three were the most, the
        // same whichever period is asked for.
        for (const Stats::Period period : {Stats::LastSevenDays, Stats::LastThirtyDays, Stats::AllTime})
            QCOMPARE(runs(period, rig.now), QString("2 in a row, 3 the longest"));
        // The next day has none yet: the days run up to yesterday still,
        // until the day is over.
        QCOMPARE(runs(Stats::LastSevenDays, march(16, 23)), QString("2 in a row, 3 the longest"));
        QCOMPARE(runs(Stats::LastSevenDays, march(17, 3, 59)), QString("2 in a row, 3 the longest"));
        QCOMPARE(runs(Stats::LastSevenDays, march(17, 4)), QString("0 in a row, 3 the longest"));
        // A session that runs past midnight is the evening's.
        rig.sleep(march(17, 0, 30) - rig.now);
        rig.backend->toggle();
        finish(rig, "Lecture 3");
        QCOMPARE(runs(Stats::LastSevenDays, rig.now), QString("3 in a row, 3 the longest"));
        // Where the clock was set back, the days after it are in neither:
        // on the 11th the days in a row are the 10th and the 11th.
        QCOMPARE(runs(Stats::AllTime, march(11, 12)), QString("2 in a row, 2 the longest"));
    }

    void aSessionsMinutesAreInTheHoursItRanOverOnTheDaysTheyBelongTo()
    {
        // Focus sessions of 25 minutes on Tuesday the 10th of March: from
        // noon, from a quarter to one, and from five to midnight. One from a
        // quarter to four in the morning of Thursday the 12th, through the
        // turn of the day, and one on Friday the 13th that ended on a
        // second of its own.
        Rig rig;
        writeHistory(rig, "2026-03-10T12:25:00\t25\tLecture 3\n"
                          "2026-03-10T13:10:00\t25\tLecture 3\n"
                          "2026-03-11T00:20:00\t25\n"
                          "2026-03-12T04:10:00\t25\tLecture 3\n"
                          "2026-03-13T09:12:20\t25\n");

        // A day runs from four in the morning to four. These sessions have
        // focus in its first hour and in its last, so every hour of it is
        // shown, the earliest first.
        const Stats::Summary stats = Stats::summary(rig.dir.path(), Stats::LastSevenDays, march(13, 12));
        QCOMPARE(stats.hours.size(), 24);
        QCOMPARE(stats.hours.first().clock, 4);
        QCOMPARE(stats.hours.at(20).clock, 0);
        QCOMPARE(stats.hours.last().clock, 3);
        // A session's minutes are in the hours of the clock it ran over,
        // which are the minutes before its end: the one from a quarter to
        // one has fifteen in the hour from noon and ten in the hour after.
        // After midnight is the evening's, as late as four: Tuesday's hour
        // from midnight, and Wednesday's from three, has the minutes of the
        // night before. Each hour's minutes are rounded once they are in.
        QCOMPARE(hoursOf(Stats::LastSevenDays, rig.dir, march(13, 12)),
                 (QStringList{"Thu 4:00: 10", "Fri 8:00: 13", "Fri 9:00: 12", "Tue 12:00: 40", "Tue 13:00: 10",
                              "Tue 23:00: 5", "Tue 0:00: 20", "Wed 3:00: 15"}));
        // A period has the minutes of its sessions: on the 17th, the seven
        // days have the session that ended on the 12th, its minutes of the
        // night before as well, and not those of the 10th.
        QCOMPARE(hoursOf(Stats::LastSevenDays, rig.dir, march(17, 12)),
                 (QStringList{"Thu 4:00: 10", "Fri 8:00: 13", "Fri 9:00: 12", "Wed 3:00: 15"}));
        QCOMPARE(hoursOf(Stats::AllTime, rig.dir, march(17, 12)), hoursOf(Stats::LastSevenDays, rig.dir, march(13, 12)));
    }

    void theHoursShownAreFromSevenToElevenAndThoseOfTheFocusBeforeAndAfter()
    {
        // A new Pomo has no focus in any hour, and shows the hours from seven
        // in the morning to the one that ends at eleven at night.
        Rig rig;
        const QList<int> sevenToEleven{7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22};
        QCOMPARE(clocksOf(Stats::LastSevenDays, rig.dir, rig.now), sevenToEleven);
        QCOMPARE(clocksOf(Stats::AllTime, rig.dir, rig.now), sevenToEleven);

        // Four focus sessions from noon on Tuesday the 10th of March are in
        // those hours, which stay as they were.
        finish(rig, "Lecture 3", 4);
        QCOMPARE(clocksOf(Stats::LastSevenDays, rig.dir, rig.now), sevenToEleven);

        // One from half past five in the morning on Wednesday the 11th: the
        // hours begin at five, and the hour from six is there between it and
        // seven, though it had no focus.
        rig.sleep(march(11, 5, 30) - rig.now);
        rig.backend->toggle();
        finish(rig, "Lecture 3");
        const QList<int> fiveToEleven{5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22};
        QCOMPARE(clocksOf(Stats::LastSevenDays, rig.dir, rig.now), fiveToEleven);

        // One from ten to midnight that evening, which ends after it: the
        // hours go on to the one after midnight, the evening's, with the one
        // from eleven before it.
        rig.sleep(march(11, 23, 50) - rig.now);
        finish(rig, "Lecture 3");
        const QList<int> fiveToOne = fiveToEleven + QList<int>{23, 0};
        QCOMPARE(clocksOf(Stats::LastSevenDays, rig.dir, rig.now), fiveToOne);

        // The hours are of the period's focus: a week later the last seven
        // days have none and show seven to eleven again, while all time
        // keeps every session's hours.
        QCOMPARE(clocksOf(Stats::LastSevenDays, rig.dir, march(19, 12)), sevenToEleven);
        QCOMPARE(clocksOf(Stats::AllTime, rig.dir, march(19, 12)), fiveToOne);
    }

    void theBusiestHoursAreTheTwoNeighboursWithTheMostMinutesBetweenThem()
    {
        // A new Pomo has no busiest hours.
        Rig rig;
        QCOMPARE(busiestOf(Stats::AllTime, rig.dir, rig.now), QString());
        QCOMPARE(Stats::summary(rig.dir.path(), Stats::AllTime, rig.now).busiestClock, -1);

        // The sessions of the test of the hours a session ran over: the hour
        // from noon has forty minutes and the one after it ten, which no two
        // other neighbours come to.
        writeHistory(rig, "2026-03-10T12:25:00\t25\tLecture 3\n"
                          "2026-03-10T13:10:00\t25\tLecture 3\n"
                          "2026-03-11T00:20:00\t25\n"
                          "2026-03-12T04:10:00\t25\tLecture 3\n"
                          "2026-03-13T09:12:20\t25\n");
        QCOMPARE(busiestOf(Stats::LastSevenDays, rig.dir, march(13, 12)), QString("12:00 to 14:00: 50"));
        QCOMPARE(Stats::summary(rig.dir.path(), Stats::LastSevenDays, march(13, 12)).share(50), 40);
        // Without the sessions of the 10th, the night's hours are the
        // busiest: they are neighbours, though the clock goes round from
        // the one to the other.
        writeHistory(rig, "2026-03-16T00:30:00\t40\n");
        QCOMPARE(busiestOf(Stats::LastSevenDays, rig.dir, march(17, 12)), QString("23:00 to 1:00: 40"));
        // Two pairs that tie: the earlier is the busier.
        QTemporaryDir tie;
        QVERIFY(writeFile(tie.filePath("history.log"), "2026-03-10T15:25:00\t25\n2026-03-10T09:25:00\t25\n"));
        QCOMPARE(busiestOf(Stats::LastSevenDays, tie, march(10, 18)), QString("8:00 to 10:00: 25"));
    }

    void theTwoBusiestHoursAreMarkedAmongTheHoursShown()
    {
        // A new Pomo has no busiest hours to mark.
        Rig rig;
        QCOMPARE(markedOf(Stats::AllTime, rig.dir, rig.now), QList<int>());

        // Four focus sessions from noon on Tuesday the 10th of March: the
        // hour from noon and the one after it are marked, the two that begin
        // at noon.
        finish(rig, "Lecture 3", 4);
        QCOMPARE(markedOf(Stats::LastSevenDays, rig.dir, rig.now), (QList<int>{12, 13}));
        QCOMPARE(busiestOf(Stats::LastSevenDays, rig.dir, rig.now), QString("12:00 to 14:00: 100"));

        // Two from twenty to midnight on Wednesday the 11th, which end after
        // it. A week later the last seven days have only those, and the
        // hour after midnight is marked with the one before it, though the
        // clock goes round from the one to the other.
        rig.sleep(march(11, 23, 40) - rig.now);
        rig.backend->toggle();
        finish(rig, "Lecture 3", 2);
        QCOMPARE(markedOf(Stats::LastSevenDays, rig.dir, march(17, 12)), (QList<int>{23, 0}));
        QCOMPARE(busiestOf(Stats::LastSevenDays, rig.dir, march(17, 12)), QString("23:00 to 1:00: 50"));

        // The busiest two are of every hour of the day, shown or not. One
        // from twenty past seven in the morning on Wednesday the 18th has
        // the last seven days to itself: the hour from six, which had none,
        // and the hour from seven tie with the hours from seven and eight,
        // and the earlier two are the busier. Only the hour from seven is
        // marked, since the hours shown begin with it.
        rig.sleep(march(18, 7, 20) - rig.now);
        rig.backend->toggle();
        finish(rig, "Lecture 3");
        QCOMPARE(clocksOf(Stats::LastSevenDays, rig.dir, rig.now).first(), 7);
        QCOMPARE(markedOf(Stats::LastSevenDays, rig.dir, rig.now), QList<int>{7});
        QCOMPARE(busiestOf(Stats::LastSevenDays, rig.dir, rig.now), QString("6:00 to 8:00: 25"));
    }

    void anHourIsMeasuredAgainstTheMostAnHourHasAndItsDaysAgainstTheMostOfOneDay()
    {
        // A new Pomo has nothing in any hour, which is nothing against
        // nothing: no hour has a length or a strength.
        Rig rig;
        QCOMPARE(measuresOf(Stats::LastSevenDays, rig.dir, rig.now), QStringList());

        // A focus session from noon on Tuesday the 10th of March, Wednesday
        // the 11th and Thursday the 12th, and two from three in the
        // afternoon on Friday the 13th.
        finish(rig, "Lecture 3");
        for (const int day : {11, 12}) {
            rig.sleep(march(day, 12) - rig.now);
            rig.backend->toggle();
            finish(rig, "Lecture 3");
        }
        rig.sleep(march(13, 15) - rig.now);
        rig.backend->toggle();
        finish(rig, "Lecture 3", 2);
        // Noon has the most of any hour on all the days, 75 minutes, and is
        // as long as an hour is; three o'clock has two thirds of that. On one
        // day, Friday's three o'clock has the most, 50 minutes, and is as
        // strong as an hour is; each noon has half of it.
        QCOMPARE(measuresOf(Stats::LastSevenDays, rig.dir, rig.now),
                 (QStringList{"12:00: 100, Tue 50, Wed 50, Thu 50", "15:00: 67, Fri 100"}));
    }

    void theTopTaskHasTheMostMinutesOfAnyTaskInThePeriodWhateverItsGroup()
    {
        // The top task of a period as "Lecture 3: 2 sessions, 50 min", and
        // nothing where there is none.
        Rig rig;
        const auto top = [&](Stats::Period period, qint64 now) {
            const Stats::TaskTotal task = Stats::summary(rig.dir.path(), period, now).top;
            return task.id.isEmpty() && task.task.isEmpty() ? QString()
                                                            : task.task + ": " + tally(task.sessions, task.minutes);
        };
        // A new Pomo has none, and the sessions of no task are of none.
        QCOMPARE(top(Stats::AllTime, rig.now), QString());
        finish(rig, "", 4);
        QCOMPARE(top(Stats::AllTime, rig.now), QString());

        // Sessions for a local task, and for two issues of a repository the
        // day before. The repository has more minutes than the local tasks,
        // and the local task more than either issue.
        finish(rig, "Lecture 3", 2);
        writeHistory(rig, "2026-03-09T10:00:00\t45\tFix the crash on resume\tacme/app#12\n"
                          "2026-03-09T11:00:00\t30\tDraw the icon\tacme/app#15\n");
        QCOMPARE(lastSevenDays(rig.dir, rig.now),
                 (QStringList{"8 sessions, 225 min", "(no task): 4 sessions, 100 min, 44%",
                              "acme/app: 2 sessions, 75 min, 33%", "(local tasks): 2 sessions, 50 min, 22%"}));
        QCOMPARE(top(Stats::LastSevenDays, rig.now), QString("Lecture 3: 2 sessions, 50 min"));

        // Of two that tie, the first as the stats list them, which is the
        // one whose sessions came first.
        finish(rig, "Problem set 1", 2);
        QCOMPARE(top(Stats::LastSevenDays, rig.now), QString("Lecture 3: 2 sessions, 50 min"));

        // The top task is of the period's sessions: a week later the last
        // seven days have none, and all time has them all.
        QCOMPARE(top(Stats::LastSevenDays, march(17, 12)), QString());
        QCOMPARE(top(Stats::AllTime, march(17, 12)), QString("Lecture 3: 2 sessions, 50 min"));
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
