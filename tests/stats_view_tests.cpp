#include "rig.h"

// A part of the stats view, by its objectName: "period", "total", "count".
// Null when the view has no such part.
static QQuickItem *part(const Window &w, const QString &name)
{
    QQuickItem *view = item(w.window->contentItem(), "stats");
    return view ? item(view, name) : nullptr;
}

// What a part of the stats view says, and nothing when it is out of sight.
static QString says(const Window &w, const QString &name)
{
    const QQuickItem *label = part(w, name);
    return label && label->isVisible() ? label->property("text").toString() : QString();
}

// The rows of the stats view, from the top down: those its list has made,
// which is every row of a list that fits the window.
static QList<QQuickItem *> groups(const Window &w)
{
    QQuickItem *view = item(w.window->contentItem(), "stats");
    return view ? items(view, "group") : QList<QQuickItem *>();
}

// What a part of a row says: its "name", its "time" or its "share".
static QString says(QQuickItem *row, const QString &name)
{
    const QQuickItem *label = item(row, name);
    return label && label->isVisible() ? label->property("text").toString() : QString();
}

// What each row says, from the top down: its name, its time and its share,
// as in "acme/app · 1 h 15 min · 30%". With the name of a part, only the
// rows where that part shows: "cursor".
static QStringList rows(const Window &w, const QString &showing = {})
{
    QStringList rows;
    for (QQuickItem *row : groups(w)) {
        const QQuickItem *shown = showing.isEmpty() ? row : item(row, showing);
        if (shown && shown->isVisible())
            rows << says(row, "name") + " · " + says(row, "time") + " · " + says(row, "share");
    }
    return rows;
}

// Everything a row says, in no order: the text of each part of it that has
// one and is in sight.
static QStringList texts(QQuickItem *row)
{
    QStringList texts;
    const std::function<void(QQuickItem *)> walk = [&](QQuickItem *parent) {
        for (QQuickItem *child : parent->childItems()) {
            const QString text = child->property("text").toString();
            if (child->isVisible() && !text.isEmpty())
                texts << text;
            walk(child);
        }
    };
    walk(row);
    texts.sort();
    return texts;
}

// How much of its track a row's bar fills, from 0 to 1; -1 for a row that
// has no bar in a track.
static qreal filled(QQuickItem *row)
{
    const QQuickItem *bar = item(row, "bar"), *track = item(row, "track");
    return bar && track && bar->isVisible() && track->width() > 0 ? bar->width() / track->width() : -1;
}

// The stats view in the window: G and the way back, the total of the last
// seven days, the rows of what the focus went to, the cursor, and how it
// looks.
class StatsViewTests : public PomoTest {
    Q_OBJECT

private slots:
    void gShowsTheStatsAndGoesBackToTheViewTheyWereShownFrom()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));

        // From the task list, and back to it: by G, and by Esc, which from
        // the task list itself would have shown the timer.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("tasks"));

        // From the timer, and back to it.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Over the stats, Esc closes the shortcuts first.
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Looking at the stats cost nothing.
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void tInTheStatsDoesWhatItWouldHaveDoneInTheViewUnderneath()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));

        // Shown from the task list, where T shows the timer.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        // Shown from the timer, where T shows the task list.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));

        // T goes between the two as ever after that, and the way back from
        // the stats is to the view they are shown from now.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(!w.rig.backend->running());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void pomoNeverOpensOnTheStats()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QSignalSpy quit(&w.engine, &QQmlEngine::quit);

        // The window is closed over the stats while a focus phase runs,
        // which keeps Pomo going. It comes back on the timer, as it does
        // for anything under way.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QCOMPARE(quit.count(), 0);
        w.rig.pass(60000);
        w.window->show();
        QTRY_COMPARE(w.view(), QString("timer"));

        // With nothing under way it comes back on the task list, also
        // when the stats were shown from the timer.
        QTest::keyClick(w.window, Qt::Key_R);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_COMPARE(quit.count(), 1);
        w.window->show();
        QTRY_COMPARE(w.view(), QString("tasks"));
        // And the way back from the stats is to there.
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsShowTheTotalOfTheLastSevenDays()
    {
        // Two focus sessions on the 10th of March, one on the 16th, and a
        // longer one, of no task, on the 17th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 6);
            finish(rig, "Problem set 1");
            daysLater(rig, 1);
            rig.backend->setTask("");
            rig.backend->adjust(15);
            rig.backend->toggle();
            rig.pass(40 * 60000);
            rig.backend->skip();
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(readFile(w.rig.backend->historyFile()).count('\n'), 4);

        // The view says which days it is of, and what the sessions of those
        // days add up to, as time and as sessions. The two of the 10th are
        // a day too old for it.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QCOMPARE(says(w, "period"), QString("Last 7 days"));
        QCOMPARE(says(w, "total"), QString("1 h 5 min"));
        QCOMPARE(says(w, "count"), QString("2 sessions"));

        // It is what `pomo stats` prints for the last seven days.
        const Stats::Counts counts = Stats::counts(w.rig.dir.path(), w.rig.now);
        QCOMPARE(counts.week, 2);
        QCOMPARE(counts.weekMinutes, 65);
        QCOMPARE(counts.all, 4);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRowForEachGroupSaysWhatTheFocusWentTo()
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

        // Ten focus sessions of 25 minutes: three for the two issues of one
        // repository, four for the issue of the other, two for two local
        // tasks and one for no task.
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Draw the icon");
        finish(w.rig, "Write up the meeting", 4);
        finish(w.rig, "Lecture 3");
        finish(w.rig, "Problem set 1");
        finish(w.rig, "");
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QCOMPARE(says(w, "total"), QString("4 h 10 min"));
        QCOMPARE(says(w, "count"), QString("10 sessions"));

        // A row for each group, the most minutes first: a repository by its
        // owner and name, the local tasks together, and no task. Each says
        // its time and its share of the total.
        QTRY_COMPARE(rows(w), (QStringList{"home/notes · 1 h 40 min · 40%", "acme/app · 1 h 15 min · 30%",
                                           "Local tasks · 50 min · 20%", "No task · 25 min · 10%"}));
        // That is all a row says: the sessions are counted in the total
        // only.
        for (QQuickItem *row : groups(w))
            QCOMPARE(texts(row).size(), 3);

        // The longest row's bar fills its track, and the others are as much
        // shorter as their groups took less.
        const QList<QQuickItem *> made = groups(w);
        QCOMPARE(made.size(), 4);
        QCOMPARE(filled(made.at(0)), 1.0);
        QCOMPARE(filled(made.at(1)), 0.75);
        QCOMPARE(filled(made.at(2)), 0.5);
        QCOMPARE(filled(made.at(3)), 0.25);
        // The tracks are one length, and stay inside the window.
        for (QQuickItem *row : made) {
            QQuickItem *track = item(row, "track");
            QVERIFY(track);
            QCOMPARE(track->width(), item(made.first(), "track")->width());
            QVERIFY(track->mapToScene(QPointF()).x() >= 28);
            QVERIFY(track->mapToScene(QPointF(track->width(), 0)).x() <= w.window->width() - 28);
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withNoSessionInTheLastSevenDaysTheStatsSaySo()
    {
        const QString none = "No focus sessions finished in the last 7 days.";
        // A new Pomo has no history at all. The view is the first anyone
        // sees of the stats: a total of nothing, and one line in place of
        // the rows.
        {
            Window w;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(w.view(), QString("stats"));
            QCOMPARE(says(w, "period"), QString("Last 7 days"));
            QCOMPARE(says(w, "total"), QString("0 min"));
            QCOMPARE(says(w, "count"), QString("0 sessions"));
            QCOMPARE(says(w, "empty"), none);
            QCOMPARE(rows(w), QStringList());
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // A history whose sessions are all older than that gets the same.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 7);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(Stats::counts(w.rig.dir.path(), w.rig.now).all, 2);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(says(w, "total"), QString("0 min"));
        QCOMPARE(says(w, "count"), QString("0 sessions"));
        QCOMPARE(says(w, "empty"), none);
        QCOMPARE(rows(w), QStringList());
        // The line is inside the window, under the total.
        QQuickItem *line = part(w, "empty"), *count = part(w, "count");
        QVERIFY(line && count);
        QTRY_VERIFY(line->mapToScene(QPointF()).y() >= count->mapToScene(QPointF(0, count->height())).y());
        QVERIFY(line->mapToScene(QPointF()).x() >= 28);
        QVERIFY(line->mapToScene(QPointF(line->width(), 0)).x() <= w.window->width() - 28);

        // It goes with the first focus session that finishes, for a row.
        finish(w.rig, "Lecture 3");
        QTRY_COMPARE(rows(w), QStringList{"Local tasks · 25 min · 100%"});
        QCOMPARE(says(w, "empty"), QString());
        QCOMPARE(says(w, "total"), QString("25 min"));
        QCOMPARE(says(w, "count"), QString("1 session"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsMoveOnByThemselvesWhenANewDayBegins()
    {
        // Two focus sessions at noon on the 10th of March, and the stats
        // left up.
        Window w([](Rig &rig) { finish(rig, "Lecture 3", 2); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        const QStringList both{"Local tasks · 50 min · 100%"};
        QTRY_COMPARE(rows(w), both);
        QCOMPARE(says(w, "total"), QString("50 min"));

        // Nothing is pressed from here on. Ten minutes before four in the
        // morning of the 17th it is still the 16th, the last day whose
        // seven have the 10th.
        w.rig.sleep(march(17, 3, 50) - w.rig.now);
        QTest::qWait(50);
        QCOMPARE(rows(w), both);
        QCOMPARE(says(w, "total"), QString("50 min"));
        QCOMPARE(says(w, "empty"), QString());

        // At four the day turns, and the view with it.
        w.rig.sleep(march(17, 4, 1) - w.rig.now);
        QTRY_COMPARE(rows(w), QStringList());
        QCOMPARE(says(w, "total"), QString("0 min"));
        QCOMPARE(says(w, "count"), QString("0 sessions"));
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(StatsViewTests)
#include "stats_view_tests.moc"
