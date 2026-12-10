#include "stats.h"

#include "tasklist.h"

#include <QDateTime>
#include <QFile>
#include <QList>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

// The hour of the clock a day begins at, in the morning.
const int DayTurns = 4;

// The length of something beside the one with the most minutes: its
// minutes as a share of the most, 1 for the most itself, and 0 where the
// most is 0, as where nothing has any minutes. Every length the stats give
// is measured with this.
double lengthOf(double minutes, double most) {
    return most > 0 ? minutes / most : 0;
}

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
        }, Stats::TaskTotal{id, session.name, 0, 0, 0, {}});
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

// The bars of a period, as Stats::Bar describes them, with the sessions and
// the minutes of those sessions, which are the period's; and the bar each of
// them is in, by its place among the bars.
struct Bars {
    QVector<Stats::Bar> bars;
    // A place for each of the sessions, in their order: -1 for one from a
    // day after today, written while the clock was set ahead, which is in
    // no bar.
    QVector<int> places;
};
Bars barsOf(Stats::Period period, const QVector<Session> &sessions, const QDate &today) {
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
    Bars bars;
    for (int bar = count - 1; bar >= 0; --bar)
        bars.bars.append(Stats::Bar{today.addDays(-bar * daysABar - (daysABar - 1)), today.addDays(-bar * daysABar)});
    for (int i = 0; i < sessions.size(); ++i) {
        const bool inOne = agos.at(i) >= 0 && agos.at(i) / daysABar < count;
        bars.places.append(inOne ? count - 1 - int(agos.at(i) / daysABar) : -1);
        if (inOne) {
            Stats::Bar &bar = bars.bars[bars.places.last()];
            ++bar.sessions;
            bar.minutes += sessions.at(i).minutes;
        }
    }
    return bars;
}

// The minutes each group and each of its tasks have in each bar, added to
// the groups of a period: those of the sessions of the bar, grouped as the
// period's are, so a session is of the same group and task in its bar as in
// the period.
void addBarsTo(QVector<Stats::Group> &groups, const Bars &bars, const QVector<Session> &sessions,
               const TaskList &tasks) {
    QVector<QVector<Session>> inBar(bars.bars.size());
    for (int i = 0; i < sessions.size(); ++i) {
        if (bars.places.at(i) >= 0)
            inBar[bars.places.at(i)].append(sessions.at(i));
    }
    for (Stats::Group &group : groups) {
        group.bars = QVector<int>(bars.bars.size());
        for (Stats::TaskTotal &task : group.tasks)
            task.bars = QVector<int>(bars.bars.size());
    }
    for (int bar = 0; bar < inBar.size(); ++bar) {
        for (const Stats::Group &its : byRepositoryOf(inBar.at(bar), tasks)) {
            const auto group = std::find_if(groups.begin(), groups.end(), [&](const Stats::Group &known) {
                return known.kind == its.kind && known.name == its.name;
            });
            if (group == groups.end())
                continue;
            group->bars[bar] = its.minutes;
            // A task is known by its id, and one from before the task list
            // that no task was added under by its name alone.
            for (const Stats::TaskTotal &total : its.tasks) {
                const auto task = std::find_if(group->tasks.begin(), group->tasks.end(), [&](const Stats::TaskTotal &known) {
                    return known.id == total.id && (!total.id.isEmpty() || known.task == total.task);
                });
                if (task != group->tasks.end())
                    task->bars[bar] = total.minutes;
            }
        }
    }
}

// The hours of a day, as Stats::Hour describes them, with the minutes of
// those sessions in each: all twenty-four, from the one that begins at four
// in the morning.
QVector<Stats::Hour> hoursOf(const QVector<Session> &sessions) {
    // Seconds first, since a session ends on a second of its own, and each
    // hour's minutes are rounded once they are all in.
    QVector<QVector<qint64>> seconds(24, QVector<qint64>(7));
    for (const Session &session : sessions) {
        QDateTime from = session.ended.addSecs(-60LL * session.minutes);
        while (from < session.ended) {
            // Up to the end of the hour of the clock it is in, or of the
            // session where that comes first.
            const QDateTime next = QDateTime(from.date(), QTime(from.time().hour(), 0)).addSecs(3600);
            if (next <= from)
                break;
            const QDateTime to = std::min(next, session.ended);
            const QDate day = Stats::dayOf(from.toMSecsSinceEpoch());
            seconds[(from.time().hour() + 24 - DayTurns) % 24][day.dayOfWeek() - 1] += from.secsTo(to);
            from = to;
        }
    }
    QVector<Stats::Hour> hours;
    for (int place = 0; place < 24; ++place) {
        Stats::Hour hour;
        hour.clock = (place + DayTurns) % 24;
        for (int weekday = 0; weekday < 7; ++weekday)
            hour.minutes[weekday] = int((seconds.at(place).at(weekday) + 30) / 60);
        hours.append(hour);
    }
    return hours;
}

// The minutes of an hour on all the days of the week.
int minutesOf(const Stats::Hour &hour) {
    return std::accumulate(hour.minutes.begin(), hour.minutes.end(), 0);
}

// The hours that are shown whatever the focus was, by their place among the
// hours of a day: from the one that begins at seven in the morning to the
// one that ends at eleven at night.
const int Morning = 7 - DayTurns, Night = 22 - DayTurns;

// When the focus of those sessions was, added to the stats of their period
// as Stats::Summary has it: the hours shown, each marked and measured, and
// the busiest two.
void addHoursTo(Stats::Summary &summary, const QVector<Session> &sessions) {
    QVector<Stats::Hour> hours = hoursOf(sessions);

    // The busiest two are found among every hour of the day, and only then
    // are the hours that aren't shown left out: the first of the two may be
    // one of those, with no minutes of its own before an hour that has
    // them. Of pairs that tie, the earliest.
    int busiest = -1;
    for (int place = 0; place + 1 < hours.size(); ++place) {
        const int pair = minutesOf(hours.at(place)) + minutesOf(hours.at(place + 1));
        if (pair > summary.busiestMinutes) {
            busiest = place;
            summary.busiestMinutes = pair;
        }
    }
    if (busiest >= 0) {
        summary.busiestClock = hours.at(busiest).clock;
        hours[busiest].busiest = true;
        hours[busiest + 1].busiest = true;
    }

    // Each hour against the most an hour has on all the days, and on each
    // day against the most one hour has on one day.
    int mostInAnHour = 0, mostInADay = 0;
    for (const Stats::Hour &hour : hours) {
        mostInAnHour = std::max(mostInAnHour, minutesOf(hour));
        mostInADay = std::max(mostInADay, *std::max_element(hour.minutes.begin(), hour.minutes.end()));
    }
    for (Stats::Hour &hour : hours) {
        hour.length = lengthOf(minutesOf(hour), mostInAnHour);
        for (int weekday = 0; weekday < 7; ++weekday)
            hour.strengths[weekday] = lengthOf(hour.minutes.at(weekday), mostInADay);
    }

    // Seven to eleven, and back to the earliest hour and on to the latest
    // that had focus, with every hour between.
    int first = Morning, last = Night;
    for (int place = 0; place < hours.size(); ++place) {
        if (minutesOf(hours.at(place)) > 0) {
            first = std::min(first, place);
            last = std::max(last, place);
        }
    }
    summary.hours = hours.mid(first, last - first + 1);
}

// How many days in a row have a session, of those days, counting back from
// the last one. Days by their number, as QDate::toJulianDay() has them.
int inARow(const QSet<qint64> &days, qint64 last) {
    int run = 0;
    while (days.contains(last - run))
        ++run;
    return run;
}

}  // namespace

QDate Stats::dayOf(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).addSecs(-DayTurns * 3600).date();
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

double Stats::Summary::length(int of) const {
    // The groups come with the most minutes first, so the first one's are
    // what every row is measured against, a task's as well.
    return lengthOf(of, groups.isEmpty() ? 0 : groups.first().minutes);
}

Stats::InSight Stats::Summary::inSight(int room, int sparkRoom) const {
    // How many of the latest of some bars there is room for. A room of 0
    // was never given, and keeps them all.
    const auto latest = [](int bars, int room) { return room > 0 ? std::min(bars, room) : bars; };
    // How many bars the chart has: the latest of the period's, as many as
    // its room has. A spark has the latest of the chart's.
    const int chartBars = latest(int(bars.size()), room);
    InSight sight;
    // The chart's bars are measured against the most minutes one of them
    // has, and so is what they have on average. Each says which of the
    // period's bars it is.
    const int first = int(bars.size()) - chartBars;
    int most = 0, sum = 0;
    for (int place = first; place < bars.size(); ++place) {
        most = std::max(most, bars.at(place).minutes);
        sum += bars.at(place).minutes;
    }
    for (int place = first; place < bars.size(); ++place)
        sight.bars.append(InSight::Bar{bars.at(place), lengthOf(bars.at(place).minutes, most), false, place});
    // The tallest is the latest of those with the most, and none is where
    // no bar has any minutes.
    const auto tallest = std::find_if(sight.bars.rbegin(), sight.bars.rend(),
                                      [&](const InSight::Bar &bar) { return bar.minutes == most; });
    if (most > 0 && tallest != sight.bars.rend())
        tallest->tallest = true;
    if (chartBars > 0)
        sight.averageLength = lengthOf(double(sum) / chartBars, most);
    sight.sparkBars = latest(chartBars, sparkRoom);
    // The most a group has in one of the spark's bars, which no task of it
    // has more than.
    for (const Group &group : groups)
        for (qsizetype bar = bars.size() - sight.sparkBars; bar < bars.size(); ++bar)
            sight.sparkMost = std::max(sight.sparkMost, group.bars.value(bar));
    return sight;
}

QVector<double> Stats::InSight::spark(const QVector<int> &minutesInEachBar) const {
    QVector<double> lengths;
    for (const int minutes : minutesInEachBar.mid(std::max<qsizetype>(0, minutesInEachBar.size() - sparkBars)))
        lengths << lengthOf(minutes, sparkMost);
    return lengths;
}

Stats::Summary Stats::summary(const QString &stateDirectory, Period period, qint64 now) {
    // The sessions of the period first: the total, the bars, the hours and
    // the groups are all added up from those, so they are of the same days.
    const QDate today = dayOf(now);
    const QVector<Session> history = sessionsIn(stateDirectory);
    const QVector<Session> sessions = inPeriod(period, history, today);
    const TaskList tasks(stateDirectory);
    Summary summary;
    summary.sessions = sessions.size();
    summary.minutes = minutesOf(sessions);
    const Bars bars = barsOf(period, sessions, today);
    summary.bars = bars.bars;
    summary.barsNamed = period == LastSevenDays;
    summary.barsInPeriod = summary.bars.size();
    summary.barsWithFocus = int(std::count_if(summary.bars.begin(), summary.bars.end(),
                                              [](const Bar &bar) { return bar.minutes > 0; }));
    summary.groups = byRepositoryOf(sessions, tasks);
    addBarsTo(summary.groups, bars, sessions, tasks);
    addHoursTo(summary, sessions);

    // The period before is as many days, ending the day before this one's
    // first.
    const int days = daysOf(period);
    if (period != AllTime)
        summary.before = minutesOf(inTheLast(2 * days, history, today)) - summary.minutes;

    // The days with a session, up to today, and the earliest of all.
    QSet<qint64> active;
    for (const Session &session : history) {
        const QDate day = dayOf(session.ended.toMSecsSinceEpoch());
        if (!summary.first.isValid() || day < summary.first)
            summary.first = day;
        if (day <= today)
            active.insert(day.toJulianDay());
    }
    const qint64 last = today.toJulianDay() - (active.contains(today.toJulianDay()) ? 0 : 1);
    summary.run = inARow(active, last);
    for (const qint64 day : active)
        summary.longest = std::max(summary.longest, active.contains(day + 1) ? 0 : inARow(active, day));

    // All time is as many days as there are from the earliest session's to
    // today, and at least the one.
    const qint64 over = period == AllTime ? std::max<qint64>(1, summary.first.isValid() ? summary.first.daysTo(today) + 1 : 1)
                                          : days;
    summary.daily = int(std::lround(double(summary.minutes) / over));

    bool found = false;
    for (const Group &group : summary.groups) {
        for (const TaskTotal &task : group.tasks) {
            if (!found || task.minutes > summary.top.minutes)
                summary.top = task;
            found = true;
        }
    }
    return summary;
}
