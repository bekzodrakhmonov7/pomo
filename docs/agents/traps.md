# Traps

What costs an agent time or does damage in this repo, the most expensive
first. Each says what happens, how it shows, and what to do. The recipes
for writing a test are in [test-rigs.md](test-rigs.md).

## A built Pomo run from the desktop is the user's Pomo

A command (`build/pomo toggle`, `skip`, `task`, `quit`) goes to whichever
Pomo listens at `$XDG_RUNTIME_DIR/pomo/control`, and on a desktop that is
the one its user has open: their timer starts, their task changes, their
Pomo quits. With none open, `toggle` and `start` leave a detached Pomo
running on the real files, which switches the real Do Not Disturb, rings
the real alarm and asks the real `gh`. Plain `build/pomo` raises the
user's window, or opens one on their screen. The terminal shows nothing
wrong: the command prints nothing and exits 0.

Run a built Pomo only in a sandbox. For a picture of the window `bin/look`
is one already. For anything else take all of it from the top of
`tests/smoke.sh`:

- A throwaway `HOME`. `pomo.conf`, the theme, the language, the hooks and
  the widget's folder are found from `HOME`, whatever `XDG_CONFIG_HOME`
  says.
- `XDG_STATE_HOME` as well. An Omarchy session exports it, and the timer,
  the task list and the history are found from it before `HOME`.
- An `XDG_RUNTIME_DIR` that is a real directory of mode 700 with a short
  path. Qt turns down a link or another mode and uses a directory of its
  own (not re-checked), and a long path breaks the socket, as below.
- `QT_QPA_PLATFORM=offscreen`, the desktop's variables unset, and a
  stand-in for every program first on the `PATH`.
- `QT_FORCE_STDERR_LOGGING=1`, or a QML mistake says nothing: Qt's words
  go to the journal, and a `Main.qml` that does not load is only an exit
  code of 1 (not re-checked).

End with `pomo quit` in the same environment, and kill what is left by
process id, never by name. Keep the program's name `pomo`: `pomo status`
and `pomo task --done` believe the state file only when the process that
wrote it is called that (`Control::liveState`).

`bin/install` installs a package, and `pomo widget install` writes into
the shell's plugins and enables one. Run neither unless asked.

## An empty program path means the real program

`GitHub`, `Quiet`, `Alarm` and `Hooks` each take the path of the program
they run, and an empty path means the one on the `PATH`. On the desktop
that is the real one: `gh` signed in as its user, `omarchy-shell`
switching the real Do Not Disturb, `pw-play` ringing aloud, the user's own
hooks. A `Backend` made without a notifier sends real notifications, and a
`Theme` made without a directory asks the running Hyprland.

In a test program it is the guard's stand-in. Before `main()`, the static
`Guard` of `tests/rig.cpp` puts a stand-in for each of `Desktop::programs`
first on the `PATH`, and gives the program a `HOME`, `XDG_CONFIG_HOME`,
`XDG_STATE_HOME` and `XDG_RUNTIME_DIR` of its own, in a throwaway folder
under `TMPDIR`. A stand-in notes what it was asked and exits with 1, and
`PomoTest::cleanup()` fails the test that reached one, naming the program
and its arguments. Of the desktop's config folder (`XDG_CONFIG_HOME`, else
`~/.config`) the guard copies qtengine's folder alone, which it only
reads: an Omarchy session has Qt load the qtengine platform theme, which
takes the window's font from there. Without it the window falls back to
Sans Serif, which lays it out otherwise, and three tests of the stats view
in the smallest window fail now and then. [test-rigs.md](test-rigs.md)
says what the guard catches.

So hand each part a path, as before: a rig does, and a class made by hand
gets `"true"` or a `script()`. In the smoke script a program gets a
stand-in in `$box/bin`; the guard is in the test programs alone. A new
class that runs a program takes its path the same way, from a field of
`Desktop` in `src/desktop.h` that `Pomo` hands it, the program's name goes
in `Desktop::programs`, which gives it a stand-in of the guard's, and the
class gets a stand-in in the rigs: in the `Window` rig's `Desktop` too, as
`gh` gets its `Gh` there. For a look `Desktop::forALook()` fills the field
with `true`, or keeps the class offline, as `githubOffline` keeps the
GitHub source.

`PomoTest::initTestCase()` and `cleanup()` are private slots. A test class
that declares either one replaces it and cannot call it. The guard stays,
set up before `main()`, but what the slot did is gone: `initTestCase()`
sets the Material style and checks that the guard is in place, and
`cleanup()` fails the test that reached a stand-in. Under a class's own
`cleanup()`, a stand-in reached fails the program as it exits, naming the
program and what it was asked but not the test. A class's own set-up goes
in `init()` and `cleanupTestCase()`.

## A crash is announced on the user's screen

On Omarchy a process that dumps core is announced with a toast that
ignores Do Not Disturb and names the program. `ulimit -c 0`, which the
smoke script and the CI job set, does not keep one quiet on a desktop:
systemd-coredump still records the crash, and the toast follows its record
(not re-checked). A crash also ends the test program there, so the
functions after it never run.

Run the tests and a sandboxed Pomo under `prlimit --core=1:1`, as in
`prlimit --core=1:1 bin/test`: at a limit of exactly 1 the kernel hands a
crash to no core handler, so there is no record to announce (the kernel's
rule; not tried here, since trying it takes a crash).

Write a test so that it fails where it could crash:

- Start a window test with `QVERIFY(w.window)`. A `Main.qml` that does not
  load leaves it null, and `w.warnings` says why.
- `QVERIFY` what `item()`, `w.line()` and `findChild()` return before
  reading a property of it.
- After `rig.backend.reset()` move the clock with `rig.now +=`:
  `rig.pass()` and `rig.sleep()` tick a backend that is gone.
- Look a row up again after anything that changes the task list, the
  language or the layout's direction. The list makes its rows anew, and a
  row held from before is freed.

## A long `TMPDIR` breaks every socket

The path of a Unix socket holds 107 bytes. The rigs and the smoke script
make their directories under `TMPDIR`, and an agent's sandbox may set a
long one. Then `controlAnswersOverTheSocket` fails at
`QVERIFY(control.listening())`, and in the smoke script every command
answers "Pomo isn't running" while Pomo runs. Run the tests with a short
`TMPDIR`.

## A test program started by hand opens windows and may be stale

`bin/test` builds first, and ctest sets `QT_QPA_PLATFORM=offscreen` for
each test program. `build/window_tests` started bare does neither: the
session's platform is Wayland, so each window test opens a window on the
desktop, and the program is whatever was built last, so an edit seems to
change nothing. Run one function as `bin/build &&
QT_QPA_PLATFORM=offscreen build/<name> <function>`, and one program as
`bin/test -R <name>`. CI runs on pushes to `main` and `master` only, so on
any other branch nothing runs the tests but you.

## `main()` is in no test program

`src/main.cpp` is compiled into `pomo` and nothing else. The commands,
their exit codes, a second Pomo, `--hidden`, `resume`, `widget install`
and the look are tested by `tests/smoke.sh` alone, so a change to any of
them needs its lines there. `main()` takes its `Desktop` from
`Desktop::ofThisComputer()` for the desktop and from `Desktop::forALook()`
for a look. What those say is tested in `desktop_tests`, and what a Pomo
does on them by the smoke script and a look alone: the window tests make
their `Pomo` on a `Desktop` of the rig's own.

`src/resources.qrc` lists each file by name. A catalog left out of it
passes the catalog tests, which read `src/i18n` from the disk, and is
missing from Pomo; a widget file left out is neither tested nor installed.

## The window's catalog tests pass with a translation missing

A catalog in `src/i18n` may lack a text, which then shows in English, and
`catalogsMatchTheEnglishOne` passes: only `en.json` is held to the
sources. After adding a text, compare the keys of the six catalogs
yourself, and put the new entry beside the texts it belongs with: the
order of a catalog means nothing. A translation is found by the English
text alone, so one English text has one translation wherever it stands.

## A key that ties fires nothing, and a typed name must stay text

Two enabled `Shortcut`s on one key tie, and Qt fires neither: the key is
dead, with no warning. An enabled shortcut also takes Enter, Esc, the
arrows and the F keys before the line a name is typed into sees them (not
re-checked). So every shortcut has an `enabled` that says when the key is
its own: `!win.typing` for the window's, `view.listening` for the task
list's, `view.up` for the timer's. A new key is a `Shortcut` with such a
condition, a pair in the `keys` of the same QML file, from which the
shortcuts overlay takes its rows, and a letter in
`whatIsTypedIntoTheLineIsTextAndNotAShortcut`.

Two `Window` rigs alive in one test tie the same way: each has the
window's shortcuts, which act across the application, so a key pressed in
either does nothing, and the test fails on what the key should have done.
Keep one alive at a time: a block for each, or the first closed before the
second gets a key, as in `theTaskListOpensWithTheIssuesFromLastTime`.

## The bar widget's QML is read by the tests, never loaded

`BarWidget.qml` and `Card.qml` need the shell, so the tests load only
`Model.js`, in the `BarModel` rig, and read the QML as text: a mistake in
the QML passes them all. `theBarDrawsEveryTextAsPlainText` counts every
`Text {` in a file, one in a comment too, against its lines of
`textFormat: Text.PlainText`. `Model.parseState` keeps only the fields it
names, so a new field of the state file reaches the widget once it is
named there, with a limit to its size.

`bin/look-card` is the one thing that loads `Card.qml`: run it after a
change to the card, and read what it prints. `BarWidget.qml` is loaded by
the shell alone.
