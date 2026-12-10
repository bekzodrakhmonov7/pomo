#include "statsmodel.h"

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

// A day as the window is handed it: noon of that day where the window is,
// which is that day in every zone, also on one whose midnight daylight
// saving skips. A day that isn't valid is a time that isn't either.
QDateTime noonOf(const QDate &day) {
    return QDateTime(day, QTime(12, 0));
}

// The bars of those stats as the window is handed them: each with its days,
// its sessions and its minutes.
QVariantList barsOf(const Stats::Summary &stats) {
    QVariantList bars;
    for (const Stats::Bar &bar : stats.bars)
        bars << QVariantMap{{"begins", noonOf(bar.begins)},
                            {"ends", noonOf(bar.ends)},
                            {"sessions", bar.sessions},
                            {"minutes", bar.minutes}};
    return bars;
}

// The bars in sight as the window is handed them: of every bar of the
// period, as barsOf() made them with the stats, the latest, as many as the
// stats have in sight, each with its length and whether it is the tallest.
QVariantList barsInSight(const QVariantList &everyBar, const Stats::InSight &sight) {
    const qsizetype first = everyBar.size() - sight.bars.size();
    QVariantList bars;
    for (qsizetype bar = 0; bar < sight.bars.size(); ++bar) {
        QVariantMap shown = everyBar.at(first + bar).toMap();
        shown.insert("length", sight.bars.at(bar).length);
        shown.insert("tallest", sight.bars.at(bar).tallest);
        bars << shown;
    }
    return bars;
}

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
    case LengthRole: return m_stats.length(minutes);
    case OpenRole: return !task && m_open.contains(keyOf(group));
    case SparkRole: {
        QVariantList spark;
        for (const double length : m_inSight.spark(task ? task->bars : group.bars))
            spark << length;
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

QVariantList StatsModel::hours() const {
    QVariantList hours;
    for (const Stats::Hour &hour : m_stats.hours) {
        QVariantList minutes, strengths;
        for (const int each : hour.minutes)
            minutes << each;
        for (const double each : hour.strengths)
            strengths << each;
        hours << QVariantMap{{"clock", hour.clock}, {"minutes", minutes}, {"busiest", hour.busiest},
                             {"length", hour.length}, {"strengths", strengths}};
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

void StatsModel::setRoom(int room) {
    if (room == m_room || room < 0)
        return;
    m_room = room;
    cut();
    // The chart's bars are cut from those made with the stats.
    m_bars = barsInSight(m_everyBar, m_inSight);
    emit barsChanged();
    emit roomChanged();
}

void StatsModel::setSparkRoom(int room) {
    if (room == m_sparkRoom || room < 0)
        return;
    m_sparkRoom = room;
    cut();
    emit sparkRoomChanged();
}

void StatsModel::cut() {
    // The rows are the same rows, and only their sparks change.
    m_inSight = m_stats.inSight(m_room, m_sparkRoom);
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(m_rows.size() - 1), {SparkRole});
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
    m_inSight = m_stats.inSight(m_room, m_sparkRoom);
    m_everyBar = barsOf(m_stats);
    m_bars = barsInSight(m_everyBar, m_inSight);
    m_first = noonOf(m_stats.first);
    m_rows = rows();
    endResetModel();
    emit changed();
    emit barsChanged();
}
