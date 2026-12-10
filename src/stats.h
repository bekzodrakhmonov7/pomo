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
//
// The stats page's rules are here too: everything its charts show but the
// words, the pixels and the fonts. A Summary has what doesn't depend on the
// room the page has: the bars of the period, whether they name their days
// and how many had focus; the hours the grid shows, how long and how strong
// each is, and the busiest two; and each row's share and length.
// Summary::inSight() has what does: the bars in sight with their lengths,
// the tallest and the average, and each row's spark. Every length is minutes
// as a share of the most: 1 for the most itself, and 0 where the most is 0.
// The stats model only hands these to the view, which writes the words and
// draws. A new rule of the page goes here, and its test in stats_tests,
// through Stats::summary() and Summary::inSight().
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
struct TaskTotal {
    QString id, task;
    int sessions = 0, minutes = 0, latest = 0;
    // In the stats of a period, the task's minutes in each of the period's
    // bars, in the order of the bars; elsewhere none.
    QVector<int> bars;
};
QVector<TaskTotal> byTask(const QString &stateDirectory);
// The same for whoever has the task list of that state directory in hand,
// as a Pomo that is open does: the list is then not read a second time.
QVector<TaskTotal> byTask(const QString &stateDirectory, const TaskList &tasks);

// What the focus went to: the sessions and minutes of the history added up
// by repository. The issues of one repository are a group, the local tasks
// are one group together, and the sessions of no task are a group of their
// own. Every session is in one group, a group is there only when it has a
// session, and the most minutes come first.
//
// The group of a session follows from its task, as the stats by task have
// it. An issue belongs to the repository the task list has for it, and one
// the list no longer knows to the repository in its id. Every other task
// belongs to the local tasks, and so does a session written before there
// was a list, with a name and no id. What has become of a task changes
// nothing: done, removed, gone or set aside, it is counted where it
// belongs.
//
// This is what `pomo stats --by-repository` prints.
struct Group {
    enum Kind { Repository, LocalTasks, NoTask };
    Kind kind = NoTask;
    // A repository's owner and name, as in acme/app. The local tasks and no
    // task have no name here: whoever shows them has words of its own.
    QString name;
    int sessions = 0, minutes = 0;
    // The tasks of the group, each as the stats by task have it, under the
    // name it has now: what the group's sessions and minutes are made of,
    // the most minutes first. No task is no task, and has none.
    QVector<TaskTotal> tasks;
    // In the stats of a period, the group's minutes in each of the period's
    // bars, as its tasks have theirs; elsewhere none.
    QVector<int> bars;
};
QVector<Group> byRepository(const QString &stateDirectory);

// A stretch of time the stats are shown for. The last seven days are today
// and the six days before it, and the last thirty days today and the
// twenty-nine before it, the days turning at four in the morning. All time
// is every session in the history, whatever day the clock says it is.
enum Period { LastSevenDays, LastThirtyDays, AllTime };
// How many days a period is. All time is not a number of days, and has 0.
int daysOf(Period period);

// The stats of a period, which is what the stats view shows: the sessions
// whose day is in the period with the minutes they add up to, and what the
// focus went to in those days. The groups are the ones the stats by
// repository have, each with what it took in the period: a group is there
// only when it has a session in it, and the most minutes come first.
//
// `now` is the present moment, as clock time, which says what today is. For
// the last seven days and for all time the total is what `pomo stats` prints
// for them, and the groups of all time are those of the stats by repository.
//
// The bars say how much was focused from day to day: each has the sessions
// whose day is one of its days and the minutes they add up to, and the last
// ends today. The last seven days and the last thirty have a bar for each of
// their days. All time has one for every seven days counted back from today,
// from the seven the earliest session is in, so the bars do not grow by one
// each day; its last bar is the last seven days. A day, or a seven, with no
// session has its bar all the same, with nothing in it. A session of a day
// after today is in no bar.
struct Bar {
    // The bar's first day and its last, which are one day but in all time.
    QDate begins, ends;
    int sessions = 0, minutes = 0;
};

// An hour of the day, and the focus of a period in it on each day of the
// week. A session's minutes are the ones before its end, and each of them
// goes to the hour of the clock it was in, on the day that hour belongs to:
// the hours after midnight, up to four, are the evening's.
struct Hour {
    // The hour of the clock it begins at: 4 for the first hour of a day, 0
    // for the one after midnight, and 3 for the last.
    int clock = 0;
    // The minutes in it on each day of the week, Monday's first.
    QVector<int> minutes = QVector<int>(7);
    // Whether it is one of the two busiest hours of the period.
    bool busiest = false;
    // How long its minutes on all the days are, against the most an hour
    // of the period has on them; and how strong its minutes on each day
    // are, against the most one hour has on one day, Monday's first.
    double length = 0;
    QVector<double> strengths = QVector<double>(7);
};

// The length of something beside the one with the most minutes: its
// minutes as a share of the most, 1 for the most itself, and 0 where the
// most is 0, as where nothing has any minutes. Every length the stats give
// is measured with this.
double lengthOf(double minutes, double most);

// What a chart of a period and the sparks of its rows show, for the room
// they have, as Summary::inSight() works it out: whoever draws them is left
// with the pixels.
struct InSight {
    // A bar of the chart, one of the period's: how long it is, its minutes
    // against the most minutes one of the chart's bars has, and whether it
    // is the tallest of them, the latest of those with that most. None is
    // the tallest where no bar has any minutes. And which of the period's
    // bars it is: its place among them as Summary::bars has them, the
    // earliest's being 0.
    struct Bar : Stats::Bar {
        double length = 0;
        bool tallest = false;
        int place = 0;
    };
    // The chart's bars: the latest of the period's, as many as it has room
    // for, the earliest first.
    QVector<Bar> bars;
    // What those bars have on average, as a length against the same most:
    // where the line across them stands.
    double averageLength = 0;
    // How many bars a spark has, the latest of the period's: as many as it
    // has room for, and never more than the chart. And the most minutes a
    // group has in one of those bars.
    int sparkBars = 0, sparkMost = 0;
    // A spark, of a group's or a task's minutes in each bar of the period
    // as Group::bars and TaskTotal::bars have them: the lengths of those in
    // its bars, the earliest first. Every spark is measured against that
    // one most, a task's as well, so the sparks of all the rows can be held
    // against each other.
    QVector<double> spark(const QVector<int> &minutesInEachBar) const;
};

struct Summary {
    int sessions = 0, minutes = 0;
    QVector<Bar> bars;
    // Whether each bar has the name of its day under it: the last seven
    // days' bars do, each of their days a day of the week once, and the
    // others are too many for that. The page has an hour's day by it too:
    // the one day where the bars are named, and every such day where not.
    bool barsNamed = false;
    // How many of the period's bars had any focus, and how many bars the
    // period has. Both count every bar of the period, however many of them
    // a chart has room for: they are what the line over the chart says.
    int barsWithFocus = 0, barsInPeriod = 0;
    QVector<Group> groups;
    // The minutes of the period before this one: the seven days before the
    // last seven, and the thirty before the last thirty. Nothing comes
    // before all time, which has 0.
    int before = 0;
    // The day of the earliest session in the history, which all time begins
    // with; none in a history with no session.
    QDate first;
    // The minutes a day the period has on average, as a whole number: its
    // minutes over its days, and for all time over the days from the
    // earliest session's day to today.
    int daily = 0;
    // The days in a row with a finished session, in the whole history
    // whatever the period: those that run up to today or, while today has
    // none yet, up to yesterday; and the most there have been in a row.
    // A day after today is in neither.
    int run = 0, longest = 0;
    // When the focus of the period was: the hours of a day that are shown,
    // the earliest first. Those from seven in the morning to eleven at
    // night are shown whatever the focus was. Where there was focus outside
    // them, so are the hours back to the earliest of it, from four in the
    // morning, and on to the latest, up to four the next morning.
    QVector<Hour> hours;
    // The two neighbouring hours with the most minutes between them: the
    // hour of the clock the first begins at, the earliest of pairs that
    // tie, and their minutes; -1 and 0 where no hour has any. They are
    // found among every hour of the day, shown or not, so the first may be
    // one that isn't, with no minutes before an hour that has them: then
    // only the second is marked among the hours.
    int busiestClock = -1, busiestMinutes = 0;
    // The task with the most minutes in the period, of any group: of those
    // that tie, the first as the groups and their tasks come. One with
    // neither an id nor a name where no session of the period has a task.
    TaskTotal top;
    // What those minutes are of the period's total, as a whole percent: the
    // share of a group. Shares are rounded, each on its own, so those of a
    // period need not add up to a hundred.
    int share(int minutes) const;
    // And the length of a row of those minutes: against the longest group
    // of the period, whose own is 1. A task's row is measured against the
    // longest group as well, as the groups' are, so a task of one group can
    // be held against a task of another.
    double length(int minutes) const;
    // What a chart with room for `room` bars shows of the period, and a
    // spark of a row with room for `sparkRoom`: the latest bars, as many as
    // there is room for. A room is a number of bars, never pixels; one of 0
    // was never given, and keeps every bar, for the chart and for the
    // sparks alike.
    InSight inSight(int room, int sparkRoom) const;
};
Summary summary(const QString &stateDirectory, Period period, qint64 now);

}  // namespace Stats
