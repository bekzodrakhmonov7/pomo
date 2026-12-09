# Only finished focus sessions are counted, each whole and for one task

Stats count finished focus sessions and nothing smaller. A session is added
whole to the task that is current when it ends, even when that task was
picked partway through, and a session that was skipped or restarted is added
to no task and no day. This keeps one unit of record, so the day's count and
the totals by task always agree.

## Consequences

- Twenty minutes of work before a skip show nowhere in the stats.
- A task picked late in a session gets all of that session.
- A task marked done in the middle of a phase stays the current task until
  that phase ends, so the session under way still has a task to be added to.
