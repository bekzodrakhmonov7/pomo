# Pomo

A Pomodoro focus timer for Omarchy. Work in focus sessions, take a short
break after each one and a long break after every fourth, with a desktop
notification and an alarm each time a phase ends. While you focus, other
notifications are silenced. The next phase waits for you to press Space, so a
break never starts while you're away.

```sh
git clone https://github.com/bekzodrakhmonov7/pomo-omarchy && pomo-omarchy/bin/install
```

![Pomo in a focus session](screenshots/focus.png)

| A break | Shortcuts (`?`) |
| --- | --- |
| ![A short break running](screenshots/break.png) | ![The keyboard shortcuts overlay](screenshots/shortcuts.png) |

Pomo follows the Omarchy theme live, light or dark: its background, text,
and accent come from the theme's own colors, and its corners match the
window rounding. It follows the Omarchy language too.

![Pomo in Tokyo Night, Ristretto, Gruvbox, Nord, Rose Pine, Everforest, Kanagawa, and Flexoki Light](screenshots/themes.png)

Phase lengths start at 25, 5, and 15 minutes; change the current one with
`+` and `-`, and Pomo remembers it in `~/.config/pomo/pomo.conf`.

Closing Pomo loses nothing. Close the window (`Q`) while a phase runs and
Pomo keeps going in the background, still in the bar, and notifies you when
the phase ends; open Pomo again to bring the window back. `Ctrl+Q`, or
`pomo quit`, quits Pomo even while a phase runs. The timer and your finished
sessions are also saved to `~/.local/state/pomo/timer.json`, so even after a
crash or a reboot Pomo picks up where it was, counting any phase that ran out
in the meantime.

The session count is for the day: the first look at the timer after 4 in the
morning finds session 1 again, unless a phase is running through the turn.
`Shift+R` starts the count over by hand.

Sleep isn't focus. When the computer sleeps for a minute or more in a focus
phase, Pomo pauses the phase where it was when the lid closed. A break keeps
counting through a sleep.

## When a phase ends

Pomo rings, and shows a notification that stays until you answer it, with a
button that starts the next phase. Until then the timer in the bar lights up
and counts how long the phase has waited, and the alarm rings again every few
minutes, three times at most. Touching the timer, from anywhere, quiets all
of it.

## Quiet focus

While a focus phase runs, Pomo turns on Omarchy's Do Not Disturb, so nothing
pops up until you pause or the phase ends; the bar shows it like any other Do
Not Disturb. Pomo lifts it before it tells you the phase is over, and when it
quits. It only lifts what it turned on: notifications you silenced yourself
stay silenced. `D` switches this off and on, and Pomo remembers.

## The alarm

When a phase runs out, Pomo rings an alarm clock, so you hear it even when
a fullscreen window keeps the notification off the screen. It stops as soon
as you touch the timer. `M` mutes it, and Pomo remembers. A phase that ran
out while the computer was asleep doesn't ring when it wakes.

The sound is `alarm-clock-elapsed` from the desktop's sound theme; another
file, its volume, and how often it rings again are set in `pomo.conf`, below.
With the alarm muted, the end of a phase shows on the screen instead.

## pomo.conf

`~/.config/pomo/pomo.conf` holds the settings. Every key is optional; this is
all of them, with what they are when left out:

```ini
[minutes]
focus=25
short_break=5
long_break=15

[cycle]
# Focus sessions before the long break, 1 to 12.
sessions=4

[alarm]
enabled=true
# A sound file to ring instead of the desktop's alarm clock,
sound=~/Music/gong.oga
# and another for the end of a break, when that should sound different.
sound_break=~/Music/bell.oga
# Percent of full volume.
volume=100
# Minutes between rings while a finished phase waits; 0 rings once.
repeat=3

[quiet]
enabled=true

[github]
# The open issues assigned to you on GitHub, as tasks in the task list.
# Marking one done closes it on GitHub.
enabled=false
```

Lengths are whole minutes; anything else is ignored. Pomo writes this file
itself when you press `+`, `-`, `M` or `D`, and writing it drops comments, so
keep notes somewhere else. Lengths are read when Pomo starts, and so is
whether the GitHub source is on, which Pomo never changes itself; the alarm's
sound, volume and repeat are read each time it rings.

## In the bar

```sh
pomo widget install
```

puts the running timer in the Omarchy bar, beside the clock.

![The timer in the Omarchy bar](screenshots/bar.png)

It shows the time left with an hourglass during focus and a cup during
breaks, dimmed while paused, lit up while a finished phase waits for you, and
hides when Pomo is closed. Click it for a
card with the timer and its controls, like the bar's Wi-Fi and Bluetooth
panels:

![The card that opens from the timer in the bar](screenshots/card.png)

Under the time, the card shows the name of the current task when there is
one, so you can see what the timer is running for without opening the
window; a name too long for its line is cut short. The timer in the bar
itself shows no task, and stays as small as it is.

The card has the window's three buttons and a switch each for quiet focus
and the alarm, and it takes the window's keys: Space, `S`, `R`, `+` and
`-`, `Ctrl+Z`, `M`, and `D`, with `O` to bring Pomo's window forward. The arrow keys
move between its controls, and Escape closes it. On the timer itself, right
click starts or pauses and middle click skips, without opening the card.

To open the card from the keyboard, bind a key to
`omarchy-shell shell toggle pomo.timer`; with Pomo closed, the same key
opens Pomo. After upgrading Pomo, run `pomo widget install` again, then
`omarchy restart shell`; the card says so when it is older or newer than the
Pomo it talks to. `pomo widget remove` takes the timer off the bar.

## Commands

For scripts and keybindings:

| Command | What it does |
| --- | --- |
| `pomo` | Open the window |
| `pomo toggle` | Start or pause |
| `pomo start`, `pomo pause` | Start, or pause; sent twice, it lands once |
| `pomo skip`, `pomo reset` | Skip to the next phase, restart this one |
| `pomo new` | Start the session count over |
| `pomo longer`, `pomo shorter` | A minute more or less |
| `pomo undo`, `pomo redo` | Take back a skip, a restart, a new length, or a task's done mark, removal or rename, or put it back |
| `pomo alarm on\|off`, `pomo quiet on\|off` | The alarm and quiet focus |
| `pomo status [--json]` | What the timer is doing |
| `pomo stats` | Focus sessions finished today, this week, and ever |
| `pomo stats --by-task` | The sessions and the time each task took |
| `pomo stats --by-repository` | The same for each repository, for the local tasks together, and for no task |
| `pomo task [<name>]` | The current task: prints it, or picks the task of that name, adding it when it's new; `--clear` clears it |
| `pomo task --done` | Mark the current task done, which closes an issue on GitHub; its exit code says how that went |
| `pomo tasks` | The open tasks, one a line; an issue's ends with its repository and number |
| `pomo resume` | Carry on in the background if a phase was running |
| `pomo quit` | Quit Pomo, even while a phase runs |

`toggle` and `start` work with Pomo closed too: they open it out of sight,
in the bar only, so one key starts a focus session from anywhere. In
`~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + CTRL + P", "Pomo: start or pause", "pomo toggle")
```

To have a phase that was running when you logged out carry on at the next
login, add to `~/.config/hypr/autostart.lua`:

```lua
o.launch_on_start("pomo resume")
```

`pomo status` prints one line, such as `focus running 24:10 session 2/4`,
with the task after it when there is one, and exits 0 when the timer runs, 1 when it is paused, and 3 when Pomo isn't
open. `--json` prints the state below instead.

`pomo task --done` exits 0 when the task is marked done, 1 when there is no
current task, 3 when Pomo isn't open, and 4 when the task is an issue that
couldn't be closed on GitHub, which leaves it open. For an issue it waits
until GitHub has answered. If Pomo hasn't answered after thirty-five
seconds it exits 2, and the mark may still be made.

While it's open, Pomo keeps its state in `$XDG_RUNTIME_DIR/pomo/state.json`
for anything that wants to show it:

| Field | Meaning |
| --- | --- |
| `phase` | `focus`, `short_break` or `long_break` |
| `running` | Whether the timer is counting |
| `remaining`, `total` | Seconds left when the file was written, and the phase's length |
| `endsAt` | When a running phase ends, in milliseconds since 1970; 0 when paused |
| `waitingSince` | When the phase before this one ran out, if nobody has touched the timer since; else 0 |
| `completed` | Focus sessions finished today |
| `task` | The current task's name; empty when there is none |
| `cyclePosition`, `cycleLength` | Session 2 of 4 |
| `alarm`, `quiet` | Whether each is switched on |
| `silenced` | Whether Pomo is holding Do Not Disturb right now |
| `trouble` | What went wrong, as the window shows it; empty when nothing did |
| `version`, `pid` | The Pomo that wrote the file |
| `outdated` | True when Pomo was upgraded while this one kept running |

The file is rewritten when something changes, not every second: count down
to `endsAt` yourself.

## Hooks

Pomo runs your Omarchy hook when a phase starts, pauses or ends. Put a
script at `~/.config/omarchy/hooks/pomo`, or several in
`~/.config/omarchy/hooks/pomo.d/`; it gets the event (`start`, `pause` or
`end`) and the phase (`focus`, `short_break` or `long_break`), and after
them the task, when the sessions have one:

```sh
#!/bin/bash
# Music while focusing, silence on breaks.
case "$1 $2" in
  "start focus") playerctl play ;;
  "end focus")   playerctl pause ;;
esac
```

## History

Every finished focus session adds a line to
`~/.local/state/pomo/history.log`: when it ended and how many minutes it
was, and when it was for a task, the task's name and then its id.
`pomo stats` counts them, and `G` in the window shows what they add up to:
those of the last seven days, of the last thirty, or all of them.

## Tasks

Pomo keeps a task list: what there is to do, a name for each task. One of
them can be the current task, the one your focus sessions are added to.

```sh
pomo task Lecture 3: Multiplication and inverses
```

makes the open task of that name the current task, and adds it to the task
list first when there is none: naming the same task twice makes one task. A
name is kept to one line of at most 120 characters. The window shows the
current task under the phase, and every session finished from then on is
written down with it, until another task is picked or `pomo task --clear`
leaves none. The current task is remembered when Pomo is closed and when a
new day begins. Pomo has to be open to be told; `pomo task` alone prints the
current task, and exits 1 when there is none.

The window has a view for the task list beside the timer's, and `T` goes
from one to the other. Opened with nothing under way, a focus phase that
hasn't begun, Pomo shows the task list first; with a phase running, paused
partway or waiting to be started, it shows the timer. The task list has a
row for each open task, with the current task marked. A cursor starts on the
current task, or on the first row when there is none; `↑` and `↓`, or `K`
and `J`, move it. Enter, or a click on a row, makes that task the current
task and shows the timer, which stays as it was: time only runs after Space.
`Esc` leaves the task list for the timer too, and like `T` it changes
nothing. `N`, in any view, clears the current task as `pomo task --clear`
does: the task stays in the task list, and the sessions finished from then
on are added to no task.

A row also says what its task has taken: its finished focus sessions and the
time they add up to, as in `6 sessions · 2 h 30 min`, and nothing for a task
that has none yet. They are the numbers `pomo stats --by-task` prints, read
from the history, and they change the moment a session finishes. In a narrow
window the count stands without its word, `6 · 2 h 30 min`, which leaves the
name more of the row.

The task list orders itself, so that what you are working on is at the top.
The current task comes first; then the tasks with a finished session, the
one you worked on last first; then the tasks you haven't started, in the
order they were added, the newest last. The order is worked out from the
history each time and kept nowhere, and there is no moving a row by hand.
When it changes while you look at the list, as it does when `N` clears the
current task, the cursor stays on the task it was on.

`X` marks a task done: the task under the cursor in the task list, the
current task in the timer's view. A done task leaves the task list at once
and keeps its sessions in `pomo stats --by-task`. Only you mark a task done;
no number of finished sessions does. A task marked done while a focus phase
is running or paused partway stays the current task until that phase is
over, whether it runs out or is skipped or restarted, so a session that
finishes is still added to it; after that there is no current task. Marked
done at any other time, it stops being the current task at once.

`A` in the task list adds a task without leaving the window. It opens a line
under the list; type a name and press Enter, and the task is in the task
list, in the last row, with the cursor on it for Enter to pick. `Esc` gives
the name up, and an empty one adds nothing. While the line is open every key is the name's:
`Q` doesn't close the window, `T` doesn't show the timer, and `Ctrl+Z` takes
back what was typed. Only `Ctrl+Q` still quits. The name is tidied as
`pomo task` tidies it, and a name that an open task already has takes the
cursor to that task instead of making a second one.

`E` renames the task under the cursor: it opens the same line with the
task's name in it, to be put right there, and Enter gives the task that
name. The task stays the one it was. Its sessions stay with it, and
`pomo stats --by-task` shows them in one line, under the new name; if it was
the current task, it still is. A name that another open task has is not
given a second time: the cursor goes to that task, and nothing is renamed.

`Delete` takes the task under the cursor off the task list without marking
it done, for something that won't be done after all. Its sessions stay in
`pomo stats --by-task`, under its name. A removed task that is the current
task is treated as a done one is: it stays the current task until a focus
phase that is running or paused partway is over, and stops being it at once
when there is none.

`pomo task --done` marks the current task done from a terminal, as `X` does
in the timer's view, and `pomo undo` takes the mark back. It needs Pomo
open, and exits 1 when there is no current task.

`Ctrl+Z`, in any view, takes the mark back: the task is open again, back
in the task list, and the current task again if it was and no other has been
picked since. It brings a removed task back the same way, and takes a rename
back as well: the task has the name it had. It takes back one thing at a
time, the most recent first, whether that was the timer's, a skip, a restart
or a new length, or the task list's, a done mark, a removal or a rename;
`Ctrl+Shift+Z` puts it back. A phase that ends by itself settles what was
done to the timer before it, and leaves what was done to the task list to be
taken back. Neither key makes a second open task of a name: if you have
added a task under the name meanwhile, the one that would come back, or be
renamed, stays as it is, the bottom line says which task has the name, and
the next `Ctrl+Z` is for whatever was done before.

The task list can hold the issues assigned to you on GitHub as well. That
is the GitHub source, and it is off until `pomo.conf` switches it on:

```ini
[github]
enabled=true
```

Switched on, Pomo asks GitHub each time the task list is shown for the open
issues assigned to you, in any repository, and each one joins the task list
as a task with the issue's title for its name. The window doesn't wait for
the answer. Pomo keeps the last one, so the list is there at once with the
issues from last time, also when Pomo is opened again, and is brought up to
date when GitHub has answered. `F5` in the task list asks again there and
then, for an issue you assigned to yourself a moment ago. GitHub is asked
once at a time: `F5` while an answer is still on its way starts no second
search. And it is asked nothing while the window is closed: a timer that
runs in the background stays off the network.

Pomo asks through [`gh`](https://cli.github.com), GitHub's own command, as
whoever is signed in to it with `gh auth login`, and keeps no token of its
own. With the setting left out, Pomo never runs `gh`.

A refresh that fails gets in nobody's way. The task list keeps the issues of
the last answer, local tasks and the timer work as ever, and a line at the
bottom of the window says what is wrong: `gh` is not installed, `gh` is not
signed in, or GitHub didn't answer, which is what a computer with no network
gets. The line goes once a refresh works.

Issues and local tasks, the ones made in Pomo itself, are one list, in the
one order. An issue's row says where it is from under its name, its
repository and number, as in `acme/app#12`. Enter picks an issue like any
task: it is the current task, its finished sessions are added to it, and
they show in its row and in `pomo stats --by-task`. In the history an
issue's id is that same `acme/app#12`.

The task list follows GitHub: each answer is the whole of your issues, and
replaces the ones the list had. An issue that is no longer in it, closed on
GitHub or assigned to someone else, leaves the task list and keeps its
sessions in `pomo stats --by-task`. As the current task it is treated as a
done one is: it stays the current task until a focus phase that is running
or paused partway is over, and stops being it at once when there is none.
One that is opened again, or assigned to you again, is back with the next
answer as the task it was, with the sessions it had. An issue given another
title on GitHub shows the new title and keeps its sessions as well.

Marking an issue done closes it on GitHub. `X` on an issue, in the task list
or in the timer's view when it is the current task, has `gh` close the
issue, and the bottom line says that it is being closed; the window doesn't
wait for it. Once GitHub has closed it, the task is done like any other: it
leaves the task list, keeps its sessions in the stats, and stays the current
task until a focus phase that is under way is over. `Ctrl+Z` opens the issue
again on GitHub and, with that, puts the task back, the current task again
if it was; `Ctrl+Shift+Z` closes it once more.

If the issue can't be closed or opened again, because `gh` isn't installed,
isn't signed in or can't reach GitHub, the task stays as it was and the
bottom line says so: an issue that couldn't be closed is still open in Pomo,
and one that couldn't be opened again is still done, with the mark still
there for `Ctrl+Z` to take back. The timer never waits for GitHub: while
GitHub is being told, `Ctrl+Z` and `Ctrl+Shift+Z` go on taking back and
putting back what was done to the timer and to local tasks. Only the issue's
own mark waits for the answer: pressed for it again meanwhile, `Ctrl+Z` tells
GitHub nothing more, and the bottom line says what is under way.

GitHub's search runs a little behind GitHub: it can go on naming an issue for
a while after the issue was closed, and leave one out for a while after it
was opened again. So for five minutes after Pomo closed an issue or opened it
again, an answer that says otherwise changes nothing, and neither does one
that was on its way while GitHub was being told. After that an answer is
taken at its word. If it still names an issue you marked done, the issue is
open on GitHub, opened again there: it is back in the task list as the task
it was, with its sessions, and its mark is no longer `Ctrl+Z`'s to take back.
Nor does `Ctrl+Shift+Z` close an issue that has left the task list since its
mark was taken back.

`pomo task --done` closes an issue that is the current task the same way.
It waits for GitHub's answer, and exits 4 when the issue couldn't be
closed. `pomo undo` opens it again, and doesn't wait.

Nothing else about an issue is changed from Pomo. `E` and `Delete` on an
issue change nothing, and the bottom line says that issues are changed on
GitHub. `A` and `pomo task <name>` only ever add local tasks. A name that
is the title of an issue in the task list adds nothing: `A` takes the cursor
to the issue, and `pomo task` picks it.

With the source switched off again, the task list holds local tasks only,
and `pomo tasks` prints no issue. The issues of the last answer are set
aside, not forgotten: they keep their sessions in `pomo stats --by-task`,
one that was the current task is let go the way one that left GitHub is, and
they are all back as the tasks they were when the source is switched on
again. No issue is closed meanwhile: `X` on one that its focus phase still
keeps as the current task gets the line that issues are changed on GitHub,
and `pomo task --done` exits 4.

`pomo tasks` prints the open tasks, one a line, in the order the window has
them: the current task first. An issue's line goes on after its name with a
tab and its repository and number, `acme/app#12`; a local task's is its name
and nothing more. It reads what Pomo saved, so it works with Pomo closed,
and runs no `gh`. The list is kept in
`~/.local/state/pomo/tasks.json`, beside the history; it is not meant for
editing by hand, and has nothing of the order in it.

`pomo stats --by-task` adds the sessions up:

```
   6 sessions    2 h 30 min  Lecture 3: Multiplication and inverses
   2 sessions    0 h 50 min  (no task)
```

A session is counted for its task by the task's id, not by the spelling of
its name, and each task comes under the name it has now. Sessions written
down before Pomo kept a task list have a name and no id. They are counted
for the task you added under that name, the first of them if you gave the
name to more than one, and stay with it when you rename it: its row in the
task list has them too. A name you never added as a task is counted under
the name alone.

`pomo stats --by-repository` adds the same sessions up by repository: a line
for each repository whose issues you focused on, one for the local tasks
together and one for the sessions of no task, the most time first:

```
   9 sessions    3 h 45 min  acme/app
   6 sessions    2 h 30 min  (local tasks)
   2 sessions    0 h 50 min  (no task)
```

It counts all time, and its lines add up to the "All time" of `pomo stats`.
A task is counted where it belongs whatever has become of it. A local task
that is done or removed is still among the local tasks, and an issue stays
with its repository when it is done, when it has left the task list because
GitHub no longer gives it, and while the source is switched off. Sessions
written down before Pomo kept a task list, with a name and no id, are
counted among the local tasks. Like the other stats it reads what Pomo
saved, so it works with Pomo closed, and it runs no `gh`.

## Stats

`G` shows the stats, a third view of the window: what the focus sessions you
finished add up to, for one period at a time. The three periods are named at
the top, with the chosen one marked: 7 days, 30 days and all time. `L` or
`→` chooses the next one and `H` or `←` the one before, and a click on a
period chooses that one. The stats are of the last 7 days each time they are
shown: the choice is not kept.

![The stats of the last 7 days, with a repository opened into its tasks](screenshots/stats.png)

The last 7 days are today and the six days before it, and the last 30 days
today and the twenty-nine before it. A day turns at 4 in the morning, as it
does for the session count, and a session counts for the day it ended on.
All time is every session in the history.

Under the periods is the total of the chosen one, the time its sessions add
up to. For 7 days and for all time it is the "Last 7 days" and the "All
time" of `pomo stats`. The line under it holds the total against as many
days before, with an arrow up or down, as in
`1 h 40 min more than the 7 days before` or
`25 min less than the 30 days before`, and
`As much as the 7 days before` where the two are the same. Where neither has
a session there is no line. All time has nothing before it, and its line
says when the history begins, the day of your first session:
`Since Friday, Aug 14`.

Three figures go with the total: the sessions of the period, the time a day
it has on average, and the days in a row you have focused on. The average is
the period's time over its days, and for all time over the days from your
first session to today. The days in a row run up to today, or up to
yesterday while today has no session yet, and are counted in the whole
history, whatever the period; for all time the figure is the longest run
there has been.

Under them the page has three parts, each under a title of its own and with
a line that says what it shows of the period. With no session in the period
the lines are left out, and the charts stand empty.

"Day by day" has bars of how much you focused from day to day, in the
theme's accent: one for each day of the period, as tall as the time of that
day's sessions, with today's the last. Its line says on how many of the days
you focused, as in `Focus on 6 of the 7 days`. The tallest bar has its time
over it, the latest of them where more are as tall, and a line across the
bars stands at their average, marked `avg`. For 7 days each bar has its day
of the week under it, today's in bold. For 30 days there are too many for
that, and only the dates at both ends are written. A day with no session is
an empty place among the bars.

All time has "Week by week" in its place, with a bar for every seven days,
counted back from today, so the bars don't grow by one each day: from the
seven your earliest session is in to the seven that end today, which is the
total of the last 7 days. Its line counts those weeks, as in
`Focus in 15 of the 17 weeks` or `Focus in each of the 17 weeks`. It is
written as the 30 days are, and where it has more sevens than the window has
room for, its bars are the latest that fit, and the first date says where
they begin. In a new Pomo its dates are those of the seven days that end
today.

With the pointer on a bar, the line says what that bar's days had, as in
`Wednesday, Dec 9 · 2 h 30 min · 6 sessions`, or for all time
`The 7 days from Aug 14 · 9 h 10 min · 22 sessions`, and the other bars
step back.

"When you focus" shows when in the day the focus was: a row for each day of
the week, in the order the language's week has them, from Monday in
English, with a cell for each hour, the stronger the more you focused in
that hour on that day. Each minute of a session counts for the hour it was
in. The hours from 7 in the morning to 11 at night are always there, and
earlier and later ones where you focused in them; those after midnight, up
to 4, are the evening's, at the end of the row of the day before. Over the
rows a bar for each hour has its time on all the days, and the two
neighbouring hours with the most are marked. The line names them, with their
share of the period's focus:
`Busiest from 9:00 AM to 11:00 AM, with 55% of the focus`. With the pointer
on an hour it says what that hour had, as in
`Wednesday, 10:00 AM to 11:00 AM · 50 min`, and for 30 days and all time,
where a row holds every Wednesday of the period,
`Wednesdays, 10:00 AM to 11:00 AM · 50 min`.

"Where it went" has what the focus went to: a row for each repository whose
issues you focused on in the period, one for the local tasks together and
one for the sessions of no task, the most time first. Its line names the
task that took the most time, whatever its row, as in
`Top task: Fix the crash on resume, 2 h 5 min`, and is left out where no
session had a task. A row has its name, a spark, its time and its share of
the total, and a bar under the name. The spark has a little bar for each bar
of the chart above, the latest of them where it has no room for all, so it
shows when the row had your focus; the sparks are all measured alike, and a
window too narrow for them leaves them out. The longest row's bar fills its
track, and the others are as much shorter as they took less. A share is a
whole percent, each rounded by itself, so they need not add up to a hundred.
A task is counted where `pomo stats --by-repository` counts it, whatever has
become of it, and a row is there only when it has a session in the period.
For all time the rows are the lines of that command.

`↑` and `↓`, or `K` and `J`, move a cursor over the rows, and no row lumps
together the ones that took little. The page scrolls as a whole, under the
wheel and with the cursor, which it keeps in sight; `↑` on the first row
goes back to the top. When the period changes, the cursor stays on the row
it was on if the new period has that row, and goes to the first row if not.
With no session finished in the chosen period, as in a new Pomo, one line
says so in place of the rows, and names the period.

`Enter` opens the row under the cursor into its tasks, and `Enter` again
closes it; a click on a row does the same, and puts the cursor there. A row
that opens has a chevron by its name, which turns down to the tasks while
the row is open; the row of no task has no tasks to open, and no chevron.
The tasks stand under their row, their names further in, the most time
first, each with its name, a spark, a bar, its time and its share. Their
bars are measured against the longest row and their shares against the
period's total, as the rows' are, so a task of one repository can be held
against a task of another. A task goes by the name it has now, so a renamed
task or an issue whose title changed is one row, and a task that is done,
removed or gone is there with its sessions; one the task list no longer
knows keeps the name its last session was written with. More than one row
can be open, and the cursor moves over the tasks as it does over the rows.
Open rows stay open when the period changes, a session that finishes is
among its row's tasks at once, and every row is closed again each time the
stats are shown.

The page grows with the window, up to a width a line can still be read
across, and a wide window has it in two columns: the total and the charts on
one side, the figures and the rows on the other. In a language read from the
right the page runs from the right, its bars and hours too.

`G` works from the task list and from the timer, and `G` again, or `Esc`,
goes back to the view the stats were shown from. `T` leaves them as well, and
does what it would have done there: over the timer it shows the task list.
Pomo never opens on the stats. While they are up the keys of the timer and of
the task list do nothing, so a look at the stats changes neither; the keys
that work in every view still do.

The stats keep up. A session that finishes while they are up is in the
total, in the figures, in today's bar, in its hours and in its row at once,
and when a new day begins they move on by themselves.

## Shortcuts

The window shows the task list, the timer or the stats, and each has keys of
its own, which do nothing while another view is up.

In the task list:

| Key | Action |
| --- | --- |
| ↑ ↓ / K J | Move the cursor |
| Enter | Pick the task and show the timer |
| Esc | Show the timer |
| X | Mark the task done |
| A | Add a task |
| E | Rename the task |
| Delete | Remove the task |
| F5 | Refresh the issues |

In the timer's view:

| Key | Action |
| --- | --- |
| Space | Start or pause |
| S | Skip to the next phase |
| R | Restart this phase |
| Shift+R | Start the session count over |
| + / ↑ | One minute longer |
| - / ↓ | One minute shorter |
| X | Mark the current task done |

In the stats:

| Key | Action |
| --- | --- |
| ← → / H L | Change the period |
| ↑ ↓ / K J | Move the cursor |
| Enter | Open or close the row |
| Esc | Go back |

In every view:

| Key | Action |
| --- | --- |
| T | Show the tasks or the timer |
| G | Show or hide the stats |
| N | Clear the current task |
| Ctrl+Z | Undo a skip, restart, length change, or a task's done mark, removal or rename |
| Ctrl+Shift+Z | Redo |
| M | Mute or unmute the alarm |
| D | Silence or allow notifications in focus |
| ? / F1 | Show or hide shortcuts |
| Q | Close the window; a running timer keeps going |
| Ctrl+Q | Quit |

`?` lists them in the window, the keys of the view that is up first. Where
the window is too small to show them all at once, `↑` and `↓` scroll the
list.

## Build

```sh
bin/build      # build/pomo
bin/test       # the unit tests and an end-to-end run of the built app, offscreen
bin/look       # a picture of the window, drawn offscreen: bin/look out.png
bin/look-card  # pictures of the bar's card, drawn offscreen: bin/look-card out
bin/install    # makepkg -fsi, so Pomo shows up in the app launcher
```

Needs `cmake`, a C++ compiler, and Qt 6 (base, declarative, svg, wayland),
plus `notify-send` for notifications, and `pw-play` and the freedesktop sound
theme for the alarm; all ship with Omarchy. `bin/install` builds what is
committed, as the package `pomo-omarchy`; the name keeps it apart from the
unrelated `pomo` in the AUR, which it replaces.

Pushes to `master` are tested by `.github/workflows/test.yml` on a
self-hosted GitHub Actions runner labelled `pomo`: a machine with Omarchy's
Qt, registered under the repository's Settings, Actions, Runners.

To remove Pomo: `pomo widget remove`, then `sudo pacman -R pomo-omarchy`.
Your settings stay in `~/.config/pomo`, and the timer and history in
`~/.local/state/pomo`.

## License

MIT
