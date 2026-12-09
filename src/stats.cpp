#include "stats.h"

#include "tasklist.h"

#include <QDateTime>
#include <QFile>
#include <QList>
#include <algorithm>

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

}  // namespace

QDate Stats::dayOf(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).addSecs(-4 * 3600).date();
}

Stats::Counts Stats::counts(const QString &stateDirectory, qint64 now) {
    Counts counts;
    const QDate today = dayOf(now);
    for (const Session &session : sessionsIn(stateDirectory)) {
        const qint64 ago = dayOf(session.ended.toMSecsSinceEpoch()).daysTo(today);
        ++counts.all;
        counts.allMinutes += session.minutes;
        if (ago >= 0 && ago < 7) {
            ++counts.week;
            counts.weekMinutes += session.minutes;
        }
        if (ago == 0) {
            ++counts.today;
            counts.todayMinutes += session.minutes;
        }
    }
    return counts;
}

QVector<Stats::TaskTotal> Stats::byTask(const QString &stateDirectory) {
    return byTask(stateDirectory, TaskList(stateDirectory));
}

QVector<Stats::TaskTotal> Stats::byTask(const QString &stateDirectory, const TaskList &tasks) {
    QVector<TaskTotal> totals;
    int line = 0;
    for (const Session &session : sessionsIn(stateDirectory)) {
        // A session counts for the task of its id. One written before Pomo
        // kept a task list has a name and no id: it counts for the task that
        // name became, the local task that was added under it, and under
        // the name alone where there never was one.
        const bool nameAlone = session.id.isEmpty() && !session.name.isEmpty();
        const QString id = nameAlone ? tasks.addedUnder(session.name).id : session.id;
        auto it = std::find_if(totals.begin(), totals.end(), [&](const TaskTotal &t) {
            return t.id == id && (!id.isEmpty() || t.task == session.name);
        });
        if (it == totals.end())
            it = totals.insert(totals.end(), TaskTotal{id, session.name, 0, 0});
        it->task = session.name;
        ++it->sessions;
        it->minutes += session.minutes;
        it->latest = ++line;
    }
    // A task goes by the name it has now. One the list doesn't know keeps
    // the name its last session was written with.
    for (TaskTotal &total : totals) {
        const TaskList::Task task = tasks.task(total.id);
        if (!task.id.isEmpty())
            total.task = task.name;
    }
    std::stable_sort(totals.begin(), totals.end(),
                     [](const TaskTotal &a, const TaskTotal &b) { return a.minutes > b.minutes; });
    return totals;
}

QVector<Stats::Group> Stats::byRepository(const QString &stateDirectory) {
    const TaskList tasks(stateDirectory);
    QVector<Group> groups;
    for (const TaskTotal &total : byTask(stateDirectory, tasks)) {
        // An issue belongs to its repository: the one the task list has
        // for it, and where the list no longer knows the task, the one its
        // id is made of. Any other task belongs to the local tasks. The
        // sessions of no task have neither an id nor a name.
        const TaskList::Task task = tasks.task(total.id);
        const QString repository = task.id.isEmpty() ? TaskList::repositoryIn(total.id) : task.repository;
        Group group;
        if (!repository.isEmpty()) {
            group.kind = Group::Repository;
            group.name = repository;
        } else if (!total.id.isEmpty() || !total.task.isEmpty()) {
            group.kind = Group::LocalTasks;
        }
        auto it = std::find_if(groups.begin(), groups.end(), [&](const Group &known) {
            return known.kind == group.kind && known.name == group.name;
        });
        if (it == groups.end())
            it = groups.insert(groups.end(), group);
        it->sessions += total.sessions;
        it->minutes += total.minutes;
    }
    std::stable_sort(groups.begin(), groups.end(),
                     [](const Group &a, const Group &b) { return a.minutes > b.minutes; });
    return groups;
}
