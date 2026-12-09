# Pomo

A Pomodoro focus timer for the Omarchy desktop that also keeps the tasks the
focus is spent on.

## Language

### The timer

**Phase**:
One stretch of time the timer counts down: focus, a short break or a long
break.

**Focus session**:
A focus phase. One that ran down to zero is finished, and is added to the
day's count of sessions and to its task. One that was skipped or restarted is
added to neither.

**Stats**:
The counts of finished focus sessions: for the day, the last seven days, the
last thirty days and all time, and by task and by repository. By repository,
the issues of one repository are counted together, the local tasks together,
and the sessions of no task on their own.
_Avoid_: Analytics

### Tasks

**Task**:
Something the user wants to get done: a line in the task list, with a name.
It is open until the user marks it done or removes it, or, for an issue,
until it is gone.

**Source**:
Where a task comes from: made in Pomo itself (local), or an issue on GitHub
that is open and assigned to the user, in any repository. Every task has
exactly one source. The GitHub source can be switched off: its tasks are
then set aside, out of the task list and neither done nor gone, until it is
switched on again. Their finished focus sessions stay in the stats.

**Task list**:
The open tasks from every source, as one list. It is a standing list: it does
not start over with a new day.

**Current task**:
The one task that focus sessions are being added to. There may be none. It is
remembered until the user picks another, marks it done or clears it. A
finished focus session is added to the task that is current when the session
ends.

**Done**:
What a task is after the user has marked it. Only the user marks a task done;
the end of a focus session marks nothing. Marking an issue done closes it on
GitHub.
_Avoid_: Closed (closing is what happens to the window)

**Removed**:
What a local task is after the user has taken it off the task list without
doing it. It is not done, and its finished focus sessions stay in the stats
under its name.

**Gone**:
What an issue is once GitHub no longer gives it: closed there, or assigned to
someone else. It leaves the task list without anyone having marked it done,
its finished focus sessions stay in the stats, and it is open again, the same
task, when GitHub gives it again. An issue the user marked done is done, not
gone. It stays done until the mark is taken back, in Pomo or on GitHub: one
that GitHub still gives some minutes after the mark was opened again there,
and is open again, the same task.

**No task**:
Where a focus session is added when there is no current task.
