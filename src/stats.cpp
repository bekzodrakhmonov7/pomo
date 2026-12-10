#include "stats.h"

#include "tasklist.h"

#include <QDateTime>
#include <QFile>
#include <QList>
#include <algorithm>
#include <cmath>

namespace {

// A finished focus session, as its line of the history has it: when it
// ended, how many minutes it was, and the name and the id of its task. A
// session of no task has neither, and one written before Pomo kept a task
// list has a name and no id.
struct Session {
    QDateTime ended;
    int minutes = 0;
    QString name, id;
};

// The sessions in the history of that state directory, in the order of its
// lines, which is the order they finished in. A line that is no session is
// left out, and a history that isn't there has none.
QVector<Session> sessionsIn(const QString &stateDirectory) {
    QVector<Session> sessions;
    QFile file(stateDirectory + "/history.log");
    if (!file.open(QIODevice::ReadOnly))
        return sessions;
    while (!file.atEnd()) {
        const QList<QByteArray> fields = file.readLine(1024).trimmed().split('\t');
        Session session;
        session.ended = QDateTime::fromString(QString::fromUtf8(fields.value(0)), Qt::ISODate);
        if (!session.ended.isValid())
            continue;
        session.minutes = std::clamp(fields.value(1).toInt(), 0, 180);
        session.name = TaskList::tidy(QString::fromUtf8(fields.value(2)));
        session.id = QString::fromUtf8(fields.value(3)).trimmed();
        sessions.append(session);
    }
    return sessions;
}

// Those of the sessions that are in the days that end with today: today and
// as many days before it as make that number. A session counts for the day
// its end belongs to. One from a day after today, written while the clock
// was set ahead, is in none of them.
QVector<Session> inTheLast(int days, const QVector<Session> &sessions, const QDate &today) {
    QVector<Session> in;
    for (const Session &session : sessions) {
        const qint64 ago = Stats::dayOf(session.ended.toMSecsSinceEpoch()).daysTo(today);
        if (ago >= 0 && ago < days)
            in.append(session);
    }
    return in;
}

// Those in a period that ends with today. All time has every session, also
// one from a day after today.
QVector<Session> inPeriod(Stats::Period period, const QVector<Session> &sessions, const QDate &today) {
    return period == Stats::AllTime ? sessions : inTheLast(Stats::daysOf(period), sessions, today);
}

// The minutes those sessions add up to.
int minutesOf(const QVector<Session> &sessions) {
    int minutes = 0;
    for (const Session &session : sessions)
        minutes += session.minutes;
    return minutes;
}

// The entry of a list that `same` picks out, added at the end as `fresh`
// where there is none yet.
template <typename T, typename Same>
T &entryOf(QVector<T> &list, Same same, const T &fresh) {
    const auto it = std::find_if(list.begin(), list.end(), same);
    return it != list.end() ? *it : *list.insert(list.end(), fresh);
}

// Puts totals in order, the most minutes first. Those of as many minutes
// stay in the order they had.
template <typename T>
void mostMinutesFirst(QVector<T> &totals) {
    std::stable_sort(totals.begin(), totals.end(), [](const T &a, const T &b) { return a.minutes > b.minutes; });
}

// Those sessions added up by task, as Stats::byTask() describes it. `latest`
// counts the sessions it is given.
QVector<Stats::TaskTotal> byTaskOf(const QVector<Session> &sessions, const TaskList &tasks) {
    QVector<Stats::TaskTotal> totals;
    int line = 0;
    for (const Session &session : sessions) {
        // A session counts for the task of its id. One written before Pomo
        // kept a task list has a name and no id: it counts for the task that
        // name became, the local task that was added under it, and under
        // the name alone where there never was one.
        const bool nameAlone = session.id.isEmpty() && !session.name.isEmpty();
        const QString id = nameAlone ? tasks.addedUnder(session.name).id : session.id;
        Stats::TaskTotal &total = entryOf(totals, [&](const Stats::TaskTotal &t) {
            return t.id == id && (!id.isEmpty() || t.task == session.name);
        }, Stats::TaskTotal{id, session.name, 0, 0});
        total.task = session.name;
        ++total.sessions;
        total.minutes += session.minutes;
        total.latest = ++line;
    }
    // A task goes by the name it has now. One the list doesn't know keeps
    // the name its last session was written with.
    for (Stats::TaskTotal &total : totals) {
        const TaskList::Task task = tasks.task(total.id);
        if (!task.id.isEmpty())
            total.task = task.name;
    }
    mostMinutesFirst(totals);
    return totals;
}

// Those sessions added up by repository, as Stats::byRepository() describes
// it. The groups are made from the stats by task, so which task a session
// is of is decided in one place.
QVector<Stats::Group> byRepositoryOf(const QVector<Session> &sessions, const TaskList &tasks) {
    QVector<Stats::Group> groups;
    for (const Stats::TaskTotal &total : byTaskOf(sessions, tasks)) {
        // An issue belongs to its repository: the one the task list has
        // for it, and where the list no longer knows the task, the one its
        // id is made of. Any other task belongs to the local tasks. The
        // sessions of no task have neither an id nor a name.
        const TaskList::Task task = tasks.task(total.id);
        const QString repository = task.id.isEmpty() ? TaskList::repositoryIn(total.id) : task.repository;
        Stats::Group group;
        if (!repository.isEmpty()) {
            group.kind = Stats::Group::Repository;
            group.name = repository;
        } else if (!total.id.isEmpty() || !total.task.isEmpty()) {
            group.kind = Stats::Group::LocalTasks;
        }
        Stats::Group &entry = entryOf(groups, [&](const Stats::Group &known) {
            return known.kind == group.kind && known.name == group.name;
        }, group);
        entry.sessions += total.sessions;
        entry.minutes += total.minutes;
        // The stats by task come with the most minutes first, and so do the
        // tasks of a group.
        if (group.kind != Stats::Group::NoTask)
            entry.tasks.append(total);
    }
    mostMinutesFirst(groups);
    return groups;
}

// The bars of a period, as Stats::Bar describes them, with the minutes of
// those sessions, which are the period's.
QVector<Stats::Bar> barsOf(Stats::Period period, const QVector<Session> &sessions, const QDate &today) {
    // How many days before today each session's day is.
    QVector<qint64> agos;
    for (const Session &session : sessions)
        agos.append(Stats::dayOf(session.ended.toMSecsSinceEpoch()).daysTo(today));
    // A bar is a day of the period, or for all time seven days, of which
    // there are as many as reach back to the earliest session's day, and
    // one where there is none.
    const int daysABar = period == Stats::AllTime ? 7 : 1;
    int count = Stats::daysOf(period);
    if (period == Stats::AllTime) {
        count = 1;
        for (const qint64 ago : agos)
            count = std::max(count, int(ago / daysABar) + 1);
    }
    QVector<Stats::Bar> bars;
    for (int bar = count - 1; bar >= 0; --bar)
        bars.append(Stats::Bar{today.addDays(-bar * daysABar - (daysABar - 1)), today.addDays(-bar * daysABar), 0});
    // A session from a day after today, written while the clock was set
    // ahead, is in no bar.
    for (int i = 0; i < sessions.size(); ++i) {
        if (agos.at(i) >= 0 && agos.at(i) / daysABar < count)
            bars[count - 1 - agos.at(i) / daysABar].minutes += sessions.at(i).minutes;
    }
    return bars;
}

}  // namespace

QDate Stats::dayOf(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).addSecs(-4 * 3600).date();
}

int Stats::daysOf(Period period) {
    switch (period) {
    case LastSevenDays: return 7;
    case LastThirtyDays: return 30;
    case AllTime: break;
    }
    return 0;
}

Stats::Counts Stats::counts(const QString &stateDirectory, qint64 now) {
    // The last seven days and all time are the sessions of those periods,
    // as the stats view has them.
    const QDate today = dayOf(now);
    const QVector<Session> all = inPeriod(AllTime, sessionsIn(stateDirectory), today);
    const QVector<Session> week = inPeriod(LastSevenDays, all, today), todays = inTheLast(1, all, today);
    return {int(todays.size()), int(week.size()), int(all.size()), minutesOf(todays), minutesOf(week), minutesOf(all)};
}

QVector<Stats::TaskTotal> Stats::byTask(const QString &stateDirectory) {
    return byTask(stateDirectory, TaskList(stateDirectory));
}

QVector<Stats::TaskTotal> Stats::byTask(const QString &stateDirectory, const TaskList &tasks) {
    return byTaskOf(sessionsIn(stateDirectory), tasks);
}

QVector<Stats::Group> Stats::byRepository(const QString &stateDirectory) {
    return byRepositoryOf(sessionsIn(stateDirectory), TaskList(stateDirectory));
}

int Stats::Summary::share(int of) const {
    return minutes > 0 ? int(std::lround(100.0 * of / minutes)) : 0;
}

Stats::Summary Stats::summary(const QString &stateDirectory, Period period, qint64 now) {
    // The sessions of the period first: the total and the groups are both
    // added up from those, so they are of the same days.
    const QDate today = dayOf(now);
    const QVector<Session> sessions = inPeriod(period, sessionsIn(stateDirectory), today);
    Summary summary;
    summary.sessions = sessions.size();
    summary.minutes = minutesOf(sessions);
    summary.bars = barsOf(period, sessions, today);
    summary.groups = byRepositoryOf(sessions, TaskList(stateDirectory));
    return summary;
}
