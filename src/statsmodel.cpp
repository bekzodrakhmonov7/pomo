#include "statsmodel.h"

#include <algorithm>

namespace {

// A group's kind as its row says it, and what the group is known by.
QString kindOf(const Stats::Group &group) {
    return group.kind == Stats::Group::Repository ? QStringLiteral("repository")
           : group.kind == Stats::Group::LocalTasks ? QStringLiteral("localTasks") : QStringLiteral("noTask");
}

QString keyOf(const Stats::Group &group) {
    return kindOf(group) + ':' + group.name;
}

// What a task of a group is known by: its id, and the name alone for one
// from before the task list that no task was added under.
QString keyOf(const Stats::Group &group, const Stats::TaskTotal &task) {
    return keyOf(group) + '/' + (task.id.isEmpty() ? "name:" + task.task : task.id);
}

// The periods a model has, in the order they are chosen in.
const QList<Stats::Period> Periods{Stats::LastSevenDays, Stats::LastThirtyDays, Stats::AllTime};

}  // namespace

StatsModel::StatsModel(Backend *backend, QObject *parent) : QAbstractListModel(parent), m_backend(backend) {
    connect(backend, &Backend::tasksChanged, this, &StatsModel::refresh);
    connect(backend, &Backend::dayTurned, this, &StatsModel::refresh);
    refresh();
}

int StatsModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant StatsModel::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    const Stats::Group &group = groupOf(row);
    const Stats::TaskTotal *task = taskOf(row);
    const int minutes = task ? task->minutes : group.minutes;
    switch (role) {
    case KindRole: return task ? QStringLiteral("task") : kindOf(group);
    case NameRole: return task ? task->task : group.name;
    case MinutesRole: return minutes;
    case ShareRole: return m_stats.share(minutes);
    case LengthRole: {
        // The groups come with the most minutes first, so the first one's
        // are what every bar is measured against, a task's as well.
        const int most = m_stats.groups.first().minutes;
        return most > 0 ? double(minutes) / most : 0.0;
    }
    case OpenRole: return !task && m_open.contains(keyOf(group));
    case SparkRole: {
        QVariantList spark;
        for (const int bar : task ? task->bars : group.bars)
            spark << bar;
        return spark;
    }
    default: return {};
    }
}

QHash<int, QByteArray> StatsModel::roleNames() const {
    return {{KindRole, "kind"}, {NameRole, "name"}, {MinutesRole, "minutes"}, {ShareRole, "share"},
            {LengthRole, "length"}, {OpenRole, "open"}, {SparkRole, "spark"}};
}

QVariantList StatsModel::periods() const {
    QVariantList days;
    for (const Stats::Period period : Periods)
        days << Stats::daysOf(period);
    return days;
}

QVariantList StatsModel::bars() const {
    QVariantList bars;
    for (int place = 0; place < m_stats.bars.size(); ++place) {
        const Stats::Bar &bar = m_stats.bars.at(place);
        int mostOfAGroup = 0;
        for (const Stats::Group &group : m_stats.groups)
            mostOfAGroup = std::max(mostOfAGroup, group.bars.value(place));
        bars << QVariantMap{{"begins", bar.begins.toString(Qt::ISODate)},
                            {"ends", bar.ends.toString(Qt::ISODate)},
                            {"sessions", bar.sessions},
                            {"minutes", bar.minutes},
                            {"mostOfAGroup", mostOfAGroup}};
    }
    return bars;
}

QString StatsModel::first() const {
    return m_stats.first.isValid() ? m_stats.first.toString(Qt::ISODate) : QString();
}

QVariantList StatsModel::hours() const {
    QVariantList hours;
    for (const Stats::Hour &hour : m_stats.hours) {
        QVariantList minutes;
        for (const int each : hour.minutes)
            minutes << each;
        hours << QVariantMap{{"clock", hour.clock}, {"minutes", minutes}};
    }
    return hours;
}

QVariantMap StatsModel::top() const {
    if (m_stats.top.id.isEmpty() && m_stats.top.task.isEmpty())
        return {};
    return {{"name", m_stats.top.task}, {"minutes", m_stats.top.minutes}};
}

void StatsModel::setPeriod(int period) {
    if (period == m_period || period < 0 || period >= Periods.size())
        return;
    m_period = period;
    refresh();
}

QString StatsModel::keyAt(int row) const {
    if (row < 0 || row >= m_rows.size())
        return {};
    const Row &at = m_rows.at(row);
    const Stats::TaskTotal *task = taskOf(at);
    return task ? keyOf(groupOf(at), *task) : keyOf(groupOf(at));
}

int StatsModel::rowOf(const QString &key) const {
    for (int row = 0; row < m_rows.size(); ++row)
        if (keyAt(row) == key)
            return row;
    return -1;
}

void StatsModel::openOrClose(int row) {
    if (row < 0 || row >= m_rows.size() || taskOf(m_rows.at(row)))
        return;
    const Row own = m_rows.at(row);
    const QString key = keyOf(groupOf(own));
    const int tasks = groupOf(own).tasks.size();
    if (tasks == 0)
        return;
    if (m_open.remove(key)) {
        beginRemoveRows({}, row + 1, row + tasks);
        m_rows.remove(row + 1, tasks);
        endRemoveRows();
    } else {
        m_open.insert(key);
        beginInsertRows({}, row + 1, row + tasks);
        for (int task = 0; task < tasks; ++task)
            m_rows.insert(row + 1 + task, Row{own.group, task});
        endInsertRows();
    }
    emit dataChanged(index(row), index(row), {OpenRole});
}

void StatsModel::closeAll() {
    if (m_open.isEmpty())
        return;
    beginResetModel();
    m_open.clear();
    m_rows = rows();
    endResetModel();
}

QVector<StatsModel::Row> StatsModel::rows() const {
    QVector<Row> rows;
    for (int group = 0; group < m_stats.groups.size(); ++group) {
        rows.append(Row{group, -1});
        const Stats::Group &of = m_stats.groups.at(group);
        if (m_open.contains(keyOf(of))) {
            for (int task = 0; task < of.tasks.size(); ++task)
                rows.append(Row{group, task});
        }
    }
    return rows;
}

void StatsModel::refresh() {
    beginResetModel();
    m_stats = m_backend->stats(Periods.at(m_period));
    m_rows = rows();
    endResetModel();
    emit changed();
}
