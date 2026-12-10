#include "rig.h"

// The stats view of the window; null where it has none.
static QQuickItem *statsView(const Window &w)
{
    return item(w.window->contentItem(), "stats");
}

// A part of the stats view, by its objectName: "heading", "total", "days".
// Null when the view has no such part.
static QQuickItem *part(const Window &w, const QString &name)
{
    QQuickItem *view = statsView(w);
    return view ? item(view, name) : nullptr;
}

// What a part of the stats view says, and nothing when it is out of sight.
static QString says(const Window &w, const QString &name)
{
    const QQuickItem *label = part(w, name);
    return label && label->isVisible() ? label->property("text").toString() : QString();
}

// The page of the stats view, which scrolls as a whole: everything the view
// shows is on it, from the heading to the last row.
static QQuickItem *pageOf(const Window &w)
{
    return part(w, "page");
}

// Scrolls the page, as the wheel would, until an item on it is in sight,
// and no further than that takes.
static void scrollTo(const Window &w, QQuickItem *of)
{
    QQuickItem *page = pageOf(w);
    if (!page || !of)
        return;
    const qreal top = of->mapToItem(page, QPointF()).y(), y = page->property("contentY").toReal();
    if (top < 0)
        page->setProperty("contentY", y + top);
    else if (top + of->height() > page->height())
        page->setProperty("contentY", y + top + of->height() - page->height());
}

// What a figure beside the total says, by its objectName: "count", "daily"
// or "run". The figure with the words under it, as in "21 sessions", "1 h
// 15 min a day on average" or "4 days in a row"; nothing when it is out of
// sight.
static QString figure(const Window &w, const QString &name)
{
    QQuickItem *figure = part(w, name);
    if (!figure || !figure->isVisible())
        return {};
    const QQuickItem *number = item(figure, "figure"), *words = item(figure, "caption");
    return number && words ? number->property("text").toString() + " " + words->property("text").toString() : QString();
}

// What the line under a section's title says, the section by its
// objectName: "dayByDay", "whenYouFocus" or "whereItWent". Nothing where the
// line is left out.
static QString takeaway(const Window &w, const QString &section)
{
    QQuickItem *of = part(w, section);
    const QQuickItem *line = of ? item(of, "takeaway") : nullptr;
    return line && line->isVisible() ? line->property("text").toString() : QString();
}

// The periods the stats view names at its top, in their order: the seven
// days first, whichever side the window is read from.
static QList<QQuickItem *> named(const Window &w)
{
    QQuickItem *view = statsView(w);
    return view ? items(view, "period") : QList<QQuickItem *>();
}

// What each of them says, as in "7 days". With the name of a part, only
// those where that part shows: "chosen", the mark of the chosen period.
static QStringList periods(const Window &w, const QString &showing = {})
{
    QStringList periods;
    for (QQuickItem *period : named(w)) {
        const QQuickItem *shown = showing.isEmpty() ? period : item(period, showing);
        if (period->isVisible() && shown && shown->isVisible())
            periods << period->property("text").toString();
    }
    return periods;
}

// The rows of the groups in the stats view, from the top down, in sight or
// further down the page.
static QList<QQuickItem *> groups(const Window &w)
{
    QQuickItem *view = statsView(w);
    return view ? items(view, "group") : QList<QQuickItem *>();
}

// What a part of a row says: its "name", its "time" or its "share".
static QString says(QQuickItem *row, const QString &name)
{
    const QQuickItem *label = item(row, name);
    return label && label->isVisible() ? label->property("text").toString() : QString();
}

// What each of those rows says, in their order: its name, its time and its
// share, as in "acme/app · 1 h 15 min · 30%", and the row of a task indented
// by two spaces. With the name of a part, only the rows where that part
// shows: "cursor".
static QStringList sayings(const QList<QQuickItem *> &rows, const QString &showing)
{
    QStringList sayings;
    for (QQuickItem *row : rows) {
        const QQuickItem *shown = showing.isEmpty() ? row : item(row, showing);
        if (shown && shown->isVisible())
            sayings << (row->objectName() == "groupTask" ? "  " : "") + says(row, "name") + " · " + says(row, "time")
                           + " · " + says(row, "share");
    }
    return sayings;
}

// What each row says, from the top down, as in "acme/app · 1 h 15 min ·
// 30%". With the name of a part, only the rows where that part shows.
static QStringList rows(const Window &w, const QString &showing = {})
{
    return sayings(groups(w), showing);
}

// Every row of the stats view, from the top down: the groups' and those of
// the tasks of the opened groups.
static QList<QQuickItem *> everyRow(const Window &w)
{
    QQuickItem *view = statsView(w);
    if (!view)
        return {};
    QList<QQuickItem *> rows = items(view, "group") + items(view, "groupTask");
    std::stable_sort(rows.begin(), rows.end(), [](QQuickItem *a, QQuickItem *b) {
        return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
    });
    return rows;
}

// What every row says, from the top down, as rows() has it, with the row of
// a task indented: "  Fix the crash on resume · 50 min · 20%". With the name
// of a part, only the rows where that part shows: "cursor".
static QStringList listed(const Window &w, const QString &showing = {})
{
    return sayings(everyRow(w), showing);
}

// The row the cursor is on, a group's or a task's; null when it is on none,
// or on more than one.
static QQuickItem *underTheCursor(const Window &w)
{
    QList<QQuickItem *> under;
    for (QQuickItem *row : everyRow(w)) {
        const QQuickItem *cursor = item(row, "cursor");
        if (cursor && cursor->isVisible())
            under << row;
    }
    return under.size() == 1 ? under.first() : nullptr;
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

// What the shortcuts list, from the top down: each heading with the keys
// under it, as in "Stats: ← → / H L, ↑ ↓ / K J, Enter, Esc".
static QStringList sections(const Window &w)
{
    QQuickItem *list = item(w.window->contentItem(), "shortcuts");
    if (!list)
        return {};
    const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
    const QList<QQuickItem *> headings = items(list, "heading"), keys = items(list, "key");
    QStringList sections;
    for (qsizetype i = 0; i < headings.size(); ++i) {
        QStringList under;
        for (QQuickItem *key : keys) {
            if (top(key) > top(headings.at(i)) && (i + 1 == headings.size() || top(key) < top(headings.at(i + 1))))
                under << key->property("text").toString();
        }
        sections << headings.at(i)->property("text").toString() + ": " + under.join(", ");
    }
    return sections;
}

// The keys the shortcuts list with what each does, from the top down, as
// in "G: Show or hide the stats": a key and the words beside it.
static QStringList described(const Window &w)
{
    QQuickItem *list = item(w.window->contentItem(), "shortcuts");
    if (!list)
        return {};
    const auto middle = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height() / 2)).y(); };
    const QList<QQuickItem *> descriptions = items(list, "description");
    QStringList described;
    for (QQuickItem *key : items(list, "key")) {
        for (QQuickItem *description : descriptions) {
            if (qAbs(middle(key) - middle(description)) <= description->height() / 2)
                described << key->property("text").toString() + ": " + description->property("text").toString();
        }
    }
    return described;
}

// Ten issues assigned to me, each in a repository of its own: "Issue 1" in
// acme/app1 to "Issue 10" in acme/app10. Handed to a Window, to be done
// before it opens.
static void assignTenIssues(Rig &rig)
{
    switchGitHubOn(rig);
    QList<QJsonObject> issues;
    for (int n = 1; n <= 10; ++n)
        issues << Gh::issue(QString("acme/app%1").arg(n), n, QString("Issue %1").arg(n));
    Gh(rig.dir).assign(issues);
}

// Forty days of a Pomo left open, for a history that is another in each
// period: three focus sessions for a local task on the 10th of March, two of
// no task twenty days later, and one for a second local task twenty days
// after that, on the 19th of April, which is today. The last seven days have
// that one, the last thirty the last three, and all time all six.
static void fortyDays(Rig &rig)
{
    finish(rig, "Lecture 3", 3);
    daysLater(rig, 20);
    finish(rig, "", 2);
    daysLater(rig, 20);
    finish(rig, "Problem set 1");
}

// The same forty days in a Pomo whose task list has two issues, "Fix the
// crash on resume" in acme/app and "Write up the meeting" in home/notes,
// for periods with rows of their own. On the 10th of March, three focus
// sessions for the first issue and five for a local task; twenty days later
// four for the second issue and two of no task; and today, the 19th of
// April, one for the local task.
static void fortyDaysWithIssues(Rig &rig)
{
    finish(rig, "Fix the crash on resume", 3);
    finish(rig, "Lecture 3", 5);
    daysLater(rig, 20);
    finish(rig, "Write up the meeting", 4);
    finish(rig, "", 2);
    daysLater(rig, 20);
    finish(rig, "Lecture 3");
}

// Three issues assigned to me, in two repositories: "Fix the crash on
// resume" and "Draw the icon" in acme/app, and "Write up the meeting" in
// home/notes. Handed to a Window, to be done before it opens.
static void assignThreeIssues(Rig &rig)
{
    switchGitHubOn(rig);
    Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"), Gh::issue("acme/app", 15, "Draw the icon"),
                        Gh::issue("home/notes", 3, "Write up the meeting")});
}

// Ten focus sessions of 25 minutes for those three issues, once a window has
// them, and for two local tasks and no task: two for the first issue, one for
// the second, four for the third, one for each local task and one of no
// task. Every group has a row, and every task one in its group.
static void finishTenSessions(Rig &rig)
{
    finish(rig, "Fix the crash on resume", 2);
    finish(rig, "Draw the icon");
    finish(rig, "Write up the meeting", 4);
    finish(rig, "Lecture 3");
    finish(rig, "Problem set 1");
    finish(rig, "");
}

// The bars by day of the stats view, from the period's first day to today,
// whichever side the window is read from.
static QList<QQuickItem *> days(const Window &w)
{
    QQuickItem *chart = part(w, "days");
    QList<QQuickItem *> days = chart ? items(chart, "day") : QList<QQuickItem *>();
    std::stable_sort(days.begin(), days.end(), [](QQuickItem *a, QQuickItem *b) {
        return a->property("index").toInt() < b->property("index").toInt();
    });
    return days;
}

// What is written by each bar, from the first day to today: "above" it or
// "under" it, and nothing where nothing is. A text of two lines is read as
// one.
static QStringList written(const Window &w, const QString &where)
{
    QStringList written;
    for (QQuickItem *day : days(w))
        written << says(day, where).replace('\n', ' ');
    return written;
}

// How tall each bar is, from the first day to today, in hundredths of the
// tallest; all of them 0 where no bar has any height.
static QList<int> heights(const Window &w)
{
    QList<qreal> tall;
    for (QQuickItem *day : days(w)) {
        const QQuickItem *bar = item(day, "bar");
        tall << (bar && bar->isVisible() ? bar->height() : 0);
    }
    const qreal most = tall.isEmpty() ? 0 : *std::max_element(tall.begin(), tall.end());
    QList<int> heights;
    for (const qreal height : tall)
        heights << (most > 0 ? qRound(100 * height / most) : 0);
    return heights;
}

// What a section of the page is titled, the section by its objectName:
// "Day by day". Nothing when it is out of sight.
static QString titleOf(const Window &w, const QString &section)
{
    QQuickItem *of = part(w, section);
    const QQuickItem *title = of ? item(of, "title") : nullptr;
    return title && title->isVisible() ? title->property("text").toString() : QString();
}

// The rows of the hours, one for each day of the week, from the top.
static QList<QQuickItem *> weekdays(const Window &w)
{
    QQuickItem *hours = part(w, "hours");
    return hours ? items(hours, "weekday") : QList<QQuickItem *>();
}

// The days of the week by those rows, from the top, as in "Mon".
static QStringList weekdayNames(const Window &w)
{
    QStringList names;
    for (QQuickItem *weekday : weekdays(w))
        names << says(weekday, "dayName");
    return names;
}

// The hours of a row of them, from the earliest to the latest, whichever
// side the window is read from.
static QList<QQuickItem *> hoursOf(QQuickItem *weekday)
{
    QList<QQuickItem *> hours = items(weekday, "cell");
    std::stable_sort(hours.begin(), hours.end(), [](QQuickItem *a, QQuickItem *b) {
        return a->property("index").toInt() < b->property("index").toInt();
    });
    return hours;
}

// The hours of a row that had focus, from the earliest, each by the hour of
// the clock it begins at and with how strong its cell is in the accent, in
// hundredths: "12:100", "13:73". An hour of no focus is a faint ground of
// another colour, and isn't listed.
static QStringList focusIn(QQuickItem *weekday, const QColor &accent)
{
    QStringList focus;
    for (QQuickItem *hour : hoursOf(weekday)) {
        const QColor colour = hour->property("color").value<QColor>();
        if (colour.rgb() == accent.rgb())
            focus << QString("%1:%2").arg(hour->property("clock").toInt()).arg(qRound(colour.alphaF() * 100));
    }
    return focus;
}

// The bars over the hours, each of all the days' minutes in one hour, from
// the earliest hour of the day to the latest: a day's hours begin at four in
// the morning, when the day turns, and those after midnight are its last.
static QList<QQuickItem *> hourBars(const Window &w)
{
    QQuickItem *hours = part(w, "hours");
    QList<QQuickItem *> bars = hours ? items(hours, "hourBar") : QList<QQuickItem *>();
    const auto ofTheDay = [](QQuickItem *bar) { return (bar->property("clock").toInt() + 24 - 4) % 24; };
    std::stable_sort(bars.begin(), bars.end(), [&](QQuickItem *a, QQuickItem *b) { return ofTheDay(a) < ofTheDay(b); });
    return bars;
}

// How tall each bar of a row's spark is, in pixels, from the chart's first
// bar to its last; none for a row whose spark is out of sight.
static QList<int> sparkOf(QQuickItem *row)
{
    QQuickItem *spark = row ? item(row, "spark") : nullptr;
    if (!spark || !spark->isVisible())
        return {};
    QList<QQuickItem *> bars = items(spark, "sparkBar");
    std::stable_sort(bars.begin(), bars.end(), [](QQuickItem *a, QQuickItem *b) {
        return a->property("index").toInt() < b->property("index").toInt();
    });
    QList<int> tall;
    for (const QQuickItem *bar : bars)
        tall << qRound(bar->height());
    return tall;
}

// The stats view in the window: G and the way back, the periods, the total
// of the chosen one, the rows of what the focus went to, the cursor, and
// how it looks.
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
        QCOMPARE(periods(w, "chosen"), QStringList{"7 days"});
        QCOMPARE(says(w, "total"), QString("1 h 5 min"));
        QCOMPARE(figure(w, "count"), QString("2 sessions"));

        // It is what `pomo stats` prints for the last seven days.
        const Stats::Counts counts = Stats::counts(w.rig.dir.path(), w.rig.now);
        QCOMPARE(counts.week, 2);
        QCOMPARE(counts.weekMinutes, 65);
        QCOMPARE(counts.all, 4);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTotalSaysHowMuchMoreOrLessItIsThanAsManyDaysBefore()
    {
        // Four focus sessions on Tuesday the 10th of March, and two seven
        // days later, on Tuesday the 17th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 4);
            daysLater(rig, 7);
            finish(rig, "Lecture 3", 2);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QQuickItem *arrow = part(w, "arrow");
        QVERIFY(arrow);

        // The last seven days, from the 11th, had less than the seven before
        // them: the line under the total says how much less, after an arrow
        // that points down.
        QCOMPARE(says(w, "total"), QString("50 min"));
        QCOMPARE(says(w, "comparison"), QString("50 min less than the 7 days before"));
        QVERIFY(arrow->isVisible());
        QCOMPARE(arrow->rotation(), 180.0);

        // Nothing is pressed from here on. Two more sessions make it as much
        // as before, with no arrow; one more makes it more, and the arrow
        // points up.
        finish(w.rig, "Lecture 3", 2);
        QTRY_COMPARE(says(w, "comparison"), QString("As much as the 7 days before"));
        QVERIFY(!arrow->isVisible());
        finish(w.rig, "Lecture 3");
        QTRY_COMPARE(says(w, "comparison"), QString("25 min more than the 7 days before"));
        QVERIFY(arrow->isVisible());
        QCOMPARE(arrow->rotation(), 0.0);

        // The thirty days are compared with the thirty before them, which
        // had none of the sessions.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(says(w, "total"), QString("3 h 45 min"));
        QCOMPARE(says(w, "comparison"), QString("3 h 45 min more than the 30 days before"));

        // All time has nothing before it: the line says since when it runs,
        // the day of the first session, and has no arrow.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(says(w, "comparison"), QString("Since Tuesday, Mar 10"));
        QVERIFY(!arrow->isVisible());

        // In the window's language, here German.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(says(w, "comparison"), QString("Seit Dienstag, 10. März"));
        QTest::keyClick(w.window, Qt::Key_H);
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(says(w, "comparison"), QString("25 Min. mehr als in den 7 Tagen davor"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void threeFiguresBesideTheTotalCountTheSessionsTheDailyAverageAndTheDaysInARow()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and one on each of the three days after Friday: Saturday
        // the 14th, Sunday the 15th and Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "Lecture 3");
            daysLater(rig, 2);
            finish(rig, "Lecture 3");
            daysLater(rig, 1);
            finish(rig, "Lecture 3");
            daysLater(rig, 1);
            finish(rig, "Lecture 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);

        // The seven days had six sessions, two and a half hours: twenty-one
        // minutes a day, and focus on each of the last three days.
        QCOMPARE(says(w, "total"), QString("2 h 30 min"));
        QCOMPARE(figure(w, "count"), QString("6 sessions"));
        QCOMPARE(figure(w, "daily"), QString("21 min a day on average"));
        QCOMPARE(figure(w, "run"), QString("3 days in a row"));

        // The thirty days had the same over more days; all time began on the
        // 10th, seven days ago, and says the most days in a row there have
        // been.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(figure(w, "daily"), QString("5 min a day on average"));
        QCOMPARE(figure(w, "count"), QString("6 sessions"));
        QCOMPARE(figure(w, "run"), QString("3 days in a row"));
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(figure(w, "run"), QString("3 days longest run"));
        QCOMPARE(figure(w, "daily"), QString("21 min a day on average"));
        QCOMPARE(figure(w, "count"), QString("6 sessions"));

        // Nothing is pressed from here on. On Tuesday the 17th, which has
        // had no session yet, the days in a row are those up to yesterday;
        // on Wednesday they are none, and the longest run is what it was.
        QTest::keyClick(w.window, Qt::Key_H);
        QTest::keyClick(w.window, Qt::Key_H);
        w.rig.sleep(march(17, 4, 1) - w.rig.now);
        QTRY_COMPARE(figure(w, "count"), QString("4 sessions"));
        QCOMPARE(figure(w, "daily"), QString("14 min a day on average"));
        QCOMPARE(figure(w, "run"), QString("3 days in a row"));
        w.rig.sleep(march(18, 4, 1) - w.rig.now);
        QTRY_COMPARE(figure(w, "run"), QString("0 days in a row"));
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(figure(w, "run"), QString("3 days longest run"));

        // A session today starts a run of one day.
        QTest::keyClick(w.window, Qt::Key_H);
        QTest::keyClick(w.window, Qt::Key_H);
        w.rig.backend->toggle();
        finish(w.rig, "Lecture 3");
        QTRY_COMPARE(figure(w, "run"), QString("1 day in a row"));
        QCOMPARE(figure(w, "count"), QString("5 sessions"));

        // In the window's language, here German.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(figure(w, "run"), QString("1 Tag in Folge"));
        QCOMPARE(figure(w, "count"), QString("5 Einheiten"));
        QCOMPARE(figure(w, "daily"), QString("18 Min. am Tag im Schnitt"));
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
        QCOMPARE(figure(w, "count"), QString("10 sessions"));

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
        const QQuickItem *firstTrack = item(made.first(), "track");
        QVERIFY(firstTrack);
        for (QQuickItem *row : made) {
            QQuickItem *track = item(row, "track");
            QVERIFY(track);
            QCOMPARE(track->width(), firstTrack->width());
            QVERIFY(track->mapToScene(QPointF()).x() >= 28);
            QVERIFY(track->mapToScene(QPointF(track->width(), 0)).x() <= w.window->width() - 28);
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTimesAndTheSharesOfTheRowsStandInColumns()
    {
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        // Where the times end, in a window of the usual size.
        qreal times = 0;

        // Eleven focus sessions for a local task and one of no task: a
        // share of two digits over one of a single digit, and a time with
        // hours over one without.
        {
            Window w([](Rig &rig) {
                finish(rig, "Lecture 3", 11);
                finish(rig, "");
            });
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTest::keyClick(w.window, Qt::Key_G);
            QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 4 h 35 min · 92%", "No task · 25 min · 8%"}));
            const QList<QQuickItem *> made = groups(w);
            QCOMPARE(made.size(), 2);
            QQuickItem *firstShare = item(made.at(0), "share"), *firstTime = item(made.at(0), "time");
            QQuickItem *firstTrack = item(made.at(0), "track");
            QQuickItem *secondShare = item(made.at(1), "share"), *secondTime = item(made.at(1), "time");
            QVERIFY(firstShare && firstTime && firstTrack && secondShare && secondTime);

            // The shares end in one line, at the end of the row, and so do
            // the times before them, however wide the share beside each is
            // written.
            QTRY_COMPARE(right(firstShare), right(firstTrack));
            QCOMPARE(right(secondShare), right(firstShare));
            QCOMPARE(right(secondTime), right(firstTime));
            times = right(firstTime);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // A share of a hundred, the widest there is, leaves the time where
        // the times were.
        Window w([](Rig &rig) { finish(rig, "Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), QStringList{"Local tasks · 25 min · 100%"});
        QQuickItem *row = groups(w).value(0);
        QVERIFY(row);
        QQuickItem *share = item(row, "share"), *time = item(row, "time"), *track = item(row, "track");
        QVERIFY(share && time && track);
        QTRY_COMPARE(right(time), times);
        QCOMPARE(right(share), right(track));
        QVERIFY(share->width() >= share->property("implicitWidth").toReal());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorMovesOverTheRowsAndThePageScrollsWithIt()
    {
        // Ten repositories, an issue in each: more groups than the window
        // has room for.
        Window w(assignTenIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.tasks.rowCount(), 10);

        // Focus sessions of five minutes: one for the first repository's
        // issue, two for the second's, and so on to ten for the tenth's.
        w.rig.backend->adjust(-20);
        for (int n = 1; n <= 10; ++n)
            finish(w.rig, QString("Issue %1").arg(n), n);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QCOMPARE(says(w, "total"), QString("4 h 35 min"));
        QCOMPARE(figure(w, "count"), QString("55 sessions"));

        // Every group has a row of its own, down to the smallest: none of
        // them is lumped with the rest. They don't all fit, and the page
        // scrolls.
        const QStringList all{"acme/app10 · 50 min · 18%", "acme/app9 · 45 min · 16%", "acme/app8 · 40 min · 15%",
                              "acme/app7 · 35 min · 13%",  "acme/app6 · 30 min · 11%", "acme/app5 · 25 min · 9%",
                              "acme/app4 · 20 min · 7%",   "acme/app3 · 15 min · 5%",  "acme/app2 · 10 min · 4%",
                              "acme/app1 · 5 min · 2%"};
        QQuickItem *page = pageOf(w);
        QVERIFY(page);
        QTRY_COMPARE(everyRow(w).size(), 10);
        QTRY_VERIFY(page->height() > 0);
        QVERIFY(page->property("contentHeight").toReal() > page->height());

        // The cursor is on the first row, and the page at its top, with the
        // total and the charts: the rows are further down. Down and J move
        // the cursor a row down, and the page scrolls to keep its row in
        // sight, all the way to the last row, where it stays.
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.first()});
        QCOMPARE(page->property("contentY").toReal(), 0.0);
        for (int row = 1; row <= 10; ++row) {
            QTest::keyClick(w.window, row % 2 ? Qt::Key_J : Qt::Key_Down);
            QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(std::min(row, 9))});
            QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        }
        QVERIFY(page->property("contentY").toReal() > 0);

        // Up and K move it back up, to the first row. From there they go on
        // to the top of the page.
        for (int row = 8; row >= 0; --row) {
            QTest::keyClick(w.window, row % 2 ? Qt::Key_K : Qt::Key_Up);
            QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(row)});
            QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        }
        QVERIFY(page->property("contentY").toReal() > 0);
        QTest::keyClick(w.window, Qt::Key_K);
        QCOMPARE(rows(w, "cursor"), QStringList{all.first()});
        QCOMPARE(page->property("contentY").toReal(), 0.0);

        // While the shortcuts are over the view the arrows are theirs.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(1)});
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(rows(w, "cursor"), QStringList{all.at(1)});

        // Each time the stats come up the cursor is on the first row, and
        // the page at its top.
        for (int row = 0; row < 8; ++row)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(9)});
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.first()});
        QTRY_COMPARE(page->property("contentY").toReal(), 0.0);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void inTheStatsTheKeysOfTheOtherViewsDoNothingAndTheWindowsAct()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            rig.backend->setTask("Problem set 1");
            rig.backend->setTask("Lecture 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QVERIFY(w.answered());

        // A focus phase paused five minutes in, a minute longer than it
        // began, with a minute more to take back and another to bring back,
        // and the stats shown over it.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));

        // Not one key of the timer acts there, nor one of the task list:
        // the timer stands as it stood, the tasks are the tasks there were,
        // no name is asked for, GitHub is asked nothing, and the stats stay
        // up.
        const QStringList open = openTasks(w.rig.dir);
        QCOMPARE(open.size(), 2);
        const qsizetype asked = w.gh.said().size();
        const auto untouched = [&] {
            return !w.rig.backend->running() && w.rig.backend->phase() == int(Backend::Focus)
                && w.rig.backend->total() == 26 * 60 && w.rig.backend->remaining() == 21 * 60
                && w.rig.backend->completed() == 0 && w.rig.backend->task() == "Lecture 3"
                && openTasks(w.rig.dir) == open && !w.line() && w.view() == "stats" && w.answered()
                && w.gh.said().size() == asked;
        };
        QVERIFY(untouched());
        const QList<QPair<Qt::Key, Qt::KeyboardModifiers>> theirs{
            {Qt::Key_Space, Qt::NoModifier}, {Qt::Key_S, Qt::NoModifier},      {Qt::Key_R, Qt::NoModifier},
            {Qt::Key_R, Qt::ShiftModifier},  {Qt::Key_Plus, Qt::NoModifier},   {Qt::Key_Equal, Qt::NoModifier},
            {Qt::Key_Minus, Qt::NoModifier}, {Qt::Key_X, Qt::NoModifier},      {Qt::Key_A, Qt::NoModifier},
            {Qt::Key_E, Qt::NoModifier},     {Qt::Key_Delete, Qt::NoModifier}, {Qt::Key_Return, Qt::NoModifier},
            {Qt::Key_Enter, Qt::NoModifier}, {Qt::Key_F5, Qt::NoModifier}};
        for (const auto &[key, modifiers] : theirs) {
            QTest::keyClick(w.window, key, modifiers);
            QVERIFY2(untouched(), qPrintable(QKeySequence(key | modifiers).toString()));
        }
        // The arrows are the cursor's here, not the timer's length.
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Down);
        QVERIFY(untouched());
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));

        // The window's own keys act as in any view.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_M);
        QVERIFY(!w.alarm.enabled());
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_D);
        QVERIFY(!w.quiet.enabled());
        QCOMPARE(w.status(), QString("Focus leaves notifications on"));
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("No task"));
        QCOMPARE(w.view(), QString("stats"));
        const QSignalSpy quit(&w.engine, &QQmlEngine::quit);
        QTest::keyClick(w.window, Qt::Key_Q, Qt::ControlModifier);
        QTRY_COMPARE(quit.count(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theShortcutsListTheStatsViewsKeysUnderAHeadingOfTheirOwn()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // Over the stats, the keys of the stats come first, under their
        // name; then those of the other two views, and the window's own,
        // with G among them.
        const QString keys = "← → / H L, ↑ ↓ / K J, Enter, Esc";
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTRY_COMPARE(sections(w), (QStringList{"Stats: " + keys,
                                               "Tasks: ↑ ↓ / K J, Enter, Esc, X, A, E, Delete, F5",
                                               "Timer: Space, S, R, Shift+R, + / ↑, - / ↓, X",
                                               "Everywhere: T, G, N, Ctrl+Z, Ctrl+Shift+Z, M, D, ?, Q, Ctrl+Q"}));
        QCOMPARE(described(w).mid(0, 4), (QStringList{"← → / H L: Change the period", "↑ ↓ / K J: Move the cursor",
                                                      "Enter: Open or close the row", "Esc: Go back"}));
        QVERIFY(described(w).contains("G: Show or hide the stats"));

        // Over the task list and over the timer the view that is up comes
        // first as before, and the stats after the two.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_COMPARE(sections(w).value(0), QString("Tasks: ↑ ↓ / K J, Enter, Esc, X, A, E, Delete, F5"));
        QCOMPARE(sections(w).value(1), QString("Timer: Space, S, R, Shift+R, + / ↑, - / ↓, X"));
        QCOMPARE(sections(w).value(2), "Stats: " + keys);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_COMPARE(sections(w).value(0), QString("Timer: Space, S, R, Shift+R, + / ↑, - / ↓, X"));
        QCOMPARE(sections(w).value(1), QString("Tasks: ↑ ↓ / K J, Enter, Esc, X, A, E, Delete, F5"));
        QCOMPARE(sections(w).value(2), "Stats: " + keys);
        QCOMPARE(sections(w).size(), 4);

        // The heading and the words are in the language.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_Question);
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(sections(w).value(0), "Statistik: " + keys);
        QCOMPARE(described(w).mid(0, 4), (QStringList{"← → / H L: Zeitraum wechseln", "↑ ↓ / K J: Cursor bewegen",
                                                      "Enter: Zeile auf- oder zuklappen", "Esc: Zurück"}));
        QVERIFY(described(w).contains("G: Statistik ein- oder ausblenden"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theBottomLineAndTheTroubleLinesStayUnderTheStats()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QQuickItem *view = statsView(w);
        QQuickItem *status = item(w.window->contentItem(), "status");
        QQuickItem *trouble = item(w.window->contentItem(), "trouble");
        QVERIFY(view && status && trouble);
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };

        // The bottom line is under the view, with its hint and with what
        // Pomo has to say: here, that the alarm is off.
        QVERIFY(status->isVisible());
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));
        QTRY_VERIFY(view->height() > 0 && top(status) >= bottom(view));
        QVERIFY(bottom(status) <= w.window->height());
        QVERIFY(!trouble->isVisible());
        w.alarm.toggle();
        QTRY_COMPARE(w.status(), QString("Alarm off"));

        // Something goes wrong while the stats are up: a focus session ends
        // and the notification can't be shown. The line that says so comes
        // up between the view and the bottom line, and the view makes room.
        w.rig.notifierWorks = false;
        w.rig.backend->setTask("Lecture 3");
        w.rig.backend->toggle();
        w.rig.pass(25 * 60000);
        QTRY_VERIFY(trouble->isVisible());
        QCOMPARE(trouble->property("text").toString(), QString("Couldn't show a notification: notify-send is missing."));
        QTRY_VERIFY(top(trouble) >= bottom(view) && bottom(trouble) <= top(status));
        QVERIFY(bottom(status) <= w.window->height());
        QCOMPARE(w.view(), QString("stats"));
        QCOMPARE(rows(w), QStringList{"Local tasks · 25 min · 100%"});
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
            QCOMPARE(periods(w, "chosen"), QStringList{"7 days"});
            QCOMPARE(says(w, "total"), QString("0 min"));
            QCOMPARE(figure(w, "count"), QString("0 sessions"));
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
        QCOMPARE(figure(w, "count"), QString("0 sessions"));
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
        QCOMPARE(figure(w, "count"), QString("1 session"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withNoSessionTheLinesThatSayWhatThePeriodHadAreLeftOut()
    {
        // A new Pomo, which has nothing to say of any period.
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        const QColor accent = part(w, "heading")->property("color").value<QColor>();

        // The total has nothing to be compared with, and no line under it.
        // The figures beside it are noughts.
        QCOMPARE(says(w, "total"), QString("0 min"));
        QCOMPARE(says(w, "comparison"), QString());
        QCOMPARE(figure(w, "count"), QString("0 sessions"));
        QCOMPARE(figure(w, "daily"), QString("0 min a day on average"));
        QCOMPARE(figure(w, "run"), QString("0 days in a row"));

        // Each part of the page has its title, but no line under it, and
        // the charts are there with nothing in them: bars of no height and
        // no line at their average, and the hours from seven in the morning
        // to eleven at night, every one of them faint.
        QCOMPARE(titleOf(w, "dayByDay"), QString("Day by day"));
        QCOMPARE(titleOf(w, "whenYouFocus"), QString("When you focus"));
        QCOMPARE(titleOf(w, "whereItWent"), QString("Where it went"));
        for (const char *section : {"dayByDay", "whenYouFocus", "whereItWent"})
            QCOMPARE(takeaway(w, section), QString());
        QTRY_COMPARE(heights(w), QList<int>(7, 0));
        QQuickItem *average = part(w, "average"), *word = part(w, "avg");
        QVERIFY(average && word);
        QVERIFY(!average->isVisible() && !word->isVisible());
        QCOMPARE(weekdays(w).size(), 7);
        for (QQuickItem *weekday : weekdays(w)) {
            QCOMPARE(hoursOf(weekday).size(), 16);
            QCOMPARE(hoursOf(weekday).first()->property("clock").toInt(), 7);
            QCOMPARE(hoursOf(weekday).last()->property("clock").toInt(), 22);
            QCOMPARE(focusIn(weekday, accent), QStringList());
        }
        QCOMPARE(hourBars(w).size(), 16);
        for (QQuickItem *bar : hourBars(w))
            QCOMPARE(bar->height(), 0.0);
        // Only the line in place of the rows says anything of the period.
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));

        // So it is with all time, whose longest run is none.
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(figure(w, "run"), QString("0 days longest run"));
        QCOMPARE(says(w, "comparison"), QString());
        QCOMPARE(titleOf(w, "dayByDay"), QString("Week by week"));
        for (const char *section : {"dayByDay", "whenYouFocus", "whereItWent"})
            QCOMPARE(takeaway(w, section), QString());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsFollowTheThemeTheLayoutAndTheLanguage()
    {
        // The line of stats that have no session is in the language, here
        // in German, and in the language's digits, here in Persian ones.
        {
            Window w;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));
            write(w.rig.dir.filePath("language"), "de\n");
            QTRY_COMPARE(says(w, "empty"), QString("In den letzten 7 Tagen wurde keine Fokusphase abgeschlossen."));
            QCOMPARE(figure(w, "count"), QString("0 Einheiten"));
            write(w.rig.dir.filePath("language"), "fa\n");
            QTRY_COMPARE(says(w, "empty"), QString("No focus sessions finished in the last ۷ days."));
            // And so is the line of each other period.
            write(w.rig.dir.filePath("language"), "de\n");
            QTRY_COMPARE(figure(w, "count"), QString("0 Einheiten"));
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(says(w, "empty"), QString("In den letzten 30 Tagen wurde keine Fokusphase abgeschlossen."));
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(says(w, "empty"), QString("Es wurde noch keine Fokusphase abgeschlossen."));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Two focus sessions for an issue and one for a local task.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), QStringList{"acme/app#12"});
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Lecture 3");
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), (QStringList{"acme/app · 50 min · 67%", "Local tasks · 25 min · 33%"}));
        QCOMPARE(says(w, "heading"), QString("Stats"));

        // The parts of the second row, whose bar is the shorter one, as
        // they are now: a list that turns around makes its rows anew. None
        // while there is no second row: whole() says that each part is
        // there, and is asked before they are read.
        const auto of = [&](const char *name) {
            QQuickItem *row = groups(w).value(1);
            return row ? item(row, name) : nullptr;
        };
        const auto whole = [&] { return of("bar") && of("track") && of("name") && of("time") && of("share"); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto colour = [](QQuickItem *of) { return of->property("color").value<QColor>(); };
        QQuickItem *heading = part(w, "heading"), *total = part(w, "total");
        QVERIFY(whole() && heading && total);

        // The bars and the heading are in the theme's accent, the total in
        // its foreground, and the tracks in the foreground made faint; and
        // in another theme's colours as soon as there is one.
        QCOMPARE(colour(of("bar")), QColor("#FFD60A"));
        QCOMPARE(colour(heading), QColor("#FFD60A"));
        QVERIFY(QDir(w.rig.dir.path()).mkpath("theme"));
        write(w.rig.dir.filePath("theme/colors.toml"), "accent = \"#112233\"\nbackground = \"#fafafa\"\nforeground = \"#202020\"\n");
        QTRY_COMPARE(colour(of("bar")), QColor("#112233"));
        QCOMPARE(colour(heading), QColor("#112233"));
        QCOMPARE(colour(total), QColor("#202020"));
        QCOMPARE(colour(of("track")).rgb(), QColor("#202020").rgb());
        QVERIFY(colour(of("track")).alphaF() > 0 && colour(of("track")).alphaF() < 0.25);
        QCOMPARE(colour(of("name")).rgb(), QColor("#202020").rgb());

        // The periods stand in a track of the foreground made faint. The
        // chosen one is written in the foreground, on a mark that is the
        // same colour less faint than the track; the others are written
        // quieter, and have no mark.
        QQuickItem *track = part(w, "periods"), *chosen = named(w).value(0), *other = named(w).value(1);
        QQuickItem *last = named(w).value(2);
        QVERIFY(track && chosen && other && last);
        const QQuickItem *mark = item(chosen, "chosen"), *otherMark = item(other, "chosen");
        QVERIFY(mark && otherMark);
        QVERIFY(mark->isVisible() && !otherMark->isVisible());
        QCOMPARE(colour(chosen), QColor("#202020"));
        QVERIFY(colour(other) != colour(chosen));
        QCOMPARE(colour(track).rgb(), QColor("#202020").rgb());
        QCOMPARE(mark->property("color").value<QColor>().rgb(), QColor("#202020").rgb());
        QVERIFY(colour(track).alphaF() > 0 && colour(track).alphaF() < mark->property("color").value<QColor>().alphaF());
        QVERIFY(mark->property("color").value<QColor>().alphaF() < 0.25);
        // The track holds the three of them, and the mark is as large as
        // the period it is on.
        QVERIFY(left(track) <= left(chosen) && right(last) <= right(track));
        QCOMPARE(mark->width(), chosen->width());
        QCOMPARE(mark->height(), chosen->height());

        // Left to right a row starts with its name, and the time and the
        // share come after it; the bar starts at the left end of its track.
        const auto startsFrom = [&] { return of("name")->property("effectiveHorizontalAlignment").toInt(); };
        QVERIFY(right(of("name")) <= left(of("time")) && right(of("time")) <= left(of("share")));
        QCOMPARE(left(of("bar")), left(of("track")));
        QVERIFY(right(of("bar")) < right(of("track")));
        QCOMPARE(startsFrom(), int(Qt::AlignLeft));

        // Persian is read from the right: there the name is on the right
        // and starts from there, whatever it is written in, and the bar
        // starts at the right end of its track. The numbers are in Persian
        // digits, all of them.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(groups(w).size() == 2 && whole() && left(of("name")) >= right(of("time")));
        QVERIFY(left(of("time")) >= right(of("share")));
        QVERIFY(left(of("share")) >= 28 && right(of("name")) <= w.window->width() - 28);
        QTRY_COMPARE(right(of("bar")), right(of("track")));
        QVERIFY(left(of("bar")) > left(of("track")));
        QCOMPARE(startsFrom(), int(Qt::AlignRight));
        QCOMPARE(periods(w), (QStringList{"۷ days", "۳۰ days", "All time"}));
        QCOMPARE(says(w, "total"), QString("۱ h ۱۵ min"));
        QCOMPARE(figure(w, "count"), QString("۳ sessions"));
        QCOMPARE(rows(w), (QStringList{"acme/app · ۵۰ min · ۶۷%", "Local tasks · ۲۵ min · ۳۳%"}));

        // And what the view says is in the language: here German, with the
        // row of no task, which a focus session makes meanwhile.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(says(w, "heading"), QString("Statistik"));
        QCOMPARE(periods(w), (QStringList{"7 Tage", "30 Tage", "Gesamt"}));
        QCOMPARE(says(w, "total"), QString("1 Std. 15 Min."));
        QCOMPARE(figure(w, "count"), QString("3 Einheiten"));
        QTRY_COMPARE(rows(w), (QStringList{"acme/app · 50 Min. · 67 %", "Lokale Aufgaben · 25 Min. · 33 %"}));
        QTRY_VERIFY(whole() && right(of("name")) <= left(of("time")));
        QCOMPARE(left(of("bar")), left(of("track")));
        QCOMPARE(startsFrom(), int(Qt::AlignLeft));
        finish(w.rig, "");
        QTRY_COMPARE(rows(w), (QStringList{"acme/app · 50 Min. · 50 %", "Lokale Aufgaben · 25 Min. · 25 %",
                                           "Keine Aufgabe · 25 Min. · 25 %"}));
        QCOMPARE(says(w, "total"), QString("1 Std. 40 Min."));
        QCOMPARE(figure(w, "count"), QString("4 Einheiten"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsStayReadableInTheSmallestWindow()
    {
        // Four focus sessions for the issue of a repository with a long
        // name and one for a local task, in German, whose times are the
        // longest to write.
        const QString longest = "international-timekeeping-society/history-of-timekeeping-handbook";
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue(longest, 7, "Write the chapter on water clocks")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 1);
        finish(w.rig, "Write the chapter on water clocks", 4);
        finish(w.rig, "Lecture 3");
        write(w.rig.dir.filePath("language"), "de\n");
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_G);
        QQuickItem *list = part(w, "groups"), *page = pageOf(w);
        QVERIFY(list && page);
        QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);
        QTRY_COMPARE(rows(w), (QStringList{longest + " · 1 Std. 40 Min. · 80 %", "Lokale Aufgaben · 25 Min. · 20 %"}));
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };

        // The long name is cut short in its one line, and what is left of
        // it is still a good part of the row.
        QQuickItem *first = groups(w).value(0), *second = groups(w).value(1);
        QVERIFY(first && second);
        QQuickItem *name = item(first, "name"), *time = item(first, "time"), *share = item(first, "share");
        QQuickItem *track = item(first, "track");
        QVERIFY(name && time && share && track);
        QTRY_VERIFY(name->property("truncated").toBool());
        QCOMPARE(name->property("lineCount").toInt(), 1);
        QVERIFY(left(name) >= 28 && name->width() >= 100);

        // The time and the share are there whole, after the name and inside
        // the window, and the track is as long as the row.
        for (QQuickItem *label : {time, share}) {
            const QByteArray whole = label->objectName().toUtf8();
            // The row is laid out a moment after its words have changed.
            QTRY_VERIFY2(label->width() >= label->property("implicitWidth").toReal(), whole.constData());
            QVERIFY2(label->isVisible() && !label->property("truncated").toBool(), whole.constData());
            QVERIFY2(left(label) >= right(name) && right(label) <= 360 - 28, whole.constData());
        }
        QVERIFY(right(time) <= left(share));
        QVERIFY(left(track) >= 28 && right(track) <= 360 - 28);
        QCOMPARE(left(track), left(name));
        QCOMPARE(right(track), right(share));
        // The rows are one under the other, further down the page, and come
        // in sight as the cursor goes down to them.
        QVERIFY(top(second) >= bottom(first));
        QTest::keyClick(w.window, Qt::Key_J);
        QTRY_VERIFY(inSight(first, page) && inSight(second, page));
        QTest::keyClick(w.window, Qt::Key_K);
        QTest::keyClick(w.window, Qt::Key_K);
        QTRY_COMPARE(page->property("contentY").toReal(), 0.0);

        // What is over the rows is whole and in the window, at the top of
        // the page: the heading, the total and the figures beside it, each
        // written smaller where the room is too narrow for it.
        QVERIFY(part(w, "heading") && part(w, "total"));
        QList<QQuickItem *> whole{part(w, "heading"), part(w, "total")};
        for (const char *figure : {"count", "daily", "run"}) {
            QQuickItem *tile = part(w, figure);
            QVERIFY2(tile && item(tile, "figure") && item(tile, "caption"), figure);
            whole << item(tile, "figure") << item(tile, "caption");
        }
        for (QQuickItem *label : whole) {
            const QByteArray name = label->objectName().toUtf8();
            QVERIFY2(label->isVisible() && !label->property("truncated").toBool(), name.constData());
            QVERIFY2(left(label) >= 28 && right(label) <= 360 - 28 && top(label) >= 28, name.constData());
        }
        QCOMPARE(says(w, "total"), QString("2 Std. 5 Min."));
        QCOMPARE(figure(w, "daily"), QString("18 Min. am Tag im Schnitt"));
        QQuickItem *heading = part(w, "heading"), *total = part(w, "total"), *count = part(w, "count");
        QQuickItem *status = item(w.window->contentItem(), "status");
        QVERIFY(heading && total && count && status);
        QVERIFY(top(list) >= bottom(count));
        // The page ends over the bottom line, which stays in the window.
        QVERIFY(top(status) >= bottom(page) && bottom(status) <= 480 - 28 + 0.5);

        // The three periods are whole, side by side in their track and in
        // the window, in each language Pomo is written in: their names are
        // not equally long in all of them.
        const QList<QStringList> written{{"de", "7 Tage", "30 Tage", "Gesamt"},
                                         {"en", "7 days", "30 days", "All time"},
                                         {"da", "7 dage", "30 dage", "Al tid"},
                                         {"es-MX", "7 días", "30 días", "Desde siempre"},
                                         {"fr", "7 jours", "30 jours", "Depuis le début"},
                                         {"ru", "7 дней", "30 дней", "Всё время"}};
        QQuickItem *switcher = part(w, "periods");
        QVERIFY(switcher);
        for (const QStringList &language : written) {
            const QByteArray in = language.first().toUtf8();
            write(w.rig.dir.filePath("language"), in + "\n");
            QTRY_COMPARE(periods(w), language.mid(1));
            const QList<QQuickItem *> three = named(w);
            QCOMPARE(three.size(), 3);
            // They are laid out a moment after their words have changed.
            QTRY_VERIFY2(right(three.at(2)) <= right(switcher) && left(switcher) <= left(three.at(0)), in);
            for (QQuickItem *period : three) {
                QVERIFY2(!period->property("truncated").toBool(), in);
                QTRY_VERIFY2(period->width() >= period->property("implicitWidth").toReal(), in);
                QVERIFY2(top(period) >= bottom(heading) && bottom(period) <= top(total), in);
            }
            QVERIFY2(right(three.at(0)) <= left(three.at(1)) && right(three.at(1)) <= left(three.at(2)), in);
            QVERIFY2(left(switcher) >= 28 && right(switcher) <= 360 - 28, in);
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aWideWindowHasTheChartsOnOneSideAndTheRowsOnTheOther()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w).size(), 4);
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        QQuickItem *days = part(w, "dayByDay"), *hours = part(w, "whenYouFocus"), *rows = part(w, "whereItWent");
        QQuickItem *heading = part(w, "heading"), *comparison = part(w, "comparison");
        QQuickItem *count = part(w, "count"), *daily = part(w, "daily"), *run = part(w, "run");
        QVERIFY(days && hours && rows && heading && comparison && count && daily && run);
        QCOMPARE(says(w, "comparison"), QString("4 h 10 min more than the 7 days before"));

        // In a window of the usual size the page is one column: the figures
        // under the total and its line, and the rows under the hours, as
        // wide as the charts.
        QTRY_VERIFY(top(count) >= bottom(comparison));
        QVERIFY(top(rows) >= bottom(hours));
        QCOMPARE(left(rows), left(days));
        QCOMPARE(right(rows), right(days));
        QCOMPARE(top(heading), 28.0);

        // Wide enough, it is two: on the left the days and the hours, which
        // have more of the room, and on the right what the focus went to,
        // from the same height, 64 pixels from them. The figures stand over
        // the rows, and end level with the total's line. The margins have
        // grown with the window.
        w.window->resize(1200, 800);
        QTRY_COMPARE(left(rows), right(days) + 64);
        QCOMPARE(top(rows), top(days));
        QCOMPARE(left(hours), left(days));
        QVERIFY(top(hours) >= bottom(days));
        QVERIFY(days->width() > rows->width());
        QCOMPARE(left(days), 48.0);
        QCOMPARE(right(rows), 1200.0 - 48);
        QCOMPARE(top(heading), 36.0);
        QCOMPARE(left(count), left(rows));
        QVERIFY(right(comparison) <= right(days));
        QCOMPARE(std::max({bottom(count), bottom(daily), bottom(run)}), bottom(comparison));

        // Wider still, the page is no wider than 1440 pixels, in the middle
        // of the window.
        w.window->resize(2048, 1152);
        QTRY_COMPARE(right(rows) - left(days), 1440.0);
        QCOMPARE(left(days), (2048 - 1440) / 2.0);
        QCOMPARE(top(heading), 56.0);

        // Read from the right, the charts are on the right, and the rows and
        // the figures on the left.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(left(days), right(rows) + 64);
        QCOMPARE(top(rows), top(days));
        QCOMPARE(left(rows), (2048 - 1440) / 2.0);
        QCOMPARE(right(count), right(rows));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsAreOfTheDayItIsWhenTheyComeUp()
    {
        // Two focus sessions at noon on the 10th of March. Then the lid is
        // closed for a week over a timer that stands still, and opened on
        // the morning of the 17th: nothing has told Pomo of the days yet.
        Window w([](Rig &rig) { finish(rig, "Lecture 3", 2); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.rig.now = march(17, 9);

        // The stats that come up are the 17th's, which has no session in
        // its seven days.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTRY_COMPARE(says(w, "total"), QString("0 min"));
        QCOMPARE(figure(w, "count"), QString("0 sessions"));
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));
        QCOMPARE(rows(w), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSessionThatFinishesWhileTheStatsAreUpIsCountedAtOnce()
    {
        // Two focus sessions for an issue and one for a local task.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), QStringList{"acme/app#12"});
        finish(w.rig, "Fix the crash on resume", 2);
        finish(w.rig, "Lecture 3");

        // The stats are up, and the cursor on the second of their two rows.
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), (QStringList{"acme/app · 50 min · 67%", "Local tasks · 25 min · 33%"}));
        QCOMPARE(says(w, "total"), QString("1 h 15 min"));
        QCOMPARE(figure(w, "count"), QString("3 sessions"));
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(rows(w, "cursor"), QStringList{"Local tasks · 25 min · 33%"});

        // Nothing is pressed from here on. A focus session finishes for the
        // local task, and is in the total and in its row at once.
        finish(w.rig, "Lecture 3");
        QTRY_COMPARE(rows(w), (QStringList{"acme/app · 50 min · 50%", "Local tasks · 50 min · 50%"}));
        QCOMPARE(says(w, "total"), QString("1 h 40 min"));
        QCOMPARE(figure(w, "count"), QString("4 sessions"));
        QCOMPARE(rows(w, "cursor"), QStringList{"Local tasks · 50 min · 50%"});

        // With one more the local tasks have the most minutes: their row is
        // the first now and its bar the full one, and the cursor has gone
        // with its group.
        finish(w.rig, "Lecture 3");
        QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 1 h 15 min · 60%", "acme/app · 50 min · 40%"}));
        QCOMPARE(says(w, "total"), QString("2 h 5 min"));
        QCOMPARE(figure(w, "count"), QString("5 sessions"));
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"Local tasks · 1 h 15 min · 60%"});
        QCOMPARE(filled(groups(w).at(0)), 1.0);
        QCOMPARE(filled(groups(w).at(1)), 2.0 / 3);

        // A session of no task makes a row where there was none.
        finish(w.rig, "");
        QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 1 h 15 min · 50%", "acme/app · 50 min · 33%",
                                           "No task · 25 min · 17%"}));
        QCOMPARE(says(w, "total"), QString("2 h 30 min"));
        QCOMPARE(figure(w, "count"), QString("6 sessions"));
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"Local tasks · 1 h 15 min · 50%"});
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLongPageStaysWhereItIsWhenASessionFinishes()
    {
        // Ten groups, of five minutes for the first repository to fifty for
        // the tenth, and the cursor on the eighth row, which has scrolled
        // the page.
        Window w(assignTenIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.tasks.rowCount(), 10);
        w.rig.backend->adjust(-20);
        for (int n = 1; n <= 10; ++n)
            finish(w.rig, QString("Issue %1").arg(n), n);
        QTest::keyClick(w.window, Qt::Key_G);
        QQuickItem *page = pageOf(w);
        QVERIFY(page);
        for (int press = 0; press < 7; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app3 · 15 min · 5%"});
        QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        // Where the cursor's row is in the window, looked up each time: the
        // rows are made anew when the stats change. Nowhere for no row.
        const auto cursorAt = [&] {
            const QQuickItem *row = underTheCursor(w);
            return row ? row->mapToScene(QPointF()).y() : qQNaN();
        };
        const qreal scrolled = page->property("contentY").toReal();
        const qreal place = cursorAt();
        QVERIFY(!qIsNaN(place));
        QVERIFY(scrolled > 0);

        // A focus session finishes for the issue of the last row, which
        // puts that row before the one above it. The page is where it was,
        // and the cursor's row in its place.
        finish(w.rig, "Issue 1");
        QTRY_COMPARE(says(w, "total"), QString("4 h 40 min"));
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app3 · 15 min · 5%"});
        QTRY_COMPARE(cursorAt(), place);
        QCOMPARE(page->property("contentY").toReal(), scrolled);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app1 · 10 min · 4%"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app2 · 10 min · 4%"});

        // The page stays where it was when the cursor's row is out of sight
        // as well: here at its top, with the total and the charts, as the
        // stats come up.
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(page->property("contentY").toReal(), 0.0);
        QVERIFY(!inSight(underTheCursor(w), page));
        finish(w.rig, "Issue 2");
        QTRY_COMPARE(says(w, "total"), QString("4 h 45 min"));
        QTRY_COMPARE(rows(w).mid(7), (QStringList{"acme/app2 · 15 min · 5%", "acme/app3 · 15 min · 5%",
                                                  "acme/app1 · 10 min · 4%"}));
        QTest::qWait(50);
        QCOMPARE(page->property("contentY").toReal(), 0.0);
        QCOMPARE(rows(w, "cursor"), QStringList{"acme/app10 · 50 min · 18%"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorIsOnARowStillWhenItsGroupHasGone()
    {
        // A focus session of no task on the 10th of March and two for a
        // local task on the 11th, and the cursor on the second of the two
        // rows.
        Window w([](Rig &rig) {
            finish(rig, "");
            daysLater(rig, 1);
            finish(rig, "Lecture 3", 2);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 50 min · 67%", "No task · 25 min · 33%"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(rows(w, "cursor"), QStringList{"No task · 25 min · 33%"});

        // The day turns to the 17th, whose seven days no longer have the
        // 10th: the cursor's group has gone, and the cursor is on the row
        // that is left.
        w.rig.sleep(march(17, 4, 1) - w.rig.now);
        QTRY_COMPARE(rows(w), QStringList{"Local tasks · 50 min · 100%"});
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"Local tasks · 50 min · 100%"});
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
        QCOMPARE(figure(w, "count"), QString("0 sessions"));
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsMoveOnByThemselvesAfterANightWithTheLidClosed()
    {
        // Two focus sessions at noon on the 10th of March, the stats left
        // up, and the timer standing still: the break waits to be started.
        Window w([](Rig &rig) { finish(rig, "Lecture 3", 2); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), QStringList{"Local tasks · 50 min · 100%"});
        QVERIFY(!w.rig.backend->running());

        // The lid is closed until the morning of the 17th. While the
        // computer sleeps nothing of Pomo's runs, and its own timers count
        // none of that time; a timer that stands still has no tick to come
        // after it either. So the clock moves on and nothing is told, where
        // rig.sleep() would tick the timer.
        w.rig.now = march(17, 9);

        // The lid is opened, and nothing is pressed. The view moves on by
        // itself to the 17th, whose seven days have no session.
        QTRY_COMPARE(rows(w), QStringList());
        QCOMPARE(says(w, "total"), QString("0 min"));
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void thePeriodsAreNamedAtTheTopWithTheChosenOneMarked()
    {
        Window w([](Rig &rig) { finish(rig, "Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));

        // The three periods, the shortest first, and the mark on the one
        // the view comes up with: the last seven days.
        QCOMPARE(periods(w), (QStringList{"7 days", "30 days", "All time"}));
        QCOMPARE(periods(w, "chosen"), QStringList{"7 days"});

        // They are at the top of the view, under its heading and over the
        // total: one beside the other in that order, inside the window.
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        const QList<QQuickItem *> three = named(w);
        QCOMPARE(three.size(), 3);
        QQuickItem *heading = part(w, "heading"), *total = part(w, "total");
        QVERIFY(heading && total);
        QTRY_VERIFY(top(three.first()) >= bottom(heading) && total->height() > 0);
        for (QQuickItem *period : three) {
            QCOMPARE(top(period), top(three.first()));
            QVERIFY(bottom(period) <= top(total));
            QVERIFY(period->width() >= period->property("implicitWidth").toReal());
        }
        QVERIFY(left(three.at(0)) >= 28 && right(three.at(0)) <= left(three.at(1)));
        QVERIFY(right(three.at(1)) <= left(three.at(2)) && right(three.at(2)) <= w.window->width() - 28);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void lAndTheRightArrowChooseTheNextPeriodAndHAndTheLeftArrowTheOneBefore()
    {
        Window w(fortyDays);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));

        // What the view says of a period: which one is marked, and its
        // total, as time and as sessions.
        const auto shown = [&] { return periods(w, "chosen") << says(w, "total") << figure(w, "count"); };
        const QStringList seven{"7 days", "25 min", "1 session"}, thirty{"30 days", "1 h 15 min", "3 sessions"},
            all{"All time", "2 h 30 min", "6 sessions"};
        QCOMPARE(shown(), seven);

        // L chooses the next period and the right arrow the one after it,
        // which is the last: there neither key does anything.
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(shown(), thirty);
        QTest::keyClick(w.window, Qt::Key_Right);
        QCOMPARE(shown(), all);
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(shown(), all);
        QTest::keyClick(w.window, Qt::Key_Right);
        QCOMPARE(shown(), all);

        // H chooses the one before and the left arrow the one before that,
        // which is the first: there neither key does anything.
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(shown(), thirty);
        QTest::keyClick(w.window, Qt::Key_Left);
        QCOMPARE(shown(), seven);
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(shown(), seven);
        QTest::keyClick(w.window, Qt::Key_Left);
        QCOMPARE(shown(), seven);

        // Each key goes both ways through all three.
        QTest::keyClick(w.window, Qt::Key_Right);
        QTest::keyClick(w.window, Qt::Key_Right);
        QCOMPARE(shown(), all);
        QTest::keyClick(w.window, Qt::Key_Left);
        QTest::keyClick(w.window, Qt::Key_Left);
        QCOMPARE(shown(), seven);
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(shown(), all);
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(shown(), thirty);

        // While the shortcuts are over the view its keys are off, these
        // four as well.
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        for (const Qt::Key key : {Qt::Key_L, Qt::Key_Right, Qt::Key_H, Qt::Key_Left})
            QTest::keyClick(w.window, key);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(shown(), thirty);

        // Choosing a period is looking, and changes nothing of the timer.
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->task(), QString("Problem set 1"));
        QCOMPARE(readFile(w.rig.backend->historyFile()).count('\n'), 6);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aClickOnAPeriodChoosesIt()
    {
        Window w(fortyDays);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        const auto shown = [&] { return periods(w, "chosen") << says(w, "total") << figure(w, "count"); };
        const QStringList seven{"7 days", "25 min", "1 session"}, thirty{"30 days", "1 h 15 min", "3 sessions"},
            all{"All time", "2 h 30 min", "6 sessions"};
        QCOMPARE(shown(), seven);
        // A click on the middle of a period, by its place among the three.
        const auto click = [&](int place) {
            QQuickItem *period = named(w).value(place);
            QVERIFY(period && period->width() > 0);
            QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier,
                              period->mapToScene(QPointF(period->width() / 2, period->height() / 2)).toPoint());
        };
        QTRY_VERIFY(named(w).size() == 3 && named(w).last()->width() > 0);

        // A click on a period chooses it, whichever one was chosen: the
        // last from the first, the first from the last, and the middle one.
        click(2);
        QTRY_COMPARE(shown(), all);
        click(0);
        QTRY_COMPARE(shown(), seven);
        click(1);
        QTRY_COMPARE(shown(), thirty);
        // On the chosen one it changes nothing.
        click(1);
        QTest::qWait(50);
        QCOMPARE(shown(), thirty);
        QTRY_COMPARE(rows(w), (QStringList{"No task · 50 min · 67%", "Local tasks · 25 min · 33%"}));
        // The keys go on from the period that was clicked.
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(shown(), all);

        // The click that closes the shortcuts is not a click on the period
        // under them.
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        click(0);
        QTRY_VERIFY(!w.window->property("helpVisible").toBool());
        QTest::qWait(50);
        QCOMPARE(shown(), all);
        click(0);
        QTRY_COMPARE(shown(), seven);
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void inAWindowReadFromTheRightAKeyChoosesThePeriodOnItsOwnSide()
    {
        // Persian is read from the right, and written here in its digits.
        Window w(fortyDays);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        write(w.rig.dir.filePath("language"), "fa\n");
        QTest::keyClick(w.window, Qt::Key_G);
        const auto shown = [&] { return periods(w, "chosen") << says(w, "total") << figure(w, "count"); };
        const QStringList seven{"۷ days", "۲۵ min", "۱ session"}, thirty{"۳۰ days", "۱ h ۱۵ min", "۳ sessions"},
            all{"All time", "۲ h ۳۰ min", "۶ sessions"};
        QTRY_COMPARE(shown(), seven);

        // There the periods start on the right: the seven days, and each
        // period after it further left.
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const QList<QQuickItem *> three = named(w);
        QCOMPARE(three.size(), 3);
        QTRY_VERIFY(three.at(2)->width() > 0 && left(three.at(0)) >= right(three.at(1)));
        QVERIFY(left(three.at(1)) >= right(three.at(2)));
        QVERIFY(left(three.at(2)) >= 28 && right(three.at(0)) <= w.window->width() - 28);

        // A key chooses the period on its own side still: the left arrow
        // and H the one further left, which there is the next one, up to
        // the last.
        QTest::keyClick(w.window, Qt::Key_Left);
        QCOMPARE(shown(), thirty);
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(shown(), all);
        QTest::keyClick(w.window, Qt::Key_Left);
        QCOMPARE(shown(), all);
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(shown(), all);

        // And the right arrow and L the one further right, the one before,
        // back to the first.
        QTest::keyClick(w.window, Qt::Key_Right);
        QCOMPARE(shown(), thirty);
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(shown(), seven);
        QTest::keyClick(w.window, Qt::Key_Right);
        QCOMPARE(shown(), seven);
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(shown(), seven);

        // A click chooses the period it is on, wherever that one stands.
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier,
                          three.at(2)->mapToScene(QPointF(three.at(2)->width() / 2, three.at(2)->height() / 2)).toPoint());
        QTRY_COMPARE(shown(), all);

        // In a language read from the left the keys are as they were: the
        // left arrow chooses the period before.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(periods(w, "chosen"), QStringList{"Gesamt"});
        QTRY_VERIFY(right(named(w).at(0)) <= left(named(w).at(1)));
        QTest::keyClick(w.window, Qt::Key_Left);
        QCOMPARE(periods(w, "chosen"), QStringList{"30 Tage"});
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(periods(w, "chosen"), QStringList{"Gesamt"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTotalAndTheRowsAreThoseOfTheChosenPeriod()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "home/notes#3"}));
        fortyDaysWithIssues(w.rig);
        QCOMPARE(readFile(w.rig.backend->historyFile()).count('\n'), 15);
        QTest::keyClick(w.window, Qt::Key_G);
        // How much of its track the bar of each row fills, from the top, in
        // hundredths.
        const auto bars = [&] {
            QList<int> bars;
            for (QQuickItem *row : groups(w))
                bars << qRound(filled(row) * 100);
            return bars;
        };

        // The last seven days have today's one session, and its one row.
        QCOMPARE(periods(w, "chosen"), QStringList{"7 days"});
        QCOMPARE(says(w, "total"), QString("25 min"));
        QCOMPARE(figure(w, "count"), QString("1 session"));
        QTRY_COMPARE(rows(w), QStringList{"Local tasks · 25 min · 100%"});
        QTRY_COMPARE(bars(), QList<int>{100});

        // The last thirty days have what was twenty days ago as well: the
        // total is of both days, and so are the rows, with their order,
        // their shares of that total, and their bars against the longest
        // of them.
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(periods(w, "chosen"), QStringList{"30 days"});
        QCOMPARE(says(w, "total"), QString("2 h 55 min"));
        QCOMPARE(figure(w, "count"), QString("7 sessions"));
        QTRY_COMPARE(rows(w), (QStringList{"home/notes · 1 h 40 min · 57%", "No task · 50 min · 29%",
                                           "Local tasks · 25 min · 14%"}));
        QTRY_COMPARE(bars(), (QList<int>{100, 50, 25}));

        // All time has the forty days. The local tasks, the last row of
        // the thirty days, took the most of all, and the repository of
        // forty days ago has a row.
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(periods(w, "chosen"), QStringList{"All time"});
        QCOMPARE(says(w, "total"), QString("6 h 15 min"));
        QCOMPARE(figure(w, "count"), QString("15 sessions"));
        QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 2 h 30 min · 40%", "home/notes · 1 h 40 min · 27%",
                                           "acme/app · 1 h 15 min · 20%", "No task · 50 min · 13%"}));
        QTRY_COMPARE(bars(), (QList<int>{100, 67, 50, 33}));

        // That total is what `pomo stats` prints for all time, and the rows
        // are the lines of `pomo stats --by-repository`.
        const Stats::Counts counts = Stats::counts(w.rig.dir.path(), w.rig.now);
        QCOMPARE(counts.all, 15);
        QCOMPARE(counts.allMinutes, 6 * 60 + 15);
        QStringList lines;
        for (const Stats::Group &group : Stats::byRepository(w.rig.dir.path())) {
            const QString name = group.kind == Stats::Group::Repository ? group.name
                                 : group.kind == Stats::Group::LocalTasks ? "(local tasks)" : "(no task)";
            lines << QString("%1: %2 min").arg(name).arg(group.minutes);
        }
        QCOMPARE(lines, (QStringList{"(local tasks): 150 min", "home/notes: 100 min", "acme/app: 75 min",
                                     "(no task): 50 min"}));

        // And back: each period has its own again.
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(says(w, "total"), QString("2 h 55 min"));
        QTRY_COMPARE(rows(w).size(), 3);
        QTRY_COMPARE(bars(), (QList<int>{100, 50, 25}));
        QTest::keyClick(w.window, Qt::Key_H);
        QCOMPARE(says(w, "total"), QString("25 min"));
        QTRY_COMPARE(rows(w), QStringList{"Local tasks · 25 min · 100%"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whenThePeriodChangesTheCursorStaysOnItsRowOrGoesToTheFirst()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "home/notes#3"}));
        fortyDaysWithIssues(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        const QStringList thirty{"home/notes · 1 h 40 min · 57%", "No task · 50 min · 29%", "Local tasks · 25 min · 14%"},
            all{"Local tasks · 2 h 30 min · 40%", "home/notes · 1 h 40 min · 27%", "acme/app · 1 h 15 min · 20%",
                "No task · 50 min · 13%"};

        // The cursor is on the one row of the last seven days, the local
        // tasks'. In the last thirty that row is the third, and in all time
        // the first: the cursor is on it there.
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"Local tasks · 25 min · 100%"});
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w), thirty);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{thirty.at(2)});
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w), all);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(0)});

        // It is moved to the third row, a repository's that the last
        // thirty days have no row for. There it goes to the first row, not
        // to the one that is third there.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(2)});
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(rows(w), thirty);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{thirty.at(0)});

        // From the second row there, of no task, it goes to the row of no
        // task in all time, the fourth, and back with it.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{thirty.at(1)});
        QTest::keyClick(w.window, Qt::Key_Right);
        QTRY_COMPARE(rows(w), all);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(3)});
        QTest::keyClick(w.window, Qt::Key_Left);
        QTRY_COMPARE(rows(w), thirty);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{thirty.at(1)});
        // The last seven days have no such row: the first, their only one.
        QTest::keyClick(w.window, Qt::Key_Left);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"Local tasks · 25 min · 100%"});

        // A period chosen with a click keeps the cursor the same way. The
        // periods are at the top of the page, which the rows took further
        // down: it is scrolled back up to them first.
        const auto click = [&](int place) {
            QQuickItem *period = named(w).value(place);
            QVERIFY(period && period->width() > 0);
            scrollTo(w, period);
            QVERIFY(inSight(period, pageOf(w)));
            QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier,
                              period->mapToScene(QPointF(period->width() / 2, period->height() / 2)).toPoint());
        };
        click(1);
        QTRY_COMPARE(rows(w), thirty);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{thirty.at(2)});
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{thirty.at(0)});
        click(2);
        QTRY_COMPARE(rows(w), all);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(1)});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{all.at(2)});
        click(0);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"Local tasks · 25 min · 100%"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLongPageShowsTheCursorsRowWhenThePeriodChanges()
    {
        // Ten repositories, an issue in each. One focus session for the
        // first one's issue, and ten days later two for the second's, three
        // for the third's, and so on to ten for the tenth's: the last
        // seven days have nine rows and the last thirty all ten, more than
        // the window has room for either way.
        Window w(assignTenIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.tasks.rowCount(), 10);
        finish(w.rig, "Issue 1");
        daysLater(w.rig, 10);
        for (int n = 2; n <= 10; ++n)
            finish(w.rig, QString("Issue %1").arg(n), n);
        QTest::keyClick(w.window, Qt::Key_G);
        QQuickItem *page = pageOf(w);
        QVERIFY(page);
        QTRY_COMPARE(everyRow(w).size(), 9);
        QTRY_VERIFY(page->height() > 0);
        QVERIFY(page->property("contentHeight").toReal() > page->height());

        // In the last thirty days the cursor is moved to the last row, the
        // first repository's, which scrolls the page.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(everyRow(w).size(), 10);
        for (int press = 0; press < 9; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app1 · 25 min · 2%"});
        QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        const qreal scrolled = page->property("contentY").toReal();
        QVERIFY(scrolled > 0);

        // The last seven days have no row for it. The cursor goes to the
        // first row, and the page up to it.
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(everyRow(w).size(), 9);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app10 · 4 h 10 min · 19%"});
        QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        QVERIFY(page->property("contentY").toReal() < scrolled);

        // From the last row of those, the second repository's, the cursor
        // goes with its row into the last thirty days, where the row is
        // the last but one, and is in sight there.
        for (int press = 0; press < 8; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app2 · 50 min · 4%"});
        QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(everyRow(w).size(), 10);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app2 · 50 min · 4%"});
        QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
        QVERIFY(page->property("contentY").toReal() > 0);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"acme/app1 · 25 min · 2%"});

        // Where the cursor's row was out of sight, the page stays where it
        // was: at its top, where the periods are chosen.
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(page->property("contentY").toReal(), 0.0);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(everyRow(w).size(), 10);
        QTest::qWait(50);
        QCOMPARE(page->property("contentY").toReal(), 0.0);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aPeriodWithNoSessionSaysSoOfItself()
    {
        const QString seven = "No focus sessions finished in the last 7 days.",
                      thirty = "No focus sessions finished in the last 30 days.", ever = "No focus sessions finished yet.";
        // A new Pomo has no history at all: whichever period is chosen, the
        // line in place of the rows names that one.
        {
            Window w;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(says(w, "empty"), seven);
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(periods(w, "chosen"), QStringList{"30 days"});
            QCOMPARE(says(w, "empty"), thirty);
            QCOMPARE(says(w, "total"), QString("0 min"));
            QCOMPARE(figure(w, "count"), QString("0 sessions"));
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(periods(w, "chosen"), QStringList{"All time"});
            QCOMPARE(says(w, "empty"), ever);
            QCOMPARE(says(w, "total"), QString("0 min"));
            QCOMPARE(figure(w, "count"), QString("0 sessions"));
            QCOMPARE(rows(w), QStringList());
            QTest::keyClick(w.window, Qt::Key_H);
            QCOMPARE(says(w, "empty"), thirty);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Two focus sessions thirty days ago and one of no task ten days
        // ago: the last seven days have none, and say so; the last thirty
        // have the one, and all time the three.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 20);
            finish(rig, "");
            daysLater(rig, 10);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(says(w, "empty"), seven);
        QCOMPARE(rows(w), QStringList());
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w), QStringList{"No task · 25 min · 100%"});
        QCOMPARE(says(w, "empty"), QString());
        // The cursor, which had no row to be on, is on the first.
        QTRY_COMPARE(rows(w, "cursor"), QStringList{"No task · 25 min · 100%"});
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 50 min · 67%", "No task · 25 min · 33%"}));
        QCOMPARE(says(w, "empty"), QString());
        QTest::keyClick(w.window, Qt::Key_Left);
        QTRY_COMPARE(rows(w), QStringList{"No task · 25 min · 100%"});

        // Nothing is pressed from here on. Twenty days go by with the last
        // thirty days up, and their one session is too old for them: the
        // line is there, and names them.
        w.rig.sleep(20 * 24 * 3600000LL);
        QTRY_COMPARE(rows(w), QStringList());
        QCOMPARE(periods(w, "chosen"), QStringList{"30 days"});
        QCOMPARE(says(w, "empty"), thirty);
        // All time has all three still, and no such line.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w).size(), 2);
        QCOMPARE(says(w, "empty"), QString());
        QCOMPARE(figure(w, "count"), QString("3 sessions"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theStatsShowTheLastSevenDaysEachTimeTheyAreShown()
    {
        const QStringList seven{"7 days", "25 min", "1 session"}, thirty{"30 days", "1 h 15 min", "3 sessions"},
            all{"All time", "2 h 30 min", "6 sessions"};
        auto first = std::make_unique<Window>(fortyDays);
        {
            Window &w = *first;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            const auto shown = [&] { return periods(w, "chosen") << says(w, "total") << figure(w, "count"); };
            // Every file Pomo keeps, with what is in it.
            const auto kept = [&] {
                QStringList kept;
                QDirIterator files(w.rig.dir.path(), QDir::Files, QDirIterator::Subdirectories);
                while (files.hasNext()) {
                    const QString file = files.next();
                    kept << file + ": " + readFile(file);
                }
                kept.sort();
                return kept;
            };

            // All time is chosen, and the stats left with G: shown again,
            // they are of the last seven days.
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(shown(), seven);
            const QStringList before = kept();
            QTest::keyClick(w.window, Qt::Key_L);
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(shown(), all);
            // The choice is written nowhere.
            QCOMPARE(kept(), before);
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(w.view(), QString("tasks"));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(shown(), seven);

            // And so they are when left with Esc, and with T.
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(shown(), thirty);
            QTest::keyClick(w.window, Qt::Key_Escape);
            QCOMPARE(w.view(), QString("tasks"));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(shown(), seven);
            QTest::keyClick(w.window, Qt::Key_L);
            QTest::keyClick(w.window, Qt::Key_T);
            QCOMPARE(w.view(), QString("timer"));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(shown(), seven);

            // The window is closed over all time while a focus phase runs,
            // which keeps Pomo going. It comes back on the timer, and the
            // stats on the last seven days.
            QTest::keyClick(w.window, Qt::Key_G);
            QTest::keyClick(w.window, Qt::Key_Space);
            QTest::keyClick(w.window, Qt::Key_G);
            QTest::keyClick(w.window, Qt::Key_L);
            QTest::keyClick(w.window, Qt::Key_L);
            QCOMPARE(shown(), all);
            QTest::keyClick(w.window, Qt::Key_Q);
            QTRY_VERIFY(!w.window->isVisible());
            w.window->show();
            QTRY_COMPARE(w.view(), QString("timer"));
            QTest::keyClick(w.window, Qt::Key_G);
            QCOMPARE(shown(), seven);

            // All time is chosen once more, and Pomo quit over it.
            QTest::keyClick(w.window, Qt::Key_Right);
            QTest::keyClick(w.window, Qt::Key_Right);
            QCOMPARE(shown(), all);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // The next Pomo on those files knows nothing of the choice.
        Window w({}, &first->rig);
        first.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QCOMPARE(periods(w, "chosen") << says(w, "total") << figure(w, "count"), seven);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLastSevenDaysShowABarForEachDayWithItsDayUnderItAndTheTallestsTimeAboveIt()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and three on Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "Problem set 1");
            daysLater(rig, 4);
            finish(rig, "Lecture 3", 3);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(says(w, "total"), QString("2 h 30 min"));

        // A bar for each of the seven days, today the last, with the day of
        // the week under it. A day with no session is a bar all the same,
        // with nothing in it. Only the tallest bar, today's, has its time
        // over it.
        QTRY_COMPARE(days(w).size(), 7);
        QTRY_COMPARE(written(w, "under"), (QStringList{"Tue", "Wed", "Thu", "Fri", "Sat", "Sun", "Mon"}));
        QCOMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "1 h 15 min"}));
        // A bar is as tall as its day's minutes: today's, with the most,
        // is the tallest, and the 10th's is two thirds of it.
        QTRY_COMPARE(heights(w), (QList<int>{67, 0, 33, 0, 0, 0, 100}));
        QQuickItem *today = item(days(w).last(), "bar");
        QVERIFY(today);
        QVERIFY(today->height() > 0);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLastThirtyDaysAndAllTimeShowOnlyTheEndsAndTheTallestBarsTime()
    {
        // Three focus sessions on the 10th of March, two on the 30th, and
        // one today, the 19th of April.
        Window w(fortyDays);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(days(w).size(), 7);
        QCOMPARE(says(w, "since"), QString());
        QCOMPARE(says(w, "until"), QString());

        // The last thirty days have thirty bars, from the 21st of March to
        // today, with nothing written by any of them but the tallest, the
        // 30th's, which has its time over it. The dates at both ends are
        // under them.
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(periods(w, "chosen"), QStringList{"30 days"});
        QTRY_COMPARE(days(w).size(), 30);
        QStringList above(30);
        above[9] = "50 min";
        QCOMPARE(written(w, "above"), above);
        QCOMPARE(written(w, "under"), QStringList(30));
        QList<int> thirty(30, 0);
        thirty[9] = 100;
        thirty[29] = 50;
        QTRY_COMPARE(heights(w), thirty);
        QCOMPARE(says(w, "since"), QString("Mar 21"));
        QCOMPARE(says(w, "until"), QString("Apr 19"));

        // All time has a bar for every seven days counted back from today,
        // from the seven the 10th of March is in, which begins on the 9th,
        // and they are written as the thirty days are. Its last bar is the
        // last seven days.
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(periods(w, "chosen"), QStringList{"All time"});
        QTRY_COMPARE(days(w).size(), 6);
        QCOMPARE(written(w, "above"), (QStringList{"1 h 15 min", "", "", "", "", ""}));
        QCOMPARE(written(w, "under"), QStringList(6));
        QTRY_COMPARE(heights(w), (QList<int>{100, 0, 0, 67, 0, 33}));
        QCOMPARE(says(w, "since"), QString("Mar 9"));
        QCOMPARE(says(w, "until"), QString("Apr 19"));

        // And back on the seven days each bar has its own words again, and
        // the ends have none.
        QTest::keyClick(w.window, Qt::Key_H);
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(days(w).size(), 7);
        QTRY_COMPARE(written(w, "under"), (QStringList{"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"}));
        QCOMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "25 min"}));
        QCOMPARE(says(w, "since"), QString());
        QCOMPARE(says(w, "until"), QString());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLineOverTheBarsSaysOnHowManyOfTheirDaysThereWasFocus()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and three on Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "Problem set 1");
            daysLater(rig, 4);
            finish(rig, "Lecture 3", 3);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);

        // The bars have a title, and a line under it that says on how many
        // of the seven days there was focus; so it is with the thirty.
        QTRY_COMPARE(days(w).size(), 7);
        QCOMPARE(titleOf(w, "dayByDay"), QString("Day by day"));
        QCOMPARE(takeaway(w, "dayByDay"), QString("Focus on 3 of the 7 days"));
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 30);
        QCOMPARE(titleOf(w, "dayByDay"), QString("Day by day"));
        QCOMPARE(takeaway(w, "dayByDay"), QString("Focus on 3 of the 30 days"));

        // All time has a bar for every seven days, and says so in its title.
        // Its one bar so far is the seven days that end today.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 1);
        QCOMPARE(titleOf(w, "dayByDay"), QString("Week by week"));
        QCOMPARE(takeaway(w, "dayByDay"), QString("Focus in the one week so far"));

        // Nothing is pressed from here on. On the 17th the sevens are
        // counted back from it: two, both with focus. A week later the
        // latest of three has had none.
        w.rig.sleep(march(17, 4, 1) - w.rig.now);
        QTRY_COMPARE(days(w).size(), 2);
        QCOMPARE(takeaway(w, "dayByDay"), QString("Focus in each of the 2 weeks"));
        w.rig.sleep(march(24, 4, 1) - w.rig.now);
        QTRY_COMPARE(days(w).size(), 3);
        QCOMPARE(takeaway(w, "dayByDay"), QString("Focus in 2 of the 3 weeks"));

        // Then the last seven days have had no focus at all, and the line is
        // left out; the title stays.
        QTest::keyClick(w.window, Qt::Key_H);
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(days(w).size(), 7);
        QCOMPARE(heights(w), QList<int>(7, 0));
        QCOMPARE(takeaway(w, "dayByDay"), QString());
        QCOMPARE(titleOf(w, "dayByDay"), QString("Day by day"));

        // In the window's language, here German.
        write(w.rig.dir.filePath("language"), "de\n");
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Fokus in 2 der 3 Wochen"));
        QCOMPARE(titleOf(w, "dayByDay"), QString("Woche für Woche"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withThePointerOnABarTheLineOverTheBarsSaysWhatItsDaysHad()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and three on Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "Problem set 1");
            daysLater(rig, 4);
            finish(rig, "Lecture 3", 3);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(days(w).size(), 7);
        scrollTo(w, part(w, "days"));
        // The middle of a bar's room, where the pointer is put on it.
        const auto on = [&](int bar) {
            QQuickItem *day = days(w).value(bar);
            return day ? day->mapToScene(QPointF(day->width() / 2, day->height() / 2)).toPoint() : QPoint();
        };
        // How strong each bar is, in hundredths.
        const auto strengths = [&] {
            QList<int> strengths;
            for (QQuickItem *day : days(w))
                strengths << qRound(item(day, "bar")->opacity() * 100);
            return strengths;
        };

        // The pointer on the 10th's bar: the line says the day and what it
        // had, and the other bars step back.
        QTest::mouseMove(w.window, on(0));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Tuesday, Mar 10 · 50 min · 2 sessions"));
        QCOMPARE(strengths(), (QList<int>{100, 35, 35, 35, 35, 35, 35}));
        // On a day that had none, it says so.
        QTest::mouseMove(w.window, on(1));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Wednesday, Mar 11 · no focus"));
        QCOMPARE(strengths(), (QList<int>{35, 100, 35, 35, 35, 35, 35}));
        // Off the bars, it says what it says of the seven days again, and
        // the bars are as strong as each other.
        QTest::mouseMove(w.window, QPoint(2, 2));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Focus on 3 of the 7 days"));
        QCOMPARE(strengths(), QList<int>(7, 100));

        // So it is with a day of the thirty.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 30);
        QTest::mouseMove(w.window, on(29));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Monday, Mar 16 · 1 h 15 min · 3 sessions"));
        QTest::mouseMove(w.window, QPoint(2, 2));

        // A bar of all time is of seven days.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 1);
        QTest::mouseMove(w.window, on(0));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("The 7 days from Mar 10 · 2 h 30 min · 6 sessions"));

        // In the window's language, here German.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Die 7 Tage ab 10. März · 2 Std. 30 Min. · 6 Einheiten"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLineAcrossTheBarsStandsAtTheirAverageAndTodayIsNamedInFull()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and three on Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "Problem set 1");
            daysLater(rig, 4);
            finish(rig, "Lecture 3", 3);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(heights(w), (QList<int>{67, 0, 33, 0, 0, 0, 100}));
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        const auto colour = [](QQuickItem *of) { return of->property("color").value<QColor>(); };
        QQuickItem *average = part(w, "average"), *word = part(w, "avg"), *axis = part(w, "axis");
        QQuickItem *plot = part(w, "plot"), *today = item(days(w).last(), "bar");
        QVERIFY(average && word && axis && plot && today);

        // The seven days had two and a half hours, a seventh of that a day:
        // the line stands as high over the axis as a bar of that would, two
        // sevenths as high as today's, which had half of the two and a half
        // hours.
        QVERIFY(average->isVisible());
        QVERIFY2(qAbs((top(axis) - top(average)) - today->height() * 2 / 7) <= 1,
                 qPrintable(QString::number(top(axis) - top(average))));
        // It runs across the bars, and its word is by it, in the room past
        // their end.
        QCOMPARE(left(average), left(plot));
        QCOMPARE(right(average), right(plot));
        QCOMPARE(says(w, "avg"), QString("avg"));
        QVERIFY(left(word) >= right(plot) && right(word) <= right(axis));
        QVERIFY(top(word) < top(average) && bottom(word) > top(average));
        // It is the foreground, less faint than the axis.
        QCOMPARE(colour(average).rgb(), colour(part(w, "total")).rgb());
        QVERIFY(colour(average).alphaF() > colour(axis).alphaF() && colour(average).alphaF() < 1);

        // Today, Monday, is named in the foreground and stronger than the
        // days before it, which are written quieter.
        QQuickItem *todaysName = item(days(w).last(), "under"), *tuesdaysName = item(days(w).first(), "under");
        QVERIFY(todaysName && tuesdaysName);
        QCOMPARE(colour(todaysName), colour(part(w, "total")));
        QVERIFY(colour(tuesdaysName) != colour(todaysName));
        QCOMPARE(todaysName->property("font").value<QFont>().weight(), QFont::DemiBold);
        QCOMPARE(tuesdaysName->property("font").value<QFont>().weight(), QFont::Normal);

        // In German the word is the sign for an average.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(says(w, "avg"), QString("Ø"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withNoSessionInThePeriodTheBarsEmptyAxisIsAboveTheLineThatSaysSo()
    {
        // A new Pomo has no history at all, on Tuesday the 10th of March.
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        QQuickItem *axis = part(w, "axis"), *line = part(w, "empty");
        QQuickItem *chart = part(w, "days"), *count = part(w, "count");
        QVERIFY(axis && line && chart && count);

        // The seven days are there, each with its day of the week, and
        // none with a bar or a time: their axis, over the line that says
        // there is nothing in them.
        QTRY_COMPARE(days(w).size(), 7);
        QTRY_COMPARE(written(w, "under"), (QStringList{"Wed", "Thu", "Fri", "Sat", "Sun", "Mon", "Tue"}));
        QCOMPARE(written(w, "above"), QStringList(7));
        QCOMPARE(heights(w), QList<int>(7, 0));
        for (QQuickItem *day : days(w)) {
            const QQuickItem *bar = item(day, "bar");
            QVERIFY(bar);
            QCOMPARE(bar->height(), 0.0);
        }
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 7 days."));
        QVERIFY(axis->isVisible() && axis->width() > 0);
        QTRY_VERIFY(bottom(chart) <= top(line));
        QVERIFY(top(count) < top(axis));

        // So it is with the thirty days, with the dates of their ends.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 30);
        QCOMPARE(heights(w), QList<int>(30, 0));
        QCOMPARE(written(w, "above"), QStringList(30));
        QCOMPARE(says(w, "since"), QString("Feb 9"));
        QCOMPARE(says(w, "until"), QString("Mar 10"));
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished in the last 30 days."));
        QVERIFY(axis->isVisible());
        QTRY_VERIFY(bottom(chart) <= top(line));

        // And all time, which has no earliest session to begin with, has
        // the seven days that end today.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 1);
        QCOMPARE(heights(w), QList<int>{0});
        QCOMPARE(written(w, "above"), QStringList(1));
        QCOMPARE(says(w, "since"), QString("Mar 4"));
        QCOMPARE(says(w, "until"), QString("Mar 10"));
        QCOMPARE(says(w, "empty"), QString("No focus sessions finished yet."));
        QVERIFY(axis->isVisible());
        QTRY_VERIFY(bottom(chart) <= top(line));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSessionThatFinishesWhileTheStatsAreUpMakesTodaysBarTaller()
    {
        // A focus session on Tuesday the 10th of March and one today, on
        // Wednesday the 11th, and the bars of the last seven days up.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3");
            daysLater(rig, 1);
            finish(rig, "Problem set 1");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        // Of two bars as tall, the later has the time.
        QTRY_COMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "25 min"}));
        QTRY_COMPARE(heights(w), (QList<int>{0, 0, 0, 0, 0, 100, 100}));
        QTRY_COMPARE(written(w, "under").last(), QString("Wed"));
        // Today's bar, looked up again whenever the stats change: the bars
        // are made anew with them.
        QQuickItem *today = item(days(w).last(), "bar");
        QVERIFY(today);
        const qreal tall = today->height();

        // Nothing is pressed from here on. Two more sessions finish today,
        // and today's bar is taller at once. It is the tallest still, and
        // the 10th's a third as tall as it.
        finish(w.rig, "Problem set 1", 2);
        QTRY_COMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "1 h 15 min"}));
        QTRY_COMPARE(heights(w), (QList<int>{0, 0, 0, 0, 0, 33, 100}));
        today = item(days(w).last(), "bar");
        QVERIFY(today);
        QCOMPARE(today->height(), tall);
        QTRY_COMPARE(written(w, "under").last(), QString("Wed"));

        // At four in the morning the day turns, and the bars move on by
        // themselves: Thursday is the last, with nothing in it yet.
        w.rig.sleep(march(12, 4, 1) - w.rig.now);
        QTRY_COMPARE(written(w, "under").last(), QString("Thu"));
        QCOMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "1 h 15 min", ""}));
        QTRY_COMPARE(heights(w), (QList<int>{0, 0, 0, 0, 33, 100, 0}));

        // So do those of all time, whose last bar is today and the six days
        // before it, and whose first is the seven the 10th is in.
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 1);
        QCOMPARE(says(w, "since"), QString("Mar 6"));
        QCOMPARE(says(w, "until"), QString("Mar 12"));
        QCOMPARE(written(w, "above"), QStringList{"1 h 40 min"});
        w.rig.sleep(march(17, 4, 1) - w.rig.now);
        QTRY_COMPARE(days(w).size(), 2);
        QCOMPARE(says(w, "since"), QString("Mar 4"));
        QCOMPARE(says(w, "until"), QString("Mar 17"));
        QCOMPARE(written(w, "above"), (QStringList{"", "1 h 15 min"}));
        QCOMPARE(heights(w), (QList<int>{33, 100}));
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theBarsFollowTheThemeTheLayoutAndTheLanguage()
    {
        // Two focus sessions on Tuesday the 10th of March, one on Thursday
        // the 12th, and three on Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "Problem set 1");
            daysLater(rig, 4);
            finish(rig, "Lecture 3", 3);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(days(w).size(), 7);
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        const auto colour = [](QQuickItem *of) { return of->property("color").value<QColor>(); };
        // Whether the bars run from the left to the right, the first day on
        // the left and today on the right, side by side; or the other way.
        const auto running = [&](bool rightwards) {
            const QList<QQuickItem *> bars = days(w);
            for (qsizetype i = 1; i < bars.size(); ++i) {
                QQuickItem *before = bars.at(i - 1), *after = bars.at(i);
                if (rightwards ? right(before) > left(after) + 0.5 : right(after) > left(before) + 0.5)
                    return false;
            }
            return true;
        };

        // From the top the view reads: the periods, the total, the figures,
        // the bars and the rows.
        QQuickItem *switcher = part(w, "periods"), *total = part(w, "total"), *count = part(w, "count");
        QQuickItem *chart = part(w, "days"), *list = part(w, "groups");
        QVERIFY(switcher && total && count && chart && list);
        QVERIFY(bottom(switcher) <= top(total));
        QVERIFY(bottom(count) <= top(chart));
        QVERIFY(bottom(chart) <= top(list));

        // Left to right the bars run from the first day to today, and stand
        // on their axis, which is as wide as the rows. They are rectangles
        // rounded at the top, in the theme's accent, in another theme's as
        // soon as there is one, and the axis is its foreground made faint.
        QVERIFY(running(true));
        QQuickItem *axis = part(w, "axis"), *since = part(w, "since"), *until = part(w, "until");
        QQuickItem *first = item(days(w).first(), "bar"), *today = item(days(w).last(), "bar");
        QQuickItem *plot = part(w, "plot");
        QVERIFY(axis && since && until && first && today && plot);
        QCOMPARE(left(axis), left(list));
        QCOMPARE(right(axis), right(list));
        QCOMPARE(bottom(today), top(axis));
        QCOMPARE(colour(today), QColor("#FFD60A"));
        QCOMPARE(today->property("topLeftRadius").toReal(), 4.0);
        QCOMPARE(today->property("topRightRadius").toReal(), 4.0);
        QCOMPARE(today->property("bottomLeftRadius").toReal(), 0.0);
        QCOMPARE(today->property("bottomRightRadius").toReal(), 0.0);
        QVERIFY(QDir(w.rig.dir.path()).mkpath("theme"));
        write(w.rig.dir.filePath("theme/colors.toml"), "accent = \"#112233\"\nbackground = \"#fafafa\"\nforeground = \"#202020\"\n");
        QTRY_COMPARE(colour(today), QColor("#112233"));
        QCOMPARE(colour(first), QColor("#112233"));
        QCOMPARE(colour(axis).rgb(), QColor("#202020").rgb());
        QVERIFY(colour(axis).alphaF() > 0 && colour(axis).alphaF() < 0.25);

        // In German the days and the times are German, and so are the dates
        // at the ends of the thirty days' bars, the first on the left. The
        // bars stand short of the axis' end, where the word of the line
        // across them is.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(written(w, "under"), (QStringList{"Di.", "Mi.", "Do.", "Fr.", "Sa.", "So.", "Mo."}));
        QCOMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "1 Std. 15 Min."}));
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 30);
        QCOMPARE(says(w, "since"), QString("15. Feb."));
        QCOMPARE(says(w, "until"), QString("16. März"));
        QTRY_VERIFY(left(since) < left(until));
        QCOMPARE(left(since), left(plot));
        QCOMPARE(right(until), right(plot));
        QCOMPARE(left(plot), left(axis));
        QCOMPARE(right(plot), right(axis) - 30);
        QVERIFY(running(true));

        // Persian is read from the right: there the bars run from the right
        // to the left, today's the leftmost, and the first day's date is on
        // the right. The numbers are in Persian digits, and the days and
        // the months have their Persian names.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(says(w, "since"), QString("۱۵ فوریه"));
        QCOMPARE(says(w, "until"), QString("۱۶ مارس"));
        QTRY_VERIFY(running(false));
        QTRY_VERIFY(left(until) < left(since));
        QCOMPARE(right(since), right(plot));
        QCOMPARE(left(until), left(plot));
        QCOMPARE(right(plot), right(axis));
        QCOMPARE(left(plot), left(axis) + 30);
        QStringList above(30);
        above[29] = "۱ h ۱۵ min";
        QCOMPARE(written(w, "above"), above);
        // L chooses the period on the right there: the seven days.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 7);
        QVERIFY(running(false));
        QCOMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "۱ h ۱۵ min"}));
        // Monday, by its short name or, where that is too wide, its
        // narrowest.
        QVERIFY2(QStringList({"دوشنبه", "د"}).contains(written(w, "under").last()), qPrintable(written(w, "under").last()));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theBarsAndTheirWordsFitTheSmallestWindow()
    {
        // Focus every day of the last seven, more each day: from an hour
        // and a quarter on Tuesday the 10th of March to three hours and
        // three quarters today, Monday the 16th. In German, whose times are
        // the longest to write, in the smallest window.
        Window w([](Rig &rig) {
            for (int day = 0; day < 7; ++day) {
                if (day > 0) {
                    rig.sleep(march(10 + day, 12) - rig.now);
                    rig.backend->toggle();
                }
                finish(rig, "Lecture 3", day + 3);
            }
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        write(w.rig.dir.filePath("language"), "de\n");
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_G);
        QQuickItem *chart = part(w, "days"), *list = part(w, "groups"), *count = part(w, "count");
        QQuickItem *since = part(w, "since"), *until = part(w, "until");
        QVERIFY(chart && list && count && since && until);
        QTRY_COMPARE(chart->mapToScene(QPointF(chart->width(), 0)).x(), 360.0 - 28);
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        // What is written by the bars: in sight, whole, and inside the
        // view, under the total and over the rows; and side by side, in the
        // order the bars have, with room between them to tell one from the
        // next. A label that isn't there fits nowhere.
        const auto fits = [&](const QList<QQuickItem *> &labels) {
            for (qsizetype i = 0; i < labels.size(); ++i) {
                QQuickItem *label = labels.at(i);
                if (!label)
                    return QByteArray("missing");
                const QByteArray what = label->property("text").toString().toUtf8();
                if (!label->isVisible() || label->property("truncated").toBool()
                    || label->width() < label->property("implicitWidth").toReal())
                    return QByteArray("not whole: ") + what;
                if (left(label) < 28 || right(label) > 360 - 28 || top(label) < bottom(count)
                    || bottom(label) > top(list))
                    return QByteArray("outside: ") + what;
                const bool rightwards = Qt::LeftToRight == QGuiApplication::layoutDirection();
                if (i > 0 && (rightwards ? right(labels.at(i - 1)) + 3 > left(label)
                                         : right(label) + 3 > left(labels.at(i - 1))))
                    return QByteArray("too near the one before: ") + what;
            }
            return QByteArray();
        };
        const auto by = [&](const QString &where) {
            QList<QQuickItem *> labels;
            for (QQuickItem *day : days(w)) {
                QQuickItem *label = item(day, where);
                if (!label || label->isVisible())
                    labels << label;
            }
            return labels;
        };

        // The seven days have the time of the tallest bar, today's, in one
        // line over it, and the day under each.
        QTRY_COMPARE(written(w, "above"), (QStringList{"", "", "", "", "", "", "3 Std. 45 Min."}));
        QTRY_COMPARE(written(w, "under"),(QStringList{"Di.", "Mi.", "Do.", "Fr.", "Sa.", "So.", "Mo."}));
        QTRY_COMPARE(fits(by("above")), QByteArray());
        QCOMPARE(fits(by("under")), QByteArray());
        QQuickItem *today = item(days(w).last(), "bar"), *todaysTime = item(days(w).last(), "above");
        QVERIFY(today && todaysTime);
        QVERIFY(top(today) >= bottom(todaysTime));
        // The row is further down the page, where J brings it in sight, and
        // K takes the page back to its top.
        QTRY_COMPARE(rows(w),QStringList{"Lokale Aufgaben · 17 Std. 30 Min. · 100 %"});
        QQuickItem *row = groups(w).value(0);
        QVERIFY(row);
        QTest::keyClick(w.window, Qt::Key_J);
        QTRY_VERIFY(inSight(row, pageOf(w)));
        QTest::keyClick(w.window, Qt::Key_K);
        QTRY_COMPARE(pageOf(w)->property("contentY").toReal(), 0.0);

        // The thirty days and all time have the dates of their ends, and
        // the time of the tallest bar, today's, which is the last: it is
        // over its neighbours, and inside the view.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 30);
        QCOMPARE(says(days(w).last(), "above"), QString("3 Std. 45 Min."));
        QTRY_COMPARE(fits(by("above")), QByteArray());
        QCOMPARE(fits({since, until}), QByteArray());
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 1);
        QCOMPARE(says(days(w).last(), "above"), QString("17 Std. 30 Min."));
        QCOMPARE(says(w, "since"), QString("10. März"));
        QCOMPARE(says(w, "until"), QString("16. März"));
        QTRY_COMPARE(fits(by("above")), QByteArray());
        QCOMPARE(fits({since, until}), QByteArray());

        // So it is read from the right, in Persian, where the tallest bar
        // is the first on the left.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(says(w, "until"), QString("۱۶ مارس"));
        QTRY_COMPARE(fits(by("above")), QByteArray());
        QTRY_COMPARE(fits({since, until}), QByteArray());
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 30);
        QTRY_COMPARE(fits(by("above")), QByteArray());
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(days(w).size(), 7);
        QTRY_COMPARE(fits(by("above")), QByteArray());
        QCOMPARE(fits(by("under")), QByteArray());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void allTimeShowsAsManyOfTheLatestSevensAsThereIsRoomFor()
    {
        // A focus session every seven days for a hundred and twenty sevens,
        // up to today, the 10th of March 2026: twenty-five minutes each,
        // but fifty for the one of fifty sevens ago, and a hundred for the
        // earliest, more than two years ago.
        Window w([](Rig &rig) {
            QFile history(rig.backend->historyFile());
            QVERIFY(history.open(QIODevice::Append));
            for (int seven = 119; seven >= 0; --seven) {
                const int minutes = seven == 119 ? 100 : seven == 50 ? 50 : 25;
                history.write(QString("%1T12:00:00\t%2\tLecture 3\n")
                                  .arg(QDate(2026, 3, 10).addDays(-7 * seven).toString(Qt::ISODate))
                                  .arg(minutes)
                                  .toUtf8());
            }
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QCOMPARE(figure(w, "count"), QString("120 sessions"));

        // The window has no room for a hundred and twenty bars that can be
        // told apart: it has the latest ninety-three, from the seven of
        // ninety-two sevens ago to the one that ends today. The tallest of
        // those is the one of fifty sevens ago, with its time over it.
        QTRY_COMPARE(days(w).size(), 93);
        QCOMPARE(says(w, "since"), QString("May 29, 2024"));
        QCOMPARE(says(w, "until"), QString("Mar 10, 2026"));
        QStringList above(93);
        above[42] = "50 min";
        QCOMPARE(written(w, "above"), above);
        QList<int> tall(93, 50);
        tall[42] = 100;
        QTRY_COMPARE(heights(w), tall);
        const QList<QQuickItem *> bars = days(w);
        for (qsizetype i = 1; i < bars.size(); ++i) {
            const QQuickItem *before = item(bars.at(i - 1), "bar"), *bar = item(bars.at(i), "bar");
            QVERIFY2(before && bar, qPrintable(QString::number(i)));
            const qreal gap = bar->mapToScene(QPointF()).x() - before->mapToScene(QPointF(before->width(), 0)).x();
            QVERIFY2(gap >= 1 && bar->width() >= 1, qPrintable(QString::number(i)));
        }

        // A narrower window has room for fewer.
        w.window->resize(360, 480);
        QTRY_COMPARE(days(w).size(), 68);
        QCOMPARE(says(w, "since"), QString("Nov 20, 2024"));
        QCOMPARE(says(w, "until"), QString("Mar 10, 2026"));
        QCOMPARE(says(days(w).at(17), "above"), QString("50 min"));

        // The total of all of them, in German, is longer than that window
        // has room for at its usual size: it is written smaller, whole, in
        // the window.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(says(w, "total"), QString("51 Std. 40 Min."));
        QQuickItem *total = part(w, "total");
        QVERIFY(total);
        const int written = total->property("fontInfo").value<QJSValue>().property("pixelSize").toInt();
        QVERIFY2(written > 0 && written < total->property("font").value<QFont>().pixelSize(), qPrintable(QString::number(written)));
        QVERIFY(!total->property("truncated").toBool());
        QVERIFY(total->mapToScene(QPointF()).x() >= 28);
        QVERIFY(total->mapToScene(QPointF(total->property("contentWidth").toReal(), 0)).x() <= 360 - 28);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void resizingTheWindowRecutsTheChartWithoutReadingTheHistory()
    {
        // A focus session for a local task every seven days for a hundred
        // and twenty sevens, up to today, the 10th of March 2026, and one of
        // no task today: every seven has twenty-five minutes, and the one
        // that ends today fifty.
        Window w([](Rig &rig) {
            QFile history(rig.backend->historyFile());
            QVERIFY(history.open(QIODevice::Append));
            for (int seven = 119; seven >= 0; --seven)
                history.write(QString("%1T12:00:00\t25\tLecture 3\n")
                                  .arg(QDate(2026, 3, 10).addDays(-7 * seven).toString(Qt::ISODate))
                                  .toUtf8());
            history.write("2026-03-10T11:00:00\t25\n");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w).size(), 2);

        // At this width all time has the latest ninety-three sevens, and the
        // tallest is the last, with its time over it.
        QTRY_COMPARE(days(w).size(), 93);
        QStringList above(93);
        above[92] = "50 min";
        QTRY_COMPARE(written(w, "above"), above);
        // The cursor goes to the second row. And a long focus session
        // finishes behind Pomo's back, in the seven that ended ten sevens
        // ago, which its stats would have as the tallest if they were added
        // up anew.
        QTest::keyClick(w.window, Qt::Key_J);
        const QStringList said = rows(w);
        QCOMPARE(rows(w, "cursor"), QStringList{said.value(1)});
        const QPointer<QQuickItem> first = groups(w).value(0), second = groups(w).value(1);
        QFile history(w.rig.backend->historyFile());
        QVERIFY(history.open(QIODevice::Append));
        history.write("2025-12-30T12:00:00\t100\tLecture 3\n");
        history.close();

        // A narrower window has room for seventy-eight. The chart is cut
        // anew from the stats Pomo has: the tallest is the last still. The
        // rows are the rows that were there, saying what they said, with the
        // cursor where it was.
        w.window->resize(400, 480);
        QTRY_COMPARE(days(w).size(), 78);
        above = QStringList(78);
        above[77] = "50 min";
        QTRY_COMPARE(written(w, "above"), above);
        QVERIFY(first && second);
        QCOMPARE(groups(w), (QList<QQuickItem *>{first.data(), second.data()}));
        QCOMPARE(rows(w), said);
        QCOMPARE(rows(w, "cursor"), QStringList{said.value(1)});

        // The stats are added up anew when they come up again, and have that
        // session then: its seven is the tallest.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        above = QStringList(78);
        above[67] = "2 h 5 min";
        QTRY_COMPARE(written(w, "above"), above);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theDatesHaveTheYearOnlyWhereThePeriodRunsIntoAnotherYear()
    {
        // A focus session on Tuesday the 10th of March 2026, which is today.
        Window w([](Rig &rig) { finish(rig, "Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        scrollTo(w, part(w, "days"));
        // The middle of a bar's room, where the pointer is put on it.
        const auto on = [&](int bar) {
            QQuickItem *day = days(w).value(bar);
            return day ? day->mapToScene(QPointF(day->width() / 2, day->height() / 2)).toPoint() : QPoint();
        };

        // All time runs since today, a day of this year: the line that says
        // so has no year, in Persian as in English.
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(says(w, "comparison"), QString("Since Tuesday, Mar 10"));
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(says(w, "comparison"), QString("Since سه‌شنبه ۱۰ مارس"));
        write(w.rig.dir.filePath("language"), "en\n");
        QTRY_COMPARE(says(w, "comparison"), QString("Since Tuesday, Mar 10"));

        // Three hundred days go by, and another session is finished on
        // Monday the 4th of January 2027. All time now runs since a day of
        // last year: the line has that day's year, and the dates at the ends
        // of the bars, from the seven that begins on the 10th of March to
        // today, have theirs, and so does the line of the pointer on a bar.
        daysLater(w.rig, 300);
        finish(w.rig, "Lecture 3");
        QTRY_COMPARE(says(w, "comparison"), QString("Since Tuesday, Mar 10, 2026"));
        QTRY_COMPARE(days(w).size(), 43);
        QCOMPARE(says(w, "since"), QString("Mar 10, 2026"));
        QCOMPARE(says(w, "until"), QString("Jan 4, 2027"));
        QTest::mouseMove(w.window, on(0));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("The 7 days from Mar 10, 2026 · 25 min · 1 session"));
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(says(w, "comparison"), QString("Seit Dienstag, 10. März 2026"));
        QCOMPARE(says(w, "since"), QString("10. März 2026"));
        QCOMPARE(says(w, "until"), QString("4. Jan. 2027"));
        QCOMPARE(takeaway(w, "dayByDay"), QString("Die 7 Tage ab 10. März 2026 · 25 Min. · 1 Einheit"));
        // Persian is read from the right, where the first bar is the
        // rightmost: the pointer is put on it there.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(says(w, "comparison"), QString("Since سه‌شنبه ۱۰ مارس ۲۰۲۶"));
        QCOMPARE(says(w, "since"), QString("۱۰ مارس ۲۰۲۶"));
        QCOMPARE(says(w, "until"), QString("۴ ژانویه ۲۰۲۷"));
        QTRY_VERIFY(on(0).x() > on(42).x());
        QTest::mouseMove(w.window, on(0));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("The ۷ days from ۱۰ مارس ۲۰۲۶ · ۲۵ min · ۱ session"));
        QTest::mouseMove(w.window, QPoint(2, 2));

        // The last thirty days run from the 6th of December, and have the
        // years at their ends too.
        write(w.rig.dir.filePath("language"), "en\n");
        QTRY_COMPARE(says(w, "comparison"), QString("Since Tuesday, Mar 10, 2026"));
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(days(w).size(), 30);
        QCOMPARE(says(w, "since"), QString("Dec 6, 2026"));
        QCOMPARE(says(w, "until"), QString("Jan 4, 2027"));

        // The last seven days run from Tuesday the 29th of December: each
        // bar has its day under it, with no year, and the line of the
        // pointer on a bar has the year.
        QTest::keyClick(w.window, Qt::Key_H);
        QTRY_COMPARE(days(w).size(), 7);
        QTRY_COMPARE(written(w, "under"), (QStringList{"Tue", "Wed", "Thu", "Fri", "Sat", "Sun", "Mon"}));
        QTest::mouseMove(w.window, on(0));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Tuesday, Dec 29, 2026 · no focus"));
        QTest::mouseMove(w.window, on(6));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Monday, Jan 4, 2027 · 25 min · 1 session"));
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("Montag, 4. Jan. 2027 · 25 Min. · 1 Einheit"));
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(on(6).x() < on(0).x());
        QTest::mouseMove(w.window, on(6));
        QTRY_COMPARE(takeaway(w, "dayByDay"), QString("دوشنبه ۴ ژانویه ۲۰۲۷ · ۲۵ min · ۱ session"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theHoursOfEachDayOfTheWeekShowWhenTheFocusWas()
    {
        // Four focus sessions from noon on Tuesday the 10th of March; one
        // from ten to midnight on Wednesday the 11th, which ends after it;
        // and one at half past five in the morning on Thursday the 12th,
        // which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 4);
            rig.sleep(march(11, 23, 50) - rig.now);
            rig.backend->toggle();
            finish(rig, "Lecture 3");
            rig.sleep(march(12, 5, 30) - rig.now);
            rig.backend->toggle();
            finish(rig, "Lecture 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        const QColor accent = part(w, "heading")->property("color").value<QColor>();
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };

        // A row for each day of the week, Monday's first, as English weeks
        // have them.
        QCOMPARE(titleOf(w, "whenYouFocus"), QString("When you focus"));
        QTRY_COMPARE(weekdays(w).size(), 7);
        QCOMPARE(weekdayNames(w), (QStringList{"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"}));

        // Each has the hours from five in the morning, when Thursday's
        // session began, to one after midnight, when Wednesday's ended: the
        // hour after midnight is the evening's, at the end of the day before.
        for (QQuickItem *weekday : weekdays(w)) {
            QCOMPARE(hoursOf(weekday).size(), 20);
            QCOMPARE(hoursOf(weekday).first()->property("clock").toInt(), 5);
            QCOMPARE(hoursOf(weekday).at(18)->property("clock").toInt(), 23);
            QCOMPARE(hoursOf(weekday).last()->property("clock").toInt(), 0);
        }
        // An hour is as strong as its minutes, the hour with the most in the
        // accent itself: Tuesday's noon, an hour of focus; its one o'clock
        // had forty minutes, Wednesday's eleven o'clock ten and its midnight
        // fifteen, and Thursday's five o'clock twenty-five.
        const QList<QQuickItem *> rows = weekdays(w);
        QCOMPARE(focusIn(rows.at(1), accent), (QStringList{"12:100", "13:73"}));
        QCOMPARE(focusIn(rows.at(2), accent), (QStringList{"23:33", "0:40"}));
        QCOMPARE(focusIn(rows.at(3), accent), QStringList{"5:53"});
        for (int day : {0, 4, 5, 6})
            QCOMPARE(focusIn(rows.at(day), accent), QStringList());
        // The hours side by side from the left, a little apart, with the
        // day's name before them.
        const QList<QQuickItem *> monday = hoursOf(rows.first());
        for (qsizetype i = 1; i < monday.size(); ++i)
            QCOMPARE(left(monday.at(i)) - right(monday.at(i - 1)), 2.0);
        QVERIFY(right(item(rows.first(), "dayName")) <= left(monday.first()));

        // Over the rows, the minutes of each hour on all the days. The two
        // hours together that had the most, noon and one o'clock, stand out,
        // and the line under the title says what share of the focus they
        // had.
        const QList<QQuickItem *> bars = hourBars(w);
        QCOMPARE(bars.size(), 20);
        QList<int> busiest, tall;
        for (QQuickItem *bar : bars) {
            if (bar->opacity() == 1)
                busiest << bar->property("clock").toInt();
            tall << qRound(100 * bar->height() / bars.at(7)->height());
        }
        QCOMPARE(busiest, (QList<int>{12, 13}));
        QCOMPARE(tall, (QList<int>{42, 0, 0, 0, 0, 0, 0, 100, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 17, 25}));
        QCOMPARE(takeaway(w, "whenYouFocus"), QString("Busiest from 12:00 PM to 2:00 PM, with 67% of the focus"));

        // Every third hour is named under the rows, as the language writes a
        // time, centred on the gap before its hour. (English writes a narrow
        // space before the PM.)
        QQuickItem *hours = part(w, "hours");
        QVERIFY(hours);
        QList<QQuickItem *> ticks;
        for (QQuickItem *tick : items(hours, "tick")) {
            if (tick->isVisible())
                ticks << tick;
        }
        std::sort(ticks.begin(), ticks.end(), [&](QQuickItem *a, QQuickItem *b) { return left(a) < left(b); });
        QStringList named;
        for (QQuickItem *tick : ticks)
            named << tick->property("text").toString();
        QCOMPARE(named, (QStringList{"6:00 AM", "9:00 AM", "12:00 PM", "3:00 PM", "6:00 PM",
                                     "9:00 PM", "12:00 AM"}));
        for (qsizetype i = 0; i < ticks.size(); ++i) {
            QQuickItem *hour = monday.value(1 + 3 * i);
            QVERIFY(hour && hour->property("clock").toInt() == (6 + 3 * i) % 24);
            QVERIFY2(qAbs((left(ticks.at(i)) + right(ticks.at(i))) / 2 - (left(hour) - 1)) <= 0.5, qPrintable(named.at(i)));
        }

        // Persian weeks begin on Saturday, and the hours run from the right:
        // the earliest is on the right, by the day's name.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(QStringList({"شنبه", "ش"}).contains(weekdayNames(w).value(0)));
        QTRY_COMPARE(weekdays(w).size(), 7);
        const QList<QQuickItem *> saturday = hoursOf(weekdays(w).first());
        QCOMPARE(saturday.size(), 20);
        QVERIFY(left(saturday.first()) > left(saturday.last()));
        QVERIFY(left(item(weekdays(w).first(), "dayName")) >= right(saturday.first()));
        QCOMPARE(focusIn(weekdays(w).at(3), accent), (QStringList{"12:100", "13:73"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withThePointerOnAnHourTheLineOverTheHoursSaysWhatItHad()
    {
        // Four focus sessions from noon on Tuesday the 10th of March, and
        // one from ten to midnight on Wednesday the 11th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 4);
            rig.sleep(march(11, 23, 50) - rig.now);
            rig.backend->toggle();
            finish(rig, "Lecture 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(weekdays(w).size(), 7);
        scrollTo(w, part(w, "hours"));
        // An hour of a day, by the day's row from the top and the hour of
        // the clock, and the middle of it, where the pointer is put on it.
        const auto hour = [&](int day, int clock) -> QQuickItem * {
            for (QQuickItem *hour : hoursOf(weekdays(w).value(day))) {
                if (hour->property("clock").toInt() == clock)
                    return hour;
            }
            return nullptr;
        };
        const auto on = [&](int day, int clock) {
            QQuickItem *of = hour(day, clock);
            return of ? of->mapToScene(QPointF(of->width() / 2, of->height() / 2)).toPoint() : QPoint();
        };
        // The hours that have a ring round them.
        const auto ringed = [&] {
            QStringList ringed;
            for (QQuickItem *weekday : weekdays(w)) {
                for (QQuickItem *hour : hoursOf(weekday)) {
                    const QQuickItem *outline = item(hour, "outline");
                    if (outline && outline->isVisible())
                        ringed << says(weekday, "dayName") + " " + hour->property("clock").toString();
                }
            }
            return ringed;
        };

        // The pointer on Tuesday's noon: the line says the day, the hour and
        // what it had, and the hour has a ring round it.
        QTest::mouseMove(w.window, on(1, 12));
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Tuesday, 12:00\u202fPM to 1:00\u202fPM · 1 h"));
        QCOMPARE(ringed(), QStringList{"Tue 12"});
        // On an hour that had none, it says so; and the hour after midnight
        // is the evening's.
        QTest::mouseMove(w.window, on(0, 12));
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Monday, 12:00\u202fPM to 1:00\u202fPM · no focus"));
        QCOMPARE(ringed(), QStringList{"Mon 12"});
        QTest::mouseMove(w.window, on(2, 0));
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Wednesday, 12:00\u202fAM to 1:00\u202fAM · 15 min"));
        // Off the hours, the line says what it says of the period again, and
        // no hour has a ring.
        QTest::mouseMove(w.window, QPoint(2, 2));
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Busiest from 12:00\u202fPM to 2:00\u202fPM, with 80% of the focus"));
        QCOMPARE(ringed(), QStringList());

        // The thirty days have each day of the week more than once: the line
        // says it of every Tuesday.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(weekdays(w).size(), 7);
        scrollTo(w, part(w, "hours"));
        QTest::mouseMove(w.window, on(1, 12));
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Tuesdays, 12:00\u202fPM to 1:00\u202fPM · 1 h"));

        // In the window's language, here German, whose times are of the
        // twenty-four hours.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Dienstags, 12:00 bis 13:00 · 1 Std."));
        QTest::mouseMove(w.window, QPoint(2, 2));
        QTRY_COMPARE(takeaway(w, "whenYouFocus"), QString("Am stärksten von 12:00 bis 14:00, mit 80 % des Fokus"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void enterOpensARowIntoItsTasksAndClosesItAgain()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        const QStringList closed{"home/notes · 1 h 40 min · 40%", "acme/app · 1 h 15 min · 30%",
                                 "Local tasks · 50 min · 20%", "No task · 25 min · 10%"};
        QTRY_COMPARE(listed(w), closed);

        // Enter on the row of a repository opens it: its tasks stand under
        // it, each with its name, its time and its share. Enter again
        // closes it.
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w), (QStringList{"home/notes · 1 h 40 min · 40%", "  Write up the meeting · 1 h 40 min · 40%",
                                             "acme/app · 1 h 15 min · 30%", "Local tasks · 50 min · 20%",
                                             "No task · 25 min · 10%"}));
        QCOMPARE(listed(w, "cursor"), QStringList{"home/notes · 1 h 40 min · 40%"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w), closed);

        // A repository of two issues has them both, the most minutes first,
        // and the local tasks open the same way, by either Enter key. Both
        // stay open, side by side.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).size(), 6);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"Local tasks · 50 min · 20%"});
        QTest::keyClick(w.window, Qt::Key_Enter);
        const QStringList both{"home/notes · 1 h 40 min · 40%",
                               "acme/app · 1 h 15 min · 30%",
                               "  Fix the crash on resume · 50 min · 20%",
                               "  Draw the icon · 25 min · 10%",
                               "Local tasks · 50 min · 20%",
                               "  Lecture 3 · 25 min · 10%",
                               "  Problem set 1 · 25 min · 10%",
                               "No task · 25 min · 10%"};
        QTRY_COMPARE(listed(w), both);
        QCOMPARE(listed(w, "cursor"), QStringList{"Local tasks · 50 min · 20%"});

        // A key held down opens or closes the row once.
        QTest::keyPress(w.window, Qt::Key_Return);
        for (int repeat = 0; repeat < 3; ++repeat) {
            QKeyEvent again(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, "\r", true);
            QCoreApplication::sendEvent(w.window, &again);
        }
        QTest::keyRelease(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).size(), 6);
        QTest::qWait(50);
        QCOMPARE(listed(w).size(), 6);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w), both);
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aClickOnARowOpensOrClosesIt()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        const QStringList closed{"home/notes · 1 h 40 min · 40%", "acme/app · 1 h 15 min · 30%",
                                 "Local tasks · 50 min · 20%", "No task · 25 min · 10%"};
        QTRY_COMPARE(listed(w), closed);
        // A click on the middle of a row, by its place from the top, the
        // page scrolled to it first.
        const auto click = [&](int place) {
            QQuickItem *row = everyRow(w).value(place);
            QVERIFY(row && row->width() > 0);
            scrollTo(w, row);
            QVERIFY(inSight(row, pageOf(w)));
            QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier,
                              row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        };

        // A click on a row opens it, and puts the cursor on it; one on
        // another row opens that one as well.
        click(1);
        const QStringList acme{"home/notes · 1 h 40 min · 40%", "acme/app · 1 h 15 min · 30%",
                               "  Fix the crash on resume · 50 min · 20%", "  Draw the icon · 25 min · 10%",
                               "Local tasks · 50 min · 20%", "No task · 25 min · 10%"};
        QTRY_COMPARE(listed(w), acme);
        QCOMPARE(listed(w, "cursor"), QStringList{"acme/app · 1 h 15 min · 30%"});
        click(4);
        QTRY_COMPARE(listed(w).size(), 8);
        QCOMPARE(listed(w).mid(4, 3), (QStringList{"Local tasks · 50 min · 20%", "  Lecture 3 · 25 min · 10%",
                                                   "  Problem set 1 · 25 min · 10%"}));
        QCOMPARE(listed(w, "cursor"), QStringList{"Local tasks · 50 min · 20%"});

        // A click on an opened row closes it, and Enter goes on from there.
        click(4);
        QTRY_COMPARE(listed(w), acme);
        click(1);
        QTRY_COMPARE(listed(w), closed);
        QCOMPARE(listed(w, "cursor"), QStringList{"acme/app · 1 h 15 min · 30%"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w), acme);

        // The click that closes the shortcuts is not a click on the row
        // under them.
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        click(0);
        QTRY_VERIFY(!w.window->property("helpVisible").toBool());
        QTest::qWait(50);
        QCOMPARE(listed(w), acme);
        QCOMPARE(listed(w, "cursor"), QStringList{"acme/app · 1 h 15 min · 30%"});
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theRowOfNoTaskAndTheRowOfATaskHaveNothingToOpen()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w).size(), 4);

        // The local tasks are opened, and the cursor moved to the row of no
        // task, the last.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        const QStringList open{"home/notes · 1 h 40 min · 40%", "acme/app · 1 h 15 min · 30%",
                               "Local tasks · 50 min · 20%", "  Lecture 3 · 25 min · 10%",
                               "  Problem set 1 · 25 min · 10%", "No task · 25 min · 10%"};
        QTRY_COMPARE(listed(w), open);
        for (int press = 0; press < 3; ++press)
            QTest::keyClick(w.window, Qt::Key_J);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"No task · 25 min · 10%"});

        // Enter there opens nothing, and nor does a click.
        const auto click = [&](int place) {
            QQuickItem *row = everyRow(w).value(place);
            QVERIFY(row && row->width() > 0);
            scrollTo(w, row);
            QVERIFY(inSight(row, pageOf(w)));
            QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier,
                              row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        };
        QTest::keyClick(w.window, Qt::Key_Return);
        click(5);
        QTest::qWait(50);
        QCOMPARE(listed(w), open);
        QCOMPARE(listed(w, "cursor"), QStringList{"No task · 25 min · 10%"});

        // Nor does it on the row of a task, which closes nothing either: a
        // click puts the cursor there, and that is all.
        QTest::keyClick(w.window, Qt::Key_K);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"  Problem set 1 · 25 min · 10%"});
        QTest::keyClick(w.window, Qt::Key_Return);
        click(3);
        QTest::qWait(50);
        QCOMPARE(listed(w), open);
        QCOMPARE(listed(w, "cursor"), QStringList{"  Lecture 3 · 25 min · 10%"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::qWait(50);
        QCOMPARE(listed(w), open);
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTasksStandApartUnderTheirGroupWithBarsOnTheGroupsScale()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w).size(), 4);

        // The two repositories are opened, and the local tasks.
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_Return);
        for (int press = 0; press < 3; ++press)
            QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_Return);
        // Each share is of the total of the period, the tasks' as well.
        QTRY_COMPARE(listed(w), (QStringList{"home/notes · 1 h 40 min · 40%", "  Write up the meeting · 1 h 40 min · 40%",
                                             "acme/app · 1 h 15 min · 30%", "  Fix the crash on resume · 50 min · 20%",
                                             "  Draw the icon · 25 min · 10%", "Local tasks · 50 min · 20%",
                                             "  Lecture 3 · 25 min · 10%", "  Problem set 1 · 25 min · 10%",
                                             "No task · 25 min · 10%"}));
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        // A part of a row, by the row's place from the top, as it is now:
        // a list that turns around makes its rows anew. None while the row
        // isn't there: whole() says that each of the nine rows has all its
        // parts, and is asked before they are read.
        const auto of = [&](int place, const char *name) {
            QQuickItem *row = everyRow(w).value(place);
            return row ? item(row, name) : nullptr;
        };
        const auto whole = [&] {
            const QList<QQuickItem *> nine = everyRow(w);
            for (QQuickItem *row : nine) {
                for (const char *name : {"name", "time", "share", "track", "bar"}) {
                    if (!item(row, name))
                        return false;
                }
            }
            return nine.size() == 9;
        };

        // The bars of the tasks are measured as the groups' are, against
        // the longest group: a task that took as long as a group has a bar
        // as long as that group's, whichever group it is in.
        const auto bars = [&] {
            QList<int> bars;
            for (QQuickItem *row : everyRow(w))
                bars << qRound(filled(row) * 100);
            return bars;
        };
        QTRY_COMPARE(bars(), (QList<int>{100, 100, 75, 50, 25, 50, 25, 25, 25}));
        QVERIFY(whole());
        QCOMPARE(of(1, "bar")->width(), of(0, "bar")->width());
        QCOMPARE(of(3, "bar")->width(), of(5, "bar")->width());
        QCOMPARE(of(4, "bar")->width(), of(8, "bar")->width());

        // The tasks are set apart from the groups by their place: a task's
        // name starts further in than its group's, and the tasks' names in
        // one line. Their tracks are the groups' tracks, and their times and
        // shares stand in the groups' columns.
        const auto apart = [&](qreal (*start)(QQuickItem *), qreal (*end)(QQuickItem *), int inwards) {
            for (int place : {1, 3, 4, 6, 7}) {
                if ((start(of(place, "name")) - start(of(0, "name"))) * inwards < 8)
                    return false;
                if (start(of(place, "name")) != start(of(1, "name")) || start(of(place, "track")) != start(of(0, "track"))
                    || end(of(place, "track")) != end(of(0, "track")) || end(of(place, "time")) != end(of(0, "time"))
                    || end(of(place, "share")) != end(of(0, "share")))
                    return false;
            }
            return true;
        };
        QTRY_VERIFY(whole() && apart(left, right, 1));
        QCOMPARE(left(of(1, "bar")), left(of(1, "track")));

        // Read from the right, they are further in from the right, and the
        // bars start at the right end of their tracks.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(listed(w).value(1), QString("  Write up the meeting · ۱ h ۴۰ min · ۴۰%"));
        QTRY_VERIFY(whole() && apart(right, left, -1));
        QTRY_COMPARE(right(of(3, "bar")), right(of(3, "track")));
        QCOMPARE(of(3, "bar")->width(), of(5, "bar")->width());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLineOverTheRowsNamesTheTaskThatTookTheLongest()
    {
        // Focus sessions of no task only: the rows have no task to name.
        {
            Window w([](Rig &rig) { finish(rig, "", 2); });
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTest::keyClick(w.window, Qt::Key_G);
            QTRY_COMPARE(rows(w), QStringList{"No task · 50 min · 100%"});
            QCOMPARE(titleOf(w, "whereItWent"), QString("Where it went"));
            QCOMPARE(takeaway(w, "whereItWent"), QString());
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Ten focus sessions for three issues, two local tasks and no task.
        // The issue of four sessions took the longest, whatever its group.
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w).size(), 4);
        QCOMPARE(titleOf(w, "whereItWent"), QString("Where it went"));
        QCOMPARE(takeaway(w, "whereItWent"), QString("Top task: Write up the meeting, 1 h 40 min"));

        // Nothing is pressed from here on. Four more sessions for another
        // issue make it the longest.
        finish(w.rig, "Draw the icon", 4);
        QTRY_COMPARE(takeaway(w, "whereItWent"), QString("Top task: Draw the icon, 2 h 5 min"));

        // In the window's language, here German.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(takeaway(w, "whereItWent"), QString("Top-Aufgabe: Draw the icon, 2 Std. 5 Min."));
        QCOMPARE(titleOf(w, "whereItWent"), QString("Wohin die Zeit ging"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLongTopTaskIsCutShortAndItsTimeKept()
    {
        // Four focus sessions for an issue with a long title, in German,
        // whose times are the longest to write, in the smallest window.
        const QString title = "Write the chapter on water clocks, sundials and the first mechanical clocks of Europe";
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 7, title)});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 1);
        finish(w.rig, title, 4);
        write(w.rig.dir.filePath("language"), "de\n");
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_G);

        // The line names the start of the task, cut short, and its time
        // whole, in one line inside the window.
        QTRY_VERIFY(takeaway(w, "whereItWent").endsWith(", 1 Std. 40 Min."));
        const QString line = takeaway(w, "whereItWent");
        QVERIFY2(line.startsWith("Top-Aufgabe: Write the") && line.contains(QChar(0x2026)), qPrintable(line));
        QQuickItem *said = item(part(w, "whereItWent"), "takeaway");
        QVERIFY(said);
        QTRY_VERIFY(!said->property("truncated").toBool());
        QCOMPARE(said->property("lineCount").toInt(), 1);
        QVERIFY(said->mapToScene(QPointF()).x() >= 28);
        QVERIFY(said->mapToScene(QPointF(said->property("contentWidth").toReal(), 0)).x() <= 360 - 28);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void eachRowHasASparkOfWhatItHadInEachBar()
    {
        // Two focus sessions for a local task on Tuesday the 10th of March,
        // one of no task on Thursday the 12th, and one for another local
        // task on Monday the 16th, which is today.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3", 2);
            daysLater(rig, 2);
            finish(rig, "");
            daysLater(rig, 4);
            finish(rig, "Problem set 1");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), (QStringList{"Local tasks · 1 h 15 min · 75%", "No task · 25 min · 25%"}));
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        const auto colour = [](QQuickItem *of) { return of->property("color").value<QColor>(); };

        // Each row has a bar for each of the seven days, as tall as what its
        // group had that day against the most a group had in one: the local
        // tasks' fifty minutes on the 10th, fourteen pixels. A day with none
        // has a stub of a pixel, in the foreground made faint.
        QCOMPARE(sparkOf(groups(w).value(0)), (QList<int>{14, 1, 1, 1, 1, 1, 7}));
        QCOMPARE(sparkOf(groups(w).value(1)), (QList<int>{1, 1, 7, 1, 1, 1, 1}));
        QQuickItem *spark = item(groups(w).value(0), "spark");
        QVERIFY(spark);
        QList<QQuickItem *> bars = items(spark, "sparkBar");
        std::stable_sort(bars.begin(), bars.end(), [&](QQuickItem *a, QQuickItem *b) { return left(a) < left(b); });
        QCOMPARE(bars.size(), 7);
        QCOMPARE(colour(bars.first()), colour(part(w, "heading")));
        QCOMPARE(colour(bars.at(1)).rgb(), colour(part(w, "total")).rgb());
        QVERIFY(colour(bars.at(1)).alphaF() < 0.25);
        // A pixel stands between one bar and the next, and the spark is
        // between the name and the time.
        for (qsizetype i = 1; i < bars.size(); ++i)
            QCOMPARE(left(bars.at(i)) - right(bars.at(i - 1)), 1.0);
        QQuickItem *row = groups(w).value(0);
        QVERIFY(right(item(row, "name")) <= left(spark) && right(spark) <= left(item(row, "time")));

        // The tasks of an opened group have theirs, on the same scale.
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).size(), 4);
        QCOMPARE(sparkOf(everyRow(w).value(1)), (QList<int>{14, 1, 1, 1, 1, 1, 1}));
        QCOMPARE(sparkOf(everyRow(w).value(2)), (QList<int>{1, 1, 1, 1, 1, 1, 7}));

        // The thirty days have thirty bars, which touch.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(sparkOf(groups(w).value(0)).size(), 30);
        QCOMPARE(sparkOf(groups(w).value(0)).first(), 1);
        QCOMPARE(sparkOf(groups(w).value(0)).at(23), 14);
        QCOMPARE(sparkOf(groups(w).value(0)).last(), 7);
        QCOMPARE(item(groups(w).value(0), "spark")->property("spacing").toReal(), 0.0);

        // All time has a bar for every seven days: one so far, in which the
        // local tasks had the most.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(sparkOf(groups(w).value(0)), QList<int>{14});
        QCOMPARE(sparkOf(groups(w).value(1)), QList<int>{5});

        // In the smallest window the sparks make way for the names.
        w.window->resize(360, 480);
        QTRY_COMPARE(sparkOf(groups(w).value(0)), QList<int>());
        QVERIFY(item(groups(w).value(0), "name")->width() >= 100);

        // Read from the right, they run from the right too.
        w.window->resize(460, 600);
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(periods(w), (QStringList{"۷ days", "۳۰ days", "All time"}));
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(sparkOf(groups(w).value(0)), (QList<int>{14, 1, 1, 1, 1, 1, 7}));
        spark = item(groups(w).value(0), "spark");
        bars = items(spark, "sparkBar");
        std::stable_sort(bars.begin(), bars.end(), [](QQuickItem *a, QQuickItem *b) {
            return a->property("index").toInt() < b->property("index").toInt();
        });
        QVERIFY(left(bars.first()) > left(bars.last()));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void resizingTheWindowRecutsTheSparksWithoutTouchingTheRows()
    {
        // A focus session for a local task every seven days for a hundred
        // and twenty sevens, up to today, the 10th of March 2026, and one of
        // no task today.
        Window w([](Rig &rig) {
            QFile history(rig.backend->historyFile());
            QVERIFY(history.open(QIODevice::Append));
            for (int seven = 119; seven >= 0; --seven)
                history.write(QString("%1T12:00:00\t25\tLecture 3\n")
                                  .arg(QDate(2026, 3, 10).addDays(-7 * seven).toString(Qt::ISODate))
                                  .toUtf8());
            history.write("2026-03-10T11:00:00\t25\n");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_L);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(rows(w).size(), 2);
        // How many bars a row's spark has; none where it is out of sight.
        const auto sparkBars = [](QQuickItem *row) {
            QQuickItem *spark = row ? item(row, "spark") : nullptr;
            return spark && spark->isVisible() ? items(spark, "sparkBar").size() : 0;
        };

        // The sparks have room for seventy-three bars at this width, a
        // pixel each: they have the latest seventy-three sevens.
        QTRY_COMPARE(sparkBars(groups(w).value(0)), 73);
        QCOMPARE(sparkBars(groups(w).value(1)), 73);
        // The cursor goes to the second row. And a focus session finishes
        // behind Pomo's back, which its stats would have if they were added
        // up anew.
        QTest::keyClick(w.window, Qt::Key_J);
        const QStringList said = rows(w);
        QCOMPARE(rows(w, "cursor"), QStringList{said.value(1)});
        const QPointer<QQuickItem> first = groups(w).value(0), second = groups(w).value(1);
        QFile history(w.rig.backend->historyFile());
        QVERIFY(history.open(QIODevice::Append));
        history.write("2026-03-10T11:30:00\t25\n");
        history.close();

        // A wider window has room for ninety-eight. The sparks are cut anew
        // in the rows that were there: they say what they said, the cursor
        // is where it was, and the history was not read again.
        w.window->resize(600, 600);
        QTRY_COMPARE(sparkBars(groups(w).value(0)), 98);
        QCOMPARE(sparkBars(groups(w).value(1)), 98);
        QVERIFY(first && second);
        QCOMPARE(groups(w), (QList<QQuickItem *>{first.data(), second.data()}));
        QCOMPARE(rows(w), said);
        QCOMPARE(rows(w, "cursor"), QStringList{said.value(1)});

        // The stats are added up anew when they come up again, and have
        // that session then.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(rows(w), (QStringList{"No task · 50 min · 67%", "Local tasks · 25 min · 33%"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRowThatOpensHasAChevronThatTurnsWhenItDoes()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w).size(), 4);
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        // A part of a row, by the row's place from the top.
        const auto of = [&](int place, const char *name) {
            QQuickItem *row = everyRow(w).value(place);
            return row ? item(row, name) : nullptr;
        };
        // Which way each row's chevron points, from the top: "right" at the
        // name, "down" at the tasks, or "left"; "none" for a row without.
        const auto chevrons = [&] {
            QStringList chevrons;
            for (QQuickItem *row : everyRow(w)) {
                const QQuickItem *chevron = item(row, "chevron");
                const int turned = chevron ? qRound(chevron->rotation()) : -1;
                chevrons << (!chevron || !chevron->isVisible() ? "none"
                             : turned == 0                     ? "right"
                             : turned == 90                    ? "down"
                             : turned == 180                   ? "left"
                                                               : QString::number(turned));
            }
            return chevrons;
        };

        // The repositories and the local tasks have tasks to open, and a
        // chevron before the name that points at it; no task has nothing to
        // open, and no chevron.
        QCOMPARE(chevrons(), (QStringList{"right", "right", "right", "none"}));
        QVERIFY(right(of(0, "chevron")) <= left(of(0, "name")));

        // Opened, a row's chevron points down at its tasks, which have none.
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).size(), 5);
        QCOMPARE(chevrons(), (QStringList{"down", "none", "right", "right", "none"}));

        // Read from the right, a closed row's chevron points left, at the
        // name, which is on that side of it.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(chevrons(), (QStringList{"down", "none", "left", "left", "none"}));
        QTRY_VERIFY(left(of(2, "chevron")) >= right(of(2, "name")));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorMovesOverTheTasksOfAnOpenedRowAndThePageScrollsWithIt()
    {
        // Ten local tasks, "Lecture 1" to "Lecture 10", with focus sessions
        // of five minutes: one for the first, two for the second, and so on
        // to ten for the tenth; and one of no task.
        Window w([](Rig &rig) {
            rig.backend->adjust(-20);
            for (int n = 1; n <= 10; ++n)
                finish(rig, QString("Lecture %1").arg(n), n);
            finish(rig, "");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w), (QStringList{"Local tasks · 4 h 35 min · 98%", "No task · 5 min · 2%"}));

        // The local tasks are opened: more rows than the window has room
        // for, every task in a row of its own.
        QTest::keyClick(w.window, Qt::Key_Return);
        const QStringList all{"Local tasks · 4 h 35 min · 98%", "  Lecture 10 · 50 min · 18%", "  Lecture 9 · 45 min · 16%",
                              "  Lecture 8 · 40 min · 14%",     "  Lecture 7 · 35 min · 13%",  "  Lecture 6 · 30 min · 11%",
                              "  Lecture 5 · 25 min · 9%",      "  Lecture 4 · 20 min · 7%",   "  Lecture 3 · 15 min · 5%",
                              "  Lecture 2 · 10 min · 4%",      "  Lecture 1 · 5 min · 2%",    "No task · 5 min · 2%"};
        QQuickItem *page = pageOf(w);
        QVERIFY(page);
        QTRY_COMPARE(listed(w), all);
        QTRY_VERIFY(page->height() > 0);
        QTRY_VERIFY(page->property("contentHeight").toReal() > page->height());

        // The cursor goes down over the tasks to the row of no task, row by
        // row, and the page scrolls to keep its row in sight.
        for (int row = 0; row < 12; ++row) {
            QTRY_COMPARE(listed(w, "cursor"), QStringList{all.at(row)});
            QVERIFY(underTheCursor(w));
            QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
            QTest::keyClick(w.window, row % 2 ? Qt::Key_J : Qt::Key_Down);
        }
        QCOMPARE(listed(w, "cursor"), QStringList{all.last()});
        QVERIFY(page->property("contentY").toReal() > 0);
        // And back up to the first row, and from there to the top of the
        // page.
        for (int row = 11; row >= 0; --row) {
            QTRY_COMPARE(listed(w, "cursor"), QStringList{all.at(row)});
            QVERIFY(underTheCursor(w));
            QTRY_VERIFY(underTheCursor(w) && inSight(underTheCursor(w), page));
            QTest::keyClick(w.window, row % 2 ? Qt::Key_K : Qt::Key_Up);
        }
        QCOMPARE(listed(w, "cursor"), QStringList{all.first()});
        QTRY_VERIFY(page->property("atYBeginning").toBool());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRowOpenedLowOnThePageBringsItsTasksInSight()
    {
        // Ten repositories, an issue in each, and ten local tasks, with
        // focus sessions of five minutes: one for each local task, and
        // eleven for the first repository's issue, twelve for the second's
        // and so on to twenty for the tenth's. The local tasks are the last
        // row, and the first repository's the one above it. In the smallest
        // window, whose page has room for fewer rows than that.
        Window w(assignTenIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.tasks.rowCount(), 10);
        w.rig.backend->adjust(-20);
        for (int n = 1; n <= 10; ++n)
            finish(w.rig, QString("Issue %1").arg(n), n + 10);
        for (int n = 1; n <= 10; ++n)
            finish(w.rig, QString("Lecture %1").arg(n));
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_G);
        QQuickItem *page = pageOf(w);
        QVERIFY(page);
        QTRY_COMPARE(everyRow(w).size(), 11);
        QTRY_VERIFY(page->height() > 0);
        // The rows in sight, from the top down, as listed() has them.
        const auto inSightNow = [&] {
            QStringList shown;
            for (QQuickItem *row : everyRow(w)) {
                if (inSight(row, page))
                    shown << (row->objectName() == "groupTask" ? "  " : "") + says(row, "name");
            }
            return shown;
        };

        // The cursor goes down to the first repository's row, which the
        // page scrolls to the bottom of the window's room.
        for (int press = 0; press < 9; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"acme/app1 · 55 min · 7%"});
        QTRY_COMPARE(inSightNow().last(), QString("acme/app1"));

        // Opened, its one task comes into sight under it, and the row stays
        // in sight.
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(inSightNow().mid(inSightNow().size() - 2), (QStringList{"acme/app1", "  Issue 1"}));
        QCOMPARE(listed(w, "cursor"), QStringList{"acme/app1 · 55 min · 7%"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(everyRow(w).size(), 11);

        // The local tasks have more tasks than the page has room for.
        // Opened, the row goes up to the top of the window, with as many of
        // its tasks under it as there is room for, the first first.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"Local tasks · 50 min · 6%"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(everyRow(w).size(), 21);
        QTRY_COMPARE(inSightNow().value(0), QString("Local tasks"));
        QVERIFY(inSightNow().size() > 3);
        for (int n = 1; n < inSightNow().size(); ++n)
            QCOMPARE(inSightNow().at(n), QString("  Lecture %1").arg(n));
        QCOMPARE(listed(w, "cursor"), QStringList{"Local tasks · 50 min · 6%"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void everyRowIsClosedEachTimeTheStatsAreShown()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        const QStringList closed{"home/notes · 1 h 40 min · 40%", "acme/app · 1 h 15 min · 30%",
                                 "Local tasks · 50 min · 20%", "No task · 25 min · 10%"};
        // Opens the first row and the second, with the cursor left on a task
        // of the second.
        const auto openTwo = [&] {
            QTest::keyClick(w.window, Qt::Key_Return);
            QTest::keyClick(w.window, Qt::Key_J);
            QTest::keyClick(w.window, Qt::Key_J);
            QTest::keyClick(w.window, Qt::Key_Return);
            QTest::keyClick(w.window, Qt::Key_J);
            QTRY_COMPARE(listed(w).size(), 7);
            QCOMPARE(listed(w, "cursor"), QStringList{"  Fix the crash on resume · 50 min · 20%"});
        };

        // Left with G, or with Esc, or with T, the stats come up again with
        // every row closed and the cursor on the first.
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w), closed);
        openTwo();
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w), closed);
        QCOMPARE(listed(w, "cursor"), QStringList{closed.first()});
        openTwo();
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w), closed);
        QCOMPARE(listed(w, "cursor"), QStringList{closed.first()});
        openTwo();
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QTRY_COMPARE(listed(w), closed);
        QCOMPARE(listed(w, "cursor"), QStringList{closed.first()});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whenThePeriodChangesTheOpenedRowsStayOpenAndTheCursorOnItsRow()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks(), (QStringList{"acme/app#12", "home/notes#3"}));
        fortyDaysWithIssues(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);

        // In the last seven days the local tasks are opened, and the cursor
        // put on their one task.
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_J);
        QTRY_COMPARE(listed(w), (QStringList{"Local tasks · 25 min · 100%", "  Lecture 3 · 25 min · 100%"}));
        QCOMPARE(listed(w, "cursor"), QStringList{"  Lecture 3 · 25 min · 100%"});

        // In the last thirty days they are open still, with what their task
        // took in those days and its share of them, and the cursor is on it.
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(listed(w), (QStringList{"home/notes · 1 h 40 min · 57%", "No task · 50 min · 29%",
                                             "Local tasks · 25 min · 14%", "  Lecture 3 · 25 min · 14%"}));
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"  Lecture 3 · 25 min · 14%"});

        // A repository is opened there as well, and all time has both open,
        // the cursor on the repository's row.
        for (int press = 0; press < 3; ++press)
            QTest::keyClick(w.window, Qt::Key_K);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).size(), 5);
        QTest::keyClick(w.window, Qt::Key_L);
        QTRY_COMPARE(listed(w), (QStringList{"Local tasks · 2 h 30 min · 40%", "  Lecture 3 · 2 h 30 min · 40%",
                                             "home/notes · 1 h 40 min · 27%", "  Write up the meeting · 1 h 40 min · 27%",
                                             "acme/app · 1 h 15 min · 20%", "No task · 50 min · 13%"}));
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"home/notes · 1 h 40 min · 27%"});

        // The repository of forty days ago is opened, and the cursor put on
        // its task. The last thirty days have neither the repository nor
        // its task: the cursor goes to the first row there.
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_J);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"  Fix the crash on resume · 1 h 15 min · 20%"});
        QTest::keyClick(w.window, Qt::Key_H);
        const QStringList thirty{"home/notes · 1 h 40 min · 57%", "  Write up the meeting · 1 h 40 min · 57%",
                                 "No task · 50 min · 29%", "Local tasks · 25 min · 14%", "  Lecture 3 · 25 min · 14%"};
        QTRY_COMPARE(listed(w), thirty);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{thirty.first()});

        // It was never closed: back in all time it is open, and so it is
        // with a period chosen by a click, at the top of the page.
        QQuickItem *all = named(w).value(2);
        QVERIFY(all && all->width() > 0);
        scrollTo(w, all);
        QVERIFY(inSight(all, pageOf(w)));
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier,
                          all->mapToScene(QPointF(all->width() / 2, all->height() / 2)).toPoint());
        QTRY_COMPARE(listed(w), (QStringList{"Local tasks · 2 h 30 min · 40%", "  Lecture 3 · 2 h 30 min · 40%",
                                             "home/notes · 1 h 40 min · 27%", "  Write up the meeting · 1 h 40 min · 27%",
                                             "acme/app · 1 h 15 min · 20%", "  Fix the crash on resume · 1 h 15 min · 20%",
                                             "No task · 50 min · 13%"}));
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"home/notes · 1 h 40 min · 27%"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSessionThatFinishesWithARowOpenIsInItsTasksAtOnce()
    {
        Window w(assignThreeIssues);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 3);
        finishTenSessions(w.rig);
        QTest::keyClick(w.window, Qt::Key_G);

        // The repository of two issues is opened, and the cursor put on the
        // issue that took less.
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"  Draw the icon · 25 min · 10%"});

        // Nothing is pressed from here on. Two focus sessions finish for
        // that issue: it is the longer of the two now, and its repository
        // the longest row, which is open still. The cursor has gone with
        // the issue.
        finish(w.rig, "Draw the icon", 2);
        QTRY_COMPARE(listed(w), (QStringList{"acme/app · 2 h 5 min · 42%", "  Draw the icon · 1 h 15 min · 25%",
                                             "  Fix the crash on resume · 50 min · 17%", "home/notes · 1 h 40 min · 33%",
                                             "Local tasks · 50 min · 17%", "No task · 25 min · 8%"}));
        QCOMPARE(says(w, "total"), QString("5 h"));
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"  Draw the icon · 1 h 15 min · 25%"});

        // With the local tasks open as well, four sessions finish for a
        // local task there was none of: it has a row among them at once,
        // the first, and they are the longest group.
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).size(), 8);
        finish(w.rig, "Essay outline", 4);
        QTRY_COMPARE(listed(w), (QStringList{"Local tasks · 2 h 30 min · 38%", "  Essay outline · 1 h 40 min · 25%",
                                             "  Lecture 3 · 25 min · 6%", "  Problem set 1 · 25 min · 6%",
                                             "acme/app · 2 h 5 min · 31%", "  Draw the icon · 1 h 15 min · 19%",
                                             "  Fix the crash on resume · 50 min · 13%", "home/notes · 1 h 40 min · 25%",
                                             "No task · 25 min · 6%"}));
        QTRY_COMPARE(listed(w, "cursor"), QStringList{"Local tasks · 2 h 30 min · 38%"});
        QCOMPARE(w.view(), QString("stats"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anOpenedRowStaysReadableInTheSmallestWindow()
    {
        // Four focus sessions for an issue with a long title, in German,
        // whose times are the longest to write, and one for a local task;
        // the repository is opened in the smallest window, far down its
        // page.
        const QString title = "Write the chapter on water clocks, sundials and the first mechanical clocks of Europe";
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 7, title)});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.marks().size(), 1);
        finish(w.rig, title, 4);
        finish(w.rig, "Lecture 3");
        write(w.rig.dir.filePath("language"), "de\n");
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(listed(w).mid(0, 2), (QStringList{"acme/app · 1 Std. 40 Min. · 80 %",
                                                       "  " + title + " · 1 Std. 40 Min. · 80 %"}));
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };

        // The task's long name is cut short in its one line, and what is
        // left of it is still a good part of the row. Its time and its share
        // are there whole, after the name and inside the window, and so is
        // its track.
        QQuickItem *opened = everyRow(w).value(0), *task = everyRow(w).value(1);
        QVERIFY(opened && task);
        QQuickItem *name = item(task, "name"), *time = item(task, "time"), *share = item(task, "share");
        QQuickItem *track = item(task, "track");
        QVERIFY(name && time && share && track);
        QTRY_VERIFY(name->property("truncated").toBool());
        QCOMPARE(name->property("lineCount").toInt(), 1);
        QVERIFY(left(name) >= 28 && name->width() >= 100);
        for (QQuickItem *label : {time, share}) {
            const QByteArray whole = label->objectName().toUtf8();
            QTRY_VERIFY2(label->width() >= label->property("implicitWidth").toReal(), whole.constData());
            QVERIFY2(label->isVisible() && !label->property("truncated").toBool(), whole.constData());
            QVERIFY2(left(label) >= right(name) && right(label) <= 360 - 28, whole.constData());
        }
        QVERIFY(left(track) >= 28 && right(track) <= 360 - 28);
        // The opened row and its task have been brought in sight, one under
        // the other.
        QQuickItem *page = pageOf(w);
        QVERIFY(page);
        QTRY_VERIFY(inSight(opened, page));
        QVERIFY(inSight(task, page));
        QVERIFY(task->mapToScene(QPointF()).y() >= opened->mapToScene(QPointF(0, opened->height())).y());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(StatsViewTests)
#include "stats_view_tests.moc"
