#!/bin/bash
# Drives the built pomo from end to end, the way a user's shell and keys do:
# its commands, a Pomo in the background, the hand-over between two launches,
# and quitting. Everything happens in a throwaway home, with stand-ins for
# the programs that would touch the desktop or GitHub, so nothing reaches the
# real ones.
#
# Usage: tests/smoke.sh <path to pomo>

set -u
ulimit -c 0

P="$(realpath "$1")"
box="$(mktemp -d "${TMPDIR:-/tmp}/pomo-smoke.XXXXXX")"
trap 'kill $(jobs -p) 2>/dev/null; "$P" quit 2>/dev/null; rm -rf "$box"' EXIT

export HOME="$box/home" XDG_CONFIG_HOME="$box/home/.config" XDG_STATE_HOME="$box/home/.local/state"
export XDG_RUNTIME_DIR="$box/run" QT_QPA_PLATFORM=offscreen
unset WAYLAND_DISPLAY DISPLAY HYPRLAND_INSTANCE_SIGNATURE DBUS_SESSION_BUS_ADDRESS
unset GH_TOKEN GITHUB_TOKEN GH_ENTERPRISE_TOKEN GITHUB_ENTERPRISE_TOKEN GH_HOST GH_CONFIG_DIR
mkdir -p "$HOME" "$XDG_RUNTIME_DIR" "$box/bin"
chmod 700 "$XDG_RUNTIME_DIR"

log="$box/stubs.log"
: > "$log"
# The gh of whoever runs this may be signed in to GitHub, and is not to be
# run from here: Pomo closes issues through it. The stand-in for it comes
# before every other: it notes the call like the rest, answers a search for
# issues with what issues.json holds, one issue to begin with, and fails for
# as long as the file gh-broken exists.
cat > "$box/bin/gh" <<STUB
#!/bin/bash
echo "gh \$*" >> "$log"
[[ "\$1 \$2" == "search issues" ]] && cat "$box/issues.json"
[ -e "$box/gh-broken" ] && exit 1
exit 0
STUB
cat > "$box/issues.json" <<'ISSUES'
[{"number":12,"repository":{"name":"app","nameWithOwner":"acme/app"},"title":"Fix the crash on resume","url":"https://github.com/acme/app/issues/12"}]
ISSUES
for name in notify-send omarchy-notification-send omarchy-osd omarchy-hook pw-play paplay omarchy hyprctl \
            omarchy-launch-or-focus uwsm-app; do
  printf '#!/bin/bash\necho "%s $*" >> "%s"\n' "$name" "$log" > "$box/bin/$name"
done
# Do Not Disturb, kept in a file.
cat > "$box/bin/omarchy-shell" <<STUB
#!/bin/bash
echo "omarchy-shell \$*" >> "$log"
[[ \$1 == -q ]] && shift
case "\$2" in
  isDnd) cat "$box/dnd" 2>/dev/null || echo off ;;
  setDnd) echo "\$3" > "$box/dnd"; echo "\$3" ;;
esac
STUB
chmod +x "$box/bin/"*
export PATH="$box/bin:/usr/bin:/bin"
# Nothing below is run unless the gh it would find is the stand-in.
if [ "$(command -v gh)" != "$box/bin/gh" ]; then
  echo "FAIL - the gh on the path is not the stand-in"
  exit 1
fi

fail=0
ok() {
  if eval "$2"; then echo "ok   - $1"; else echo "FAIL - $1"; fail=1; fi
}
state="$XDG_RUNTIME_DIR/pomo/state.json"
until_true() {
  for _ in $(seq 100); do eval "$1" && return 0; sleep 0.1; done
  return 1
}
alive() { kill -0 "$1" 2>/dev/null; }

ok "--help lists the commands"            '"$P" --help | grep -q "widget install" && "$P" --help | grep -q "^  tasks "'
ok "--help lists task --done"             '"$P" --help | grep -q "^  task --done "'
ok "--help lists stats --by-repository"   '"$P" --help | grep -q "^  stats --by-repository"'
ok "--version prints a version"           '"$P" --version | grep -Eq "^pomo [0-9]+\.[0-9]+\.[0-9]+$"'
ok "an unknown command exits 1"           '! "$P" bogus 2>/dev/null'
ok "alarm without on or off exits 1"      '! "$P" alarm 2>/dev/null'
"$P" status 2>/dev/null; rc=$?
ok "status with no Pomo exits 3"          '[ $rc -eq 3 ]'
"$P" pause 2>/dev/null; rc=$?
ok "pause with no Pomo exits 3"           '[ $rc -eq 3 ]'
ok "quit with no Pomo is no error"        '"$P" quit'
ok "stats count nothing yet"              '"$P" stats | grep -q "Today: *0 sessions"'
ok "tasks lists nothing yet, and exits 0" '"$P" tasks && [ -z "$("$P" tasks)" ]'

plugin="$XDG_CONFIG_HOME/omarchy/plugins/pomo.timer"
mkdir -p "$HOME/.config"
ok "widget install copies the widget"     '"$P" widget install >/dev/null && [ -s "$HOME/.config/omarchy/plugins/pomo.timer/BarWidget.qml" ]'
ok "widget install puts it on the bar"    'grep -q "omarchy plugin enable pomo.timer --section centerBegin" "$log"'
: > "$log"; touch "$HOME/.config/omarchy/plugins/pomo.timer/Stale.qml"
ok "installing again leaves its place"    '"$P" widget install >/dev/null && ! grep -q "plugin enable" "$log"'
ok "installing again clears old files"    '[ ! -e "$HOME/.config/omarchy/plugins/pomo.timer/Stale.qml" ]'
ok "widget remove takes it away"          '"$P" widget remove >/dev/null && [ ! -e "$HOME/.config/omarchy/plugins/pomo.timer" ] && grep -q "plugin disable pomo.timer" "$log"'

# A key bound to `pomo toggle`, pressed with Pomo closed.
ok "toggle with no Pomo starts one"       '"$P" toggle && until_true "grep -qs \"\\\"running\\\":true\" \"$state\""'
pid="$(sed -n 's/.*"pid":\([0-9]*\).*/\1/p' "$state")"
ok "a second launch hands over"           'timeout 10 "$P"'
ok "status says focus runs"               '"$P" status | grep -q "^focus running 2[45]:[0-9][0-9] session 1/4$"'
ok "status --json counts the time left"   '"$P" status --json | grep -q "\"remaining\":1[45][0-9][0-9]"'
ok "focus turned Do Not Disturb on"       'until_true "grep -q \"setDnd on\" \"$log\""'
ok "the bar is told to refresh"           'until_true "grep -qx \"omarchy-shell -q pomo.timer refresh\" \"$log\""'
ok "start leaves a running timer running" '"$P" start && "$P" status >/dev/null'
"$P" task; rc=$?
ok "no current task says nothing, exits 1" '[ $rc -eq 1 ] && [ -z "$("$P" task)" ]'
ok "task adds a task and makes it current" '"$P" task Lecture 3:  inverses && [ "$("$P" task)" = "Lecture 3: inverses" ]'
ok "status ends with the task"            '"$P" status | grep -q "session 1/4 Lecture 3: inverses$"'
ok "status --json carries the task"       '"$P" status --json | grep -q "\"task\":\"Lecture 3: inverses\""'
ok "task --clear clears the current task" '"$P" task --clear && ! "$P" task'
ok "and leaves it in the task list"       '[ "$("$P" tasks)" = "Lecture 3: inverses" ]'
ok "task with an unknown switch exits 1"  '! "$P" task --bogus 2>/dev/null'
"$P" task Lecture 3
ok "tasks lists the current task first"   '[ "$("$P" tasks)" = "$(printf "Lecture 3\nLecture 3: inverses")" ]'
ok "naming a task again makes no second"  '"$P" task Lecture   3: inverses && [ "$("$P" task)" = "Lecture 3: inverses" ] && [ "$("$P" tasks | wc -l)" -eq 2 ]'
"$P" task Lecture 3
# Omarchy's hooks. With no pomo hook in the hooks folder, the runner was not
# asked when focus started, long enough ago for it to have answered. With
# one, it hears the pause, with the task.
ok "with no pomo hook the hooks' runner is never asked" '! grep -q "^omarchy-hook " "$log"'
mkdir -p "$HOME/.config/omarchy/hooks"; echo '#!/bin/bash' > "$HOME/.config/omarchy/hooks/pomo"
"$P" pause; "$P" pause; "$P" status >/dev/null; rc=$?
ok "pause pauses, once"                   '[ $rc -eq 1 ]'
ok "with a pomo hook the runner hears it" 'until_true "grep -qx \"omarchy-hook pomo pause focus Lecture 3\" \"$log\""'
ok "the other commands answer"            '"$P" reset && "$P" skip && "$P" undo && "$P" redo && "$P" longer && "$P" shorter && "$P" new && "$P" alarm off && "$P" quiet off && "$P" quiet on'
"$P" start
ok "quit ends a Pomo with a phase running" '"$P" quit && until_true "! alive $pid"'
ok "quitting lifts Do Not Disturb"        '[ "$(cat "$box/dnd")" = off ]'
ok "quitting removes state.json"          '[ ! -e "$state" ]'
ok "the running timer was saved"          'grep -q "\"running\":true" "$XDG_STATE_HOME/pomo/timer.json"'
ok "a closed Pomo still knows its task"   '[ "$("$P" task)" = "Lecture 3" ]'
ok "and tasks still lists it first"       '[ "$("$P" tasks)" = "$(printf "Lecture 3\nLecture 3: inverses")" ]'
ok "stats --by-task lists nothing yet"    '[ -z "$("$P" stats --by-task)" ]'
ok "and neither does stats --by-repository" '"$P" stats --by-repository && [ -z "$("$P" stats --by-repository)" ]'

# A login after a phase was cut short.
ok "resume brings a running timer back"   '"$P" resume & until_true "grep -qs \"\\\"running\\\":true\" \"$state\""'
"$P" pause; "$P" quit; until_true "[ ! -e \"$state\" ]"
"$P" resume
sleep 0.5
ok "resume leaves a paused timer closed"  '[ ! -e "$state" ]'

# A focus session that runs out, here three seconds after Pomo is back, and
# two that an older Pomo wrote down with a name and no id: one under the name
# a task was added under, and one under a name no task ever had.
printf '{"phase":0,"running":true,"endsAt":%s,"remainingMs":3000,"totalMs":1500000,"completed":0,"task":"Lecture 3"}' \
  "$(( $(date +%s%3N) + 3000 ))" > "$XDG_STATE_HOME/pomo/timer.json"
printf '2026-03-09T12:25:00\t40\tLecture 3\n2026-03-10T12:25:00\t50\tProblem set 1\n' >> "$XDG_STATE_HOME/pomo/history.log"
"$P" resume &
until_true "grep -qs '\"phase\":\"short_break\"' \"$state\""
# The alarm has been off since `pomo alarm off` above, so the end of the
# session is shown on the screen instead of rung.
ok "with the alarm off, the end shows on screen" 'until_true "grep -qx \"omarchy-osd -m Time for a break -d 6000\" \"$log\""'
ok "and is told in a notification with a Start button" 'until_true "grep -qx \"omarchy-notification-send --app-name Pomo -i pomo -u normal --sticky Time for a break Focus session done. Take 5 minutes off. --action Start pomo start\" \"$log\""'
ok "a finished session is counted for its task" '"$P" stats --by-task | grep -Eq "^ +2 sessions +1 h +5 min  Lecture 3$"'
ok "in one line with the older one of its name" '[ "$("$P" stats --by-task | grep -c "Lecture 3$")" -eq 1 ]'
ok "an older one of no task is under its name" '"$P" stats --by-task | grep -Eq "^ +1 session +0 h 50 min  Problem set 1$"'
ok "which puts no task on the list"       '[ "$("$P" tasks | wc -l)" -eq 2 ]'
# What the two stats commands print, to the letter. The session that just
# finished is today's, and the two from March are older than seven days.
by_task="$(printf '   2 sessions    1 h  5 min  Lecture 3\n   1 session     0 h 50 min  Problem set 1')"
counts="$(printf 'Today:       1 session, 0 h 25 min of focus\nLast 7 days: 1 session, 0 h 25 min of focus\nAll time:    3 sessions, 1 h 55 min of focus')"
ok "stats --by-task prints the most time first" '[ "$("$P" stats --by-task)" = "$by_task" ]'
ok "stats counts today, seven days and all time" '[ "$("$P" stats)" = "$counts" ]'
# By repository they are all the local tasks': the older two have a name and
# no id, whether or not a task was ever added under the name.
ok "stats --by-repository counts them for the local tasks" '[ "$("$P" stats --by-repository)" = "   3 sessions    1 h 55 min  (local tasks)" ]'

# The current task is marked done from a terminal, with a break waiting.
ok "task --done marks the current task done" '"$P" task --done && ! "$P" task'
ok "which takes it off the task list"     '[ "$("$P" tasks)" = "Lecture 3: inverses" ]'
ok "and leaves its sessions in the stats" '"$P" stats --by-task | grep -Eq "^ +2 sessions +1 h +5 min  Lecture 3$"'
"$P" task --done 2>/dev/null; rc=$?
ok "task --done with no current task exits 1" '[ $rc -eq 1 ] && [ "$("$P" tasks)" = "Lecture 3: inverses" ]'
ok "undo takes the mark back"             '"$P" undo && [ "$("$P" task)" = "Lecture 3" ] && [ "$("$P" tasks | wc -l)" -eq 2 ]'

# The break is answered from its notification, whose Start button runs pomo
# start. The notification is taken down then, and not before.
ok "the notification stays while the break waits" '! grep -q "notifications dismiss" "$log"'
"$P" start
ok "and is taken down once the break is started" 'until_true "grep -qx \"omarchy-shell -q notifications dismiss Time for a break\" \"$log\""'

# The break runs out as well, here three seconds after Pomo is back, with the
# alarm on again and a sound of its own in pomo.conf: it rings, through the
# player Pomo found as it started.
"$P" alarm on
"$P" quit; until_true "[ ! -e \"$state\" ]"
echo "any file will do" > "$box/ring.oga"
sed -i "/^\[alarm\]\$/a sound=$box/ring.oga" "$XDG_CONFIG_HOME/pomo/pomo.conf"
printf '{"phase":1,"running":true,"endsAt":%s,"remainingMs":3000,"totalMs":300000,"completed":1,"task":"Lecture 3"}' \
  "$(( $(date +%s%3N) + 3000 ))" > "$XDG_STATE_HOME/pomo/timer.json"
"$P" resume &
ok "with the alarm on, the end of the break rings through pw-play" 'until_true "grep -qx \"pw-play $box/ring.oga\" \"$log\""'

# The order of the task list: the session above was for the task added second.
"$P" task Reading
ok "tasks lists a task just named first"  '[ "$("$P" tasks)" = "$(printf "Reading\nLecture 3\nLecture 3: inverses")" ]'
"$P" task --clear
ok "then the one worked on, then as added" '[ "$("$P" tasks)" = "$(printf "Lecture 3\nLecture 3: inverses\nReading")" ]'
"$P" quit; until_true "[ ! -e \"$state\" ]"
ok "and so does a closed Pomo"            '[ "$("$P" tasks)" = "$(printf "Lecture 3\nLecture 3: inverses\nReading")" ]'
ok "which prints the stats it printed open" '[ "$("$P" stats)" = "$counts" ] && [ "$("$P" stats --by-task)" = "$by_task" ]'
"$P" task --done 2>/dev/null; rc=$?
ok "task --done with no Pomo exits 3"     '[ $rc -eq 3 ] && [ "$("$P" tasks | wc -l)" -eq 3 ]'

# Two launches in the same moment.
"$P" & one=$!
"$P" & two=$!
until_true "[ -e \"$state\" ]"; sleep 1.5
count=0; alive $one && count=$((count + 1)); alive $two && count=$((count + 1))
ok "two launches at once leave one Pomo"  '[ $count -eq 1 ]'
ok "and its commands still land"          '"$P" start && "$P" status >/dev/null'
kill -TERM $one $two 2>/dev/null; wait $one $two 2>/dev/null
ok "SIGTERM removes state.json"           '[ ! -e "$state" ]'

# The second of two launches in the same moment gets past the hand-over
# before the first listens, and finds the lock taken. `--hidden` stands in
# for it here, as it goes to the lock without asking. The timer is the first
# one's, and so is a focus session that ran out while Pomo was closed, to
# count once.
"$P" & one=$!
until_true "[ -e \"$state\" ]"
printf '{"phase":0,"running":true,"endsAt":%s,"remainingMs":0,"totalMs":1500000,"completed":0}' \
  "$(( $(date +%s%3N) - 60000 ))" > "$XDG_STATE_HOME/pomo/timer.json"
cp "$XDG_STATE_HOME/pomo/timer.json" "$XDG_STATE_HOME/pomo/history.log" "$box/"
"$P" --hidden toggle
ok "a Pomo that finds one open leaves the timer to it" 'cmp -s "$XDG_STATE_HOME/pomo/timer.json" "$box/timer.json"'
ok "with the session that ran out, for it to count" 'cmp -s "$XDG_STATE_HOME/pomo/history.log" "$box/history.log"'
"$P" quit; until_true "! alive $one"

# The GitHub source. Left out of pomo.conf it is off. A Pomo with nothing
# under way opens on its task list, which is when one with the source on asks
# for the issues, and neither this Pomo nor any above has run gh.
rm -f "$XDG_STATE_HOME/pomo/timer.json"
"$P" &
until_true '"$P" task --clear 2>/dev/null'; sleep 0.5
ok "left out of pomo.conf, GitHub is never asked" '! grep -q "^gh " "$log"'
"$P" quit; until_true "[ ! -e \"$state\" ]"

# Switched on, the open issues assigned to me are tasks beside the local ones.
mkdir -p "$XDG_CONFIG_HOME/pomo"
printf '\n[github]\nenabled=true\n' >> "$XDG_CONFIG_HOME/pomo/pomo.conf"
issue="$(printf 'Fix the crash on resume\tacme/app#12')"
"$P" &
ok "switched on, my issue is a task"      'until_true "\"$P\" tasks | grep -q \"^Fix the crash on resume\""'
ok "tasks prints it with its repository and number" '[ "$("$P" tasks | tail -n 1)" = "$issue" ]'
ok "after the local tasks, printed as ever" '[ "$("$P" tasks | head -n 3)" = "$(printf "Lecture 3\nLecture 3: inverses\nReading")" ]'
ok "it took one search through gh"        '[ "$(grep -c "^gh " "$log")" -eq 1 ] && grep -q "^gh search issues --assignee @me --state open " "$log"'
ok "task picks an issue by its title"     '"$P" task Fix the crash on resume && [ "$("$P" tasks | head -n 1)" = "$issue" ] && [ "$("$P" tasks | wc -l)" -eq 4 ]'
"$P" quit; until_true "[ ! -e \"$state\" ]"

# The task list keeps up with GitHub, which each Pomo here asks once, as it
# opens on its task list. A gh that fails leaves the issues of last time.
touch "$box/gh-broken"
asked="$(grep -c "^gh " "$log")"
"$P" &
until_true '[ "$(grep -c "^gh " "$log")" -gt "$asked" ]'
"$P" quit; until_true "[ ! -e \"$state\" ]"
ok "a gh that fails leaves the issues of last time" '[ "$("$P" tasks | head -n 1)" = "$issue" ]'
rm "$box/gh-broken"
# An issue given another title on GitHub shows it.
sed -i 's/Fix the crash on resume/Fix the crash on wake/' "$box/issues.json"
issue="$(printf 'Fix the crash on wake\tacme/app#12')"
"$P" &
ok "an issue given a new title shows it"  'until_true "\"$P\" tasks | grep -q \"^Fix the crash on wake\"" && [ "$("$P" tasks | head -n 1)" = "$issue" ]'
"$P" quit; until_true "[ ! -e \"$state\" ]"
# One that GitHub no longer gives leaves the task list, the current task or not.
mv "$box/issues.json" "$box/issues.was"; echo '[]' > "$box/issues.json"
"$P" &
ok "an issue GitHub no longer gives leaves the task list" 'until_true "! \"$P\" tasks | grep -q \"acme/app#12\"" && [ "$("$P" tasks | wc -l)" -eq 3 ]'
ok "and is the current task no longer"    'until_true "! \"$P\" task >/dev/null"'
"$P" quit; until_true "[ ! -e \"$state\" ]"
mv "$box/issues.was" "$box/issues.json"
"$P" &
ok "given again, it is a task again"      'until_true "\"$P\" tasks | grep -q \"acme/app#12\"" && [ "$("$P" tasks | tail -n 1)" = "$issue" ]'

# Marking an issue done closes it on GitHub, and taking that back opens it
# again: a call to gh each, with the issue's address. These come after the
# checks above because for some minutes after either, Pomo takes an answer
# that says otherwise for GitHub's search running behind.
close="gh issue close https://github.com/acme/app/issues/12"
reopen="gh issue reopen https://github.com/acme/app/issues/12"
told() { grep "^gh issue " "$log"; }
issue_is_first() { [ "$("$P" tasks | head -n 1)" = "$issue" ]; }
"$P" task Fix the crash on wake
ok "task --done closes the current issue" 'issue_is_first && "$P" task --done && [ "$(told)" = "$close" ]'
ok "which takes it off the task list"     '[ "$("$P" tasks)" = "$(printf "Lecture 3\nLecture 3: inverses\nReading")" ] && ! "$P" task'
ok "undo opens it again on GitHub"        '"$P" undo && until_true issue_is_first && [ "$(told)" = "$(printf "%s\n%s" "$close" "$reopen")" ]'
ok "and it is the current task again"     '[ "$("$P" task)" = "Fix the crash on wake" ]'
touch "$box/gh-broken"
"$P" task --done 2>/dev/null; rc=$?
ok "task --done exits 4 when gh fails"    '[ $rc -eq 4 ] && [ "$(told | wc -l)" -eq 3 ]'
ok "and the issue stays the current task" 'issue_is_first && [ "$("$P" task)" = "Fix the crash on wake" ]'
rm "$box/gh-broken"
"$P" quit; until_true "[ ! -e \"$state\" ]"
ok "and a closed Pomo lists it still"     '[ "$("$P" tasks | head -n 1)" = "$issue" ]'

# A Pomo with nothing under way opens on the task list; T shows the timer for
# Space to start. A look runs no gh: it asks GitHub for nothing and tells it
# nothing, not even one whose pomo.conf has the source switched on and whose
# task list has an issue in it. This one is given the files of the Pomo
# above, where the issue is the current task and so under the cursor, and
# presses X on it. With nobody to close it the issue is left as it is.
look="$box/look/pomo"; mkdir -p "$look"
for file in tasks.json timer.json history.log; do cp "$XDG_STATE_HOME/pomo/$file" "$look/"; done
printf '[github]\nenabled=true\n' > "$look/pomo.conf"
looked() { XDG_STATE_HOME="$box/look" "$P" tasks; }
ok "a look is shown an issue"             '[ "$(looked | head -n 1)" = "$issue" ]'
asked="$(grep -c "^gh " "$log")"; hooked="$(grep -c "^omarchy-hook " "$log")"
OMARCHY_LOOK_SCREENSHOT="$look/o.png" POMO_LOOK_FILES="$look" OMARCHY_LOOK_KEYS="X T Space ?" \
  OMARCHY_LOOK_SIZE=460x600 OMARCHY_LOOK_DELAY_MS=100 HYPRLAND_INSTANCE_SIGNATURE=pomo-smoke timeout 30 "$P"
ok "a look saves a screenshot"            '[ -s "$look/o.png" ]'
ok "X in a look leaves the issue as it is" '[ "$(looked | head -n 1)" = "$issue" ] && [ "$(looked | wc -l)" -eq 4 ]'
ok "and a look runs no gh"                '[ "$(grep -c "^gh " "$log")" -eq "$asked" ]'
# Space started focus, and the hooks folder has had a pomo hook since above.
ok "nor the hooks' runner"                '[ "$(grep -c "^omarchy-hook " "$log")" -eq "$hooked" ]'
# The look was drawn in a Hyprland session, a made-up one with no event
# socket, the first Pomo here in one: it keeps the rounding of the Hyprland
# it is drawn on, which it asks hyprctl for, as the app does.
ok "but asks hyprctl for Hyprland's rounding" 'grep -qx "hyprctl -j getoption decoration:rounding" "$log"'

# Switched off again, the task list holds local tasks only and GitHub is asked
# nothing. The issues are set aside: they are back with the source, before
# any answer.
sed -i '/^\[github\]/,/^\[/ s/^enabled=true$/enabled=false/' "$XDG_CONFIG_HOME/pomo/pomo.conf"
asked="$(grep -c "^gh " "$log")"
locals="$(printf 'Lecture 3\nLecture 3: inverses\nReading')"
ok "switched off, tasks lists local tasks only" '[ "$("$P" tasks)" = "$locals" ]'
"$P" &
until_true '"$P" task --clear 2>/dev/null'
ok "and so it does with Pomo open"        '[ "$("$P" tasks)" = "$locals" ]'
"$P" quit; until_true "[ ! -e \"$state\" ]"
ok "which asked GitHub nothing"           '[ "$(grep -c "^gh " "$log")" -eq "$asked" ]'
sed -i '/^\[github\]/,/^\[/ s/^enabled=false$/enabled=true/' "$XDG_CONFIG_HOME/pomo/pomo.conf"
ok "switched on again, the issue is back unasked" '[ "$("$P" tasks | tail -n 1)" = "$issue" ] && [ "$(grep -c "^gh " "$log")" -eq "$asked" ]'

# The stats by repository, with Pomo closed, on sessions as other days left
# them in the history: two of the issue in the task list, under the title it
# had then and the one it has now, a long one of an issue the task list never
# had, whose repository is in its id, and one of no task.
{
  printf '2026-03-11T10:00:00\t25\tFix the crash on resume\tacme/app#12\n'
  printf '2026-03-11T11:00:00\t50\tFix the crash on wake\tacme/app#12\n'
  printf '2026-03-12T10:00:00\t90\tWrite up the meeting\thome/notes#3\n'
  printf '2026-03-13T10:00:00\t20\n'
} >> "$XDG_STATE_HOME/pomo/history.log"
by_repository="$(printf '%s\n' '   3 sessions    1 h 55 min  (local tasks)' \
                               '   1 session     1 h 30 min  home/notes' \
                               '   2 sessions    1 h 15 min  acme/app' \
                               '   1 session     0 h 20 min  (no task)')"
# What the lines of the stats by repository add up to, as the last line of
# `pomo stats` says it.
added_up() {
  awk '{ sessions += $1; minutes += $3 * 60 + $5 }
       END { printf "All time:    %d sessions, %d h %d min of focus", sessions, int(minutes / 60), minutes % 60 }'
}
ok "stats --by-repository prints a line for each, the most time first" '[ "$("$P" stats --by-repository)" = "$by_repository" ]'
ok "whose lines add up to all time"       '[ "$("$P" stats --by-repository | added_up)" = "$("$P" stats | tail -n 1)" ]'
ok "and it asked GitHub nothing"          '[ "$(grep -c "^gh " "$log")" -eq "$asked" ]'

# The stats view, in a look on that history with a timer that hasn't begun.
# T shows the timer and G the stats over it, where Space is nobody's key: the
# timer is not started. The same keys without G start it. The window says
# what it could not find to show, and has nothing to say here.
stats="$box/stats/pomo"; mkdir -p "$stats"
looks_at_the_stats() {
  rm -f "$stats"/*
  for file in tasks.json history.log; do cp "$XDG_STATE_HOME/pomo/$file" "$stats/"; done
  OMARCHY_LOOK_SCREENSHOT="$stats/o.png" POMO_LOOK_FILES="$stats" OMARCHY_LOOK_KEYS="$1" \
    OMARCHY_LOOK_SIZE=460x600 OMARCHY_LOOK_DELAY_MS=100 QT_FORCE_STDERR_LOGGING=1 timeout 30 "$P" 2> "$stats/said"
}
looks_at_the_stats "T Space"
ok "Space in a look starts the timer"     '[ -s "$stats/o.png" ] && grep -q "\"running\":true" "$stats/timer.json"'
looks_at_the_stats "T G Space"
ok "a look shows the stats with G"        '[ -s "$stats/o.png" ] && ! grep -qs "\"running\":true" "$stats/timer.json"'
ok "and Pomo has the stats to show"       '! grep -q "qrc:" "$stats/said"'

# Each period of the stats, in a look. That one was of the last seven days.
# L chooses the next period, and is a key that shares its shortcut with
# another, the right arrow: a look presses those as well. The history has
# sessions of today and of March, so all time is another picture than the
# thirty days, whose picture differs from the seven days' in the mark.
cp "$stats/o.png" "$box/seven.png"
looks_at_the_stats "T G L"
cp "$stats/o.png" "$box/thirty.png"
ok "L in a look shows the last thirty days" '[ -s "$box/thirty.png" ] && ! cmp -s "$box/thirty.png" "$box/seven.png"'
looks_at_the_stats "T G L L"
ok "and L again all time"                 '[ -s "$stats/o.png" ] && ! cmp -s "$stats/o.png" "$box/thirty.png" && ! cmp -s "$stats/o.png" "$box/seven.png"'

# A row of the stats opened into its tasks, in a look: Return opens the row
# under the cursor, the first, which for all time is the local tasks'.
cp "$stats/o.png" "$box/all.png"
looks_at_the_stats "T G L L Return"
ok "Return in a look opens a row of the stats" '[ -s "$stats/o.png" ] && ! cmp -s "$stats/o.png" "$box/all.png"'
ok "and Pomo has its tasks to show"       '! grep -q "qrc:" "$stats/said"'

exit $fail
