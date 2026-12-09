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

### Tasks

**Task**:
Something the user wants to get done: a line in the task list, with a name.
It is open until the user marks it done.

**Source**:
Where a task comes from: made in Pomo itself (local), or taken from GitHub
Issues. Every task has exactly one source.

**Task list**:
The open tasks the user picks from. It is a standing list: it does not start
over with a new day.

**Current task**:
The one task from the task list that focus sessions are being added to. There
may be none.

**Done**:
What a task is after the user has marked it. Only the user marks a task done;
Pomo never does it for them.
_Avoid_: Closed (closing is what happens to the window)

**No task**:
Where a focus session is added when there is no current task.
