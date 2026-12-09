#pragma once

#include <QDate>
#include <QString>
#include <QVector>

class TaskList;

// The stats: the counts of finished focus sessions, added up from what a
// Pomo saved in its state directory. The history there has a line for every
// focus session that ran to its end, which the timer writes as the session
// finishes, and the task list says which task a session is of and what the
// task is called now.
//
// Nothing else reads the history. The stats come from those files alone, so
// no Pomo needs to be open, and nothing here runs a program or goes on the
// network.
namespace Stats {

// The day a moment belongs to. A day turns over at four in the morning, so
// a session that runs past midnight still belongs to the evening.
QDate dayOf(qint64 ms);

// The sessions finished today, in the last seven days and ever, and the
// minutes of focus they add up to. A session counts for the day its end
// belongs to, and the last seven days are today and the six days before it.
// `now` is the present moment, as clock time. This is what `pomo stats`
// prints.
struct Counts { int today = 0, week = 0, all = 0; int todayMinutes = 0, weekMinutes = 0, allMinutes = 0; };
Counts counts(const QString &stateDirectory, qint64 now);

// Sessions and minutes of focus for each task in the history, the most
// minutes first. They are counted by the task's id and come under the name
// the task has now in the task list. Sessions written before there was a
// list have a name and no id: they are counted for the local task that was
// added under that name, the earliest where there were several, and under
// the name alone where there was none. The sessions of no task come with
// neither. `latest` says where a task's latest session is in the history:
// the number of its line. The history is written in the order the sessions
// finish, so the larger number is the later session, whatever the clock
// said at the time.
//
// This is what `pomo stats --by-task` prints, and what a row of the task
// list says its task has taken.
struct TaskTotal { QString id, task; int sessions = 0, minutes = 0, latest = 0; };
QVector<TaskTotal> byTask(const QString &stateDirectory);
// The same for whoever has the task list of that state directory in hand,
// as a Pomo that is open does: the list is then not read a second time.
QVector<TaskTotal> byTask(const QString &stateDirectory, const TaskList &tasks);

}  // namespace Stats
