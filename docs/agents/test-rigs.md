# Test rigs

Which test file and rig a change belongs in, the recipes that reading a
rig does not give away, and how to see the window or the bar's card where
there is no display. The rigs and helpers are in `tests/rig.h`, each under
a comment that says what it is, and a test is named here by its function.
What goes wrong around the tests is in [traps.md](traps.md).

## Where a change belongs

Each file is a test program of its own, built into `build/<name>` and
known to ctest by that name. A new `tests/<name>_tests.cpp` needs no line
in `CMakeLists.txt`; its class inherits `PomoTest`. The smoke script is
one story from top to bottom in one sandbox: a new step goes where the
state it needs already is, and leaves what the next step expects.

| File | What is tested there | Built on |
| --- | --- | --- |
| `timer_tests` | Phases, sessions, the day's count, history, undo of the timer, restarts, sleep, the saved timer | `Rig` |
| `tasklist_tests` | The task list without the window: `pomo task`, saving, stats by task, done and removed | `Rig` |
| `stats_tests` | The stats as `src/stats` adds them up from what a Pomo saved: by repository, the local tasks, no task, and what each period takes in: the last seven days, the last thirty and all time, with the turn of the day at four, and their bars by day and by seven; the tasks inside each group, under the names they have now. And every rule of the stats page, through `Stats::summary` and `Summary::inSight`: the total against as many days before, the time a day on average and the days in a row; the bars in sight for a room and which of the period's bars each is, the tallest of them, each bar's length and the average's, and which bars name their days; what the line over the chart counts, over the whole period; each row's share, and its length against the longest group, a task's too; each row's spark, cut to its room and never more than the chart, against one most; the hours the grid shows, each one's length and its strength on each day, and the two busiest marked; the top task | `Rig`; for issues, `Window` and its `gh` |
| `alarm_tests` | The alarm and the notification at the end of a phase | `Bell` |
| `quiet_tests` | Quiet focus (Do Not Disturb) | `Hush` |
| `control_tests` | Hooks, the control channel, the state file for the bar | `Rig`, a `Control` made by hand |
| `widget_tests` | The bar widget and its card: `BarModel`, plain text, the widget's catalogs, the version | `BarModel`, `widgetFiles()` |
| `theme_tests` | The theme | a `Theme` made by hand |
| `language_tests` | The translator and the window's catalogs | a `Translator` made by hand |
| `window_tests` | The window itself: the timer's view, keys, the shortcuts overlay | `Window` |
| `tasklist_view_tests` | The task list in the window: opening on it, the cursor, the order, picking, how it looks | `Window` |
| `tasklist_done_tests` | `X`, done, and the one `Ctrl+Z` order | `Window` |
| `tasklist_edit_tests` | `A`, `E`, `Delete` and taking them back | `Window` |
| `stats_view_tests` | The stats page in the window, for what only a window shows: `G` and the way back, the periods, the total and its figures, the chart, the grid and the rows with their sparks, each drawn at the lengths the stats give it, the cursor and the pointer, keeping up with the timer and the day, its keys in the shortcuts, the words in the language and their side, the colours, the pitches, the smallest window; a row opened into its tasks | `Window`; for repositories, its `gh` |
| `github_issues_tests` | Issues in the task list: the search, refresh, failures, the source switched off | `Window` and its `gh` |
| `github_close_tests` | Closing and reopening an issue from Pomo | `Window` and its `gh` |
| `smoke.sh` | All of `src/main.cpp`: commands, exit codes, a second Pomo, `widget install` | the built `pomo` in a sandbox |

## What every test keeps to

- A test is named as a sentence about Pomo (`aHeldKeyActsOnce`) and asks
  Pomo the way its user does: a key, a click, a command through
  `control.handle()`, a saved file, the line at the bottom of the window.
  No class has an accessor for the tests, and no test makes a `TaskList`:
  it goes through `Backend`, the window or the files.
- A window test starts with `QVERIFY(w.window)` and
  `QVERIFY(QTest::qWaitForWindowExposed(w.window))`, and ends with
  `QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')))`.
  Nothing checks the warnings for it.
- A real thing is waited for with `QTRY_COMPARE` or `QTRY_VERIFY`.
  `QTest::qWait` is only for showing that something did not happen.

## The clock

A `Rig` starts at noon, and time moves only when a test moves it:
`rig.pass(ms)` is time awake, `rig.sleep(ms)` the lid closed or the clock
set, and both tick the timer. A day turns at four in the morning
(`Stats::dayOf`), so sixteen hours cross into the next one. A Pomo
closed and opened again on the same files:

```cpp
rig.backend.reset();          // closed
rig.now += 3 * 3600000;       // pass() would tick a backend that is gone
Rig::Reopen next(rig);
QCOMPARE(next->completed(), 1);
```

A window opened on what another one saved is `Window next(before,
&w.rig)`; `theTaskListOpensWithTheIssuesFromLastTime` closes the first
after it. On a new day a Pomo left open takes the first `toggle()` to
bring up the day's timer and the second to start it
(`aPomoLeftOpenOvernightStartsOverAtTheFirstPress`).

For the days of the stats, `march(17, 4, 1)` is a moment of the month a
rig starts in: `rig.sleep(march(17, 4, 1) - rig.now)` moves the clock
there, a minute past the turn of the day. `april(9, 4)` is the same of the
month after, for the thirty days. `daysLater(rig, 6)` lets six days go by
with Pomo open and makes that first press, so `finish()` works after it as
it did on the first day.

Of a `Window`'s parts only the timer, the `Backend`, is made before
`before` runs, and it has read `pomo.conf` by then. Every other part is
made after `before` and starts from what it left, `pomo.conf` included:
the translator, the theme, `Control`, the `Alarm`, `Quiet`, the task
list's model, the stats model and the GitHub source. None of them is
there to hear what `before` does to the timer: a phase that runs out in
`before` rings no alarm, and its notification is in `rig.notes` at once,
with no quiet focus to hold it back. For phase lengths of its own a test
writes the file and makes a `Backend` by hand, as
`theLongBreakComesAfterAsManySessionsAsPomoConfSays` does.

## Finishing a focus session quickly

`finish(rig, "Lecture 3", 2)` makes the task the current one and runs two
focus sessions out, the breaks skipped; a window test calls it in `before`
or on `w.rig`. By hand it is `rig.backend->toggle()` and
`rig.pass(qint64(rig.backend->total()) * 1000)`, which leaves the break
waiting to be started.

Given an issue's title, `finish` spends the sessions on the issue, but only
once the issue is in the task list: before GitHub's answer is in, the title
adds a local task of that name. Wait for the issue's row first, as
`anIssuesSessionsCountForItsRepository` does.

Sessions on days long gone are lines written to the history as a Pomo
writes them, when each ended, its minutes, and its task's name and id:
`writeHistory(rig, "2026-03-09T10:00:00\t25\tLecture 3\n")`. With a window
open on the rig they are written behind its back, and its stats have them
once they are added up anew.

The smoke script has no clock to move. It writes a `timer.json` that runs
out in three seconds and starts `pomo resume &`, and where only the stats
matter it appends lines to `history.log`.

## The window

A `Window` is the real `Pomo` of `src/pomo.h`, made on a `Desktop` of the
rig's own, so a window test runs the parts, the links and the order the
app runs. A test reaches the parts by their names in the rig: `w.control`,
`w.alarm`, `w.quiet`, `w.github` and the rest.

A new timer has nothing under way, so `Window w;` opens on the task list:
press `T` for the timer, and ask `w.view()` which is up. The items of a
view that is not up keep their last place and size (not re-checked), so
measure only the view that is up. What Pomo finds as it opens is set up in
`before`:

```cpp
Window w([](Rig &rig) {
    finish(rig, "Lecture 3");
    rig.backend->setTask("Read chapter 4");
});
```

- `w.status()` is the line at the bottom. What was just done shows there
  for 2.5 real seconds and hides the notes meanwhile: compare it with
  `QCOMPARE` right after the key, and a note ("Alarm off", "Notifications
  silenced") with `QTRY_COMPARE`, which waits it out.
- The language is a file of the rig: `write(w.rig.dir.filePath("language"),
  "de\n")`, then `QTRY_COMPARE`. `fa` has no catalog and gives English
  from right to left with Persian digits. The theme is
  `theme/colors.toml` in the same directory.
- After `w.window->resize()` the layout is waited for with a `QTRY_`, as
  in `theButtonsStayInsideANarrowWindow`.
- A click is `QTest::mouseClick` at the middle of the item, mapped with
  `mapToScene`. A held key is the `hold` of `aHeldKeyActsOnce`.
- A command is `w.control.handle("task --done")`. One that waits for its
  answer over the socket, `Control::ask`, needs the window's event loop
  meanwhile and runs in `QtConcurrent::run`, as in
  `pomoTaskDoneClosesTheCurrentIssueAndAnswersWhenGitHubHas`.

## Typing a name

```cpp
QTest::keyClick(w.window, Qt::Key_A);            // or Qt::Key_E
QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
w.type("Read chapter 4");
QTest::keyClick(w.window, Qt::Key_Return);       // or Qt::Key_Escape
QVERIFY(!w.line());
```

The line takes keys only once it has the focus, so wait for it.
`w.type()` sends a key for each character, and `w.typed()` is what the
line holds. Text that arrives at once, as a paste does, is one `QKeyEvent`
with all of it (`aTypedNameIsTidiedAsPomoTaskTidiesIt`).

## The rows of the task list

`w.names()` is the names from the top down, `w.marks()` what marks each
row as an issue, `w.taken()` its sessions and time. `w.names("cursor")`
and `w.names("current")` are the rows where that part shows. One part of
one row is `item(w.rows().at(1), "name")`.

- The list has an order of its own: the current task, then the tasks with
  a finished focus session, the latest first, then the rest as they were
  added. `openTasks()` and `pomo tasks` give the same order. It is not the
  order of a test's `setTask()` calls.
- The list makes only the rows near what can be seen. In a long list
  `w.rows()` is not every task, and a row that is made may be scrolled
  out of the list: ask `visibleIn(row, list)`, as
  `aLongTaskListIsShownWithTheCursorInSight` does.
- The rows are made anew when the task list changes and when the layout
  turns around. Look them up again each time, with a lambda as in
  `theTaskListFollowsTheThemeTheLayoutAndTheLanguage`.

## The stats view

`G` shows it, and `w.view()` is then `"stats"`. It is one page,
`pageOf(w)`, that scrolls as a whole from the heading to the last row: the
three periods; the total, with the line under it and three figures beside
it; and three parts, each with a title and a line under it: the bars day
by day (`dayByDay`), the grid of the hours (`whenYouFocus`), and the rows
of what the focus went to, each with its spark (`whereItWent`). A wide
window has the charts on one side and the rows on the other. What reads
the page is at the top of `tests/stats_view_tests.cpp`, not in the rig.

What the page shows is the stats' to decide, and `stats_tests` asks them
through `Stats::summary` and `Summary::inSight`: the bars in sight and how
long each is, the average, the hours shown, how strong each is on each
day and which two are the busiest, each row's length and its spark, and
every number a line says. A test here checks what only a window shows:
the words in the language and the side they are read from, the smallest
window, the colours, the pointer and the cursor, and the pitches: four
pixels a bar in the chart, through
`allTimeShowsAsManyOfTheLatestSevensAsThereIsRoomFor`, which narrows the
window; a pixel a bar in a spark; two pixels between the hours of the
grid. Lengths are read back from pixels once for each drawing, in the
test named with its helper below, to show that the drawing draws the
lengths it is given; the line at the average is measured once, in
`aLineAcrossTheBarsStandsAtTheirAverageAndTodayIsNamedInFull`. A new rule
of what the page shows goes in the stats, and its test in `stats_tests`.

- The top: `part(w, name)` is a part of the page by its objectName, and
  `says(w, name)` what it says (`heading`, `total`, `comparison`,
  `empty`). `figure(w, name)` is a figure with the words under it, by
  `count`, `daily` or `run`, as in `"21 sessions"`. `titleOf(w, part)`
  and `takeaway(w, part)` are a part's title and the line under it.
  `periods(w)` is what the three periods say, `periods(w, "chosen")` the
  one that is marked, and `named(w)` the three items, to measure or to
  click.
- The chart: `days(w)` are its bars by day, from the first day to today
  whichever side the window is read from, and `item(day, "bar")` is a
  day's bar. `written(w, "above")` is the time over each bar and
  `written(w, "under")` its day of the week, empty where there is none,
  with a time of two lines read as one. `says(w, "since")` and
  `says(w, "until")` are the dates at the ends, `part(w, "axis")` the line
  the bars stand on, and `part(w, "average")` the line at their average.
  `heights(w)`, how tall each bar is in hundredths of the tallest, is read
  in `theLastSevenDaysShowABarForEachDayWithItsDayUnderItAndTheTallestsTimeAboveIt`.
- The grid: `weekdays(w)` are its rows from the top, `weekdayNames(w)` the
  days they are named for, and `hoursOf(weekday)` a row's hours from the
  earliest, whichever side the window is read from, each with the `clock`
  it begins at. `hourBars(w)` are the bars over the hours, from the
  earliest of the day, which begins at four. `focusIn(w)` is each row's
  hours in the accent, by their clocks. `focusIn(w, "strength")`, which
  adds how strong each is, and the heights of `hourBars(w)` are read in
  `theHoursOfEachDayOfTheWeekShowWhenTheFocusWas`.
- The rows: `rows(w)` is what each group's row says, as in
  `"acme/app · 1 h 15 min · 30%"`, `rows(w, "cursor")` the row the cursor
  is on, and `groups(w)` their items. With a row opened, `listed(w)` is
  every row from the top, a task's indented by two spaces, as in
  `"  Fix the crash on resume · 50 min · 20%"`; `listed(w, "cursor")` is
  the row the cursor is on, a task's too, `underTheCursor(w)` its item,
  and `everyRow(w)` the items, to measure or to click by their place.
  `says(row, part)` is what a part of a row says (`name`, `time`,
  `share`), and `texts(row)` all it says. A task's row has the objectName
  `groupTask`: `task` is the timer's line of the current task. Ask for a
  row's `bar`, `track` and `spark` with `item(row, ...)`: `part(w, "bar")`
  finds a day's. `sparkBars(row)` is how many bars a row's spark has, none
  where the spark is hidden. `sparks(w)`, how tall the bars of each row's
  spark are in pixels, is read in `eachRowHasASparkOfWhatItHadInEachBar`,
  and `filled(w)`, how much of its track each row's bar fills, in
  `theTasksStandApartUnderTheirGroupWithBarsOnTheGroupsScale`: both with a
  group opened, since the stats model hands a task's row a spark and a
  length of its own.
- `sections(w)` and `described(w)` read the shortcuts.

These tests run seven hours behind UTC, in `America/Phoenix`, which has no
daylight saving: ctest sets `TZ` for them beside the offscreen platform,
and for no other program. A day that slips by one then fails them on any
computer, in the bars' names and the dates at the ends. A day handed to
QML as midnight in UTC, as a `QDate` is, is the evening before west of
UTC, but the right day east of it, where the slip would pass.
`bin/test -R stats_view_tests` runs them in that zone, and so does this,
by hand, with a function's name after it for that one alone:

```sh
bin/build && TZ=America/Phoenix QT_QPA_PLATFORM=offscreen prlimit --core=1:1 build/stats_view_tests
```

- Only an issue's sessions make a repository's row, so a test of several
  rows switches GitHub on and waits for the issues before `finish()`, as
  above. The sessions of every local task are one row. Ten rows, more
  than the window has room for, is `assignTenIssues`.
- A history that is another in each period takes days that go by:
  `fortyDays` is one of local tasks alone, to hand to a `Window`, and
  `fortyDaysWithIssues` one with two repositories, for a window that has
  its issues already.
- In a language read from the right, `fa`, the periods start on the right
  and their keys turn around with them: `L` and the right arrow choose the
  period before there, `H` and the left arrow the next. Choose a period by
  a key in a language read from the left, unless the turn is what is
  tested.
- Every row is made, in view or further down the page, and made anew
  whenever the stats change: look a row up again after each change. A
  resize cuts the chart and the sparks anew, and leaves the rows as they
  are.
- The model of a `Window` is made after `before` runs, like every part
  but the timer, and starts from the history `before` left. It follows
  the timer from then on, a session that finishes and a day that turns,
  and the view asks for it anew each time it comes up. Days that go by
  with `rig.sleep()` reach it at once, since that ticks the timer. A clock
  set by hand (`w.rig.now = ...`) is a night with the lid closed over a
  timer that stands still, which no tick follows: it reaches the view with
  the next `G`, or by itself within a real second, when `Backend` next
  looks at the clock
  (`theStatsMoveOnByThemselvesAfterANightWithTheLidClosed`).
- One `Window` at a time. Two that are alive tie every key, as in
  [traps.md](traps.md): a second one goes in a block of its own, or the
  first is closed before it gets a key.
- The bars are made while the view is not up, and laid out again a moment
  after `G`, when the view gives the stats its room: wait for their
  number, and for what is written by them, with a `QTRY_`. All time has as
  many of its latest sevens as there is room for, four pixels each: a
  window narrowed has fewer bars, cut from the stats Pomo has, without
  reading the history again. `aHundredAndTwentySevensOfTwoRows` is a
  history longer than a window has room for, to hand to a `Window`.
- A row of each kind, each with tasks to open, is `assignThreeIssues`
  handed to the `Window` and `finishTenSessions(w.rig)` once its issues are
  in.
- The page is longer than the window. What a test points at or clicks
  lower down, it scrolls to first with `scrollTo(w, item)`, as the wheel
  would, and `visibleIn(item, pageOf(w))` says whether it can be seen. The
  cursor scrolls its row into view by itself.
- A task's row is lower than a group's. With rows of two heights the top
  of the page can be a pixel off `contentY` 0: ask `atYBeginning`.

## Stand-in programs

A stand-in is a shell script made with `script(path, body)` that notes its
arguments in a file of the rig's directory, which the test reads. `Bell`
and `Hush` are that for the alarm's player and for the shell. A `Window`'s
`Desktop` hands `true` to its `Alarm` and its `Quiet`, and a `Gh` to its
GitHub source, which is off until `pomo.conf` says otherwise and reads it
as it is made:

```cpp
Window w([](Rig &rig) {
    switchGitHubOn(rig);
    Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash")});
});
QTRY_COMPARE(w.names(), QStringList{"Fix the crash"});
QCOMPARE(w.marks(), QStringList{"acme/app#12"});
```

Afterwards the same stand-in is `w.gh`. `w.gh.assign()` changes what the
next search answers, `w.gh.said()` is every call, and `w.gh.told()` the
calls that close an issue or open it again. A `gh` that fails is the exit
code written to `w.gh.broken`, 4 for nobody signed in; one that is not
installed is `QFile::remove(w.gh.program)`; one that takes its time is the
file `w.gh.held`, or `searchHeld` and `tellingHeld` for one kind of call.

In the smoke script the stand-ins are in `$box/bin`, and each call is a
line of `$log`.

## Waiting on real things

The clock is fake, but programs, file watchers and the window's own timers
take real time.

- `QVERIFY(w.answered())` waits until what was asked of GitHub so far is
  in the task list. `hush.settle()` does the same for the shell.
- That `gh` was not run is shown by holding it in `before` and checking
  `!w.github.refreshing()` and `w.gh.said()`: a call would still be
  waiting (`leftOutOfPomoConfTheGitHubSourceIsOffAndGhIsNeverRun`).
- "Closing on GitHub: ..." is on the bottom line only while the call is
  under way. Hold the call, compare, then `QFile::remove()` the file and
  `QTRY_` what follows.
- A `gh` that never answers is given up on after `GitHub::Patience`, half
  a minute. A test sets `w.github.setPatience(100)` first.
- For five minutes after a done mark on an issue is made or taken back,
  `TaskList::SearchLag`, a search that says otherwise is not believed. A
  test of what GitHub says later passes them with `w.rig.pass(5 *
  60000)`. The smoke script cannot, and orders its steps around them.
- Two programs started in one breath write in either order. Wait for the
  first before causing the second, as `hooksHearWhatTheTimerDoes` does.

## The bar widget

`BarModel` reaches `Model.js` through the functions its QML string names,
so a new function of `Model.js` needs a line there. What the bar makes of
Pomo's state is tested on a state file that a real `Control` wrote, handed
to `model.parse()`, as in `theBarReadsTheStatePomoPublishes`.

## Seeing the window and the card

Both scripts draw offscreen. Neither needs a display or a shell, and neither
reaches the Pomo that is open.

### The window: `bin/look`

`bin/look out.png` builds Pomo and saves a picture of its window; `bin/look`
alone lists the options. `-k "T Space"` presses keys first, `-s 360x480` sets
the size, `-t nord -l de` picks one of Omarchy's themes and languages, and
`-f folder` opens Pomo on files a Pomo saved: `pomo.conf`, `timer.json`,
`tasks.json`, `history.log`. The look works on a copy of them.

- **A look presses the keys of the window's shortcuts, and no others.** A key
  is pressed by firing the enabled `Shortcut` that has it, as its `sequence`
  or among its `sequences` (look mode, at the end of `src/main.cpp`). It is
  named as Qt names it: `Down`, `Return`, `?`, `Ctrl+Z`. Text typed into a
  line is out of its reach, and so is a click. A key that no enabled
  shortcut has does nothing, and the picture is saved all the same.
- **A look runs no `gh` and no hooks**, and `true` stands in for the alarm and
  for quiet focus, so nothing from GitHub is in the picture.
- **The stats view is `-k G`, and its days are the real ones.** `-k "G L"`
  is its last thirty days and `-k "G L L"` all time, and `J` after those
  moves the cursor. With `-l fa`, which is read from the right, they are
  `-k "G H"` and `-k "G H H"`. A look has the computer's clock, so a period
  counts the lines of `history.log` in `-f folder` that are of its days, up
  to today: write them with `date -d '2 days ago' +%Y-%m-%dT10:00:00`, then
  a tab, the minutes, the task's name and its id. A line whose id is an
  issue's, `acme/app#12`, makes a repository's row with no `tasks.json` and
  no GitHub. `-k "G Return"` opens the first row into its tasks, and
  `-k "G J Return"` the second.
- **A state the keys can't reach is drawn from a test.** Write a throwaway
  `tests/zz_look_tests.cpp` (CMake picks it up by its name) that brings a
  `Window` rig to the state with `QTest::keyClick`, waits with `QTest::qWait`,
  and ends on `QVERIFY(w.window->grabWindow().save(path))`. Run it as
  `bin/build && QT_QPA_PLATFORM=offscreen build/zz_look_tests`, and delete the
  file after.
- **Two lines on stderr are Qt's own** and mean nothing: "QFSFileEngine::open:
  No file name specified" and one from `qtengine.configwatcher`. Anything else
  there is about the window.

### The card: `bin/look-card`

`bin/look-card out` saves a picture of `widget/Card.qml` in each state the card
has: running, paused, waiting, a long task name, the cursor on a row, trouble,
and a Pomo from before the card. `-l ru` draws them in one of the widget's
languages. `bin/look-card out state.json` draws the card for a state a Pomo
published, such as `$XDG_RUNTIME_DIR/pomo/state.json` of the one that is open.

- **The shell in the picture is a stand-in.** `tests/card/qs/` holds small
  stand-ins for `qs.Commons` and `qs.Ui`, with the shell's default sizes and a
  fixed set of colors. A picture shows what the card says, what it leaves out,
  and whether a text fits. How the shell's own buttons and switches look, and
  what a theme does to them, takes the real shell, and starting one is the
  user's call: a shell that falls over is announced on their screen.
- **The widget in the picture is a stand-in too.** `BarWidget.qml` needs the
  shell to load, so `tests/card/look.qml` repeats what it makes of the state
  (`phaseName`, `glyph`, `clock`, `waiting`). Change one and change the other.
- **A new import or component in `Card.qml` needs its stand-in**, or the rig
  fails with the QML error on stderr. Add it to `tests/card/qs/` and its
  `qmldir`.
- **The rig presses no keys.** The card's keys are covered where they are
  decided, in `Model.keyName` (`theCardFindsItsKeysOnAnyLayout` in
  `tests/widget_tests.cpp`).
