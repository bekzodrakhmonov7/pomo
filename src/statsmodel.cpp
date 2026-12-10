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

// The periods a model has, in the order they are chosen in.
const QList<Stats::Period> Periods{Stats::LastSevenDays, Stats::LastThirtyDays, Stats::AllTime};

}  // namespace

StatsModel::StatsModel(Backend *backend, QObject *parent) : QAbstractListModel(parent), m_backend(backend) {
    connect(backend, &Backend::tasksChanged, this, &StatsModel::refresh);
    connect(backend, &Backend::dayTurned, this, &StatsModel::refresh);
    refresh();
}

int StatsModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_stats.groups.size();
}

QVariant StatsModel::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_stats.groups.size())
        return {};
    const Stats::Group &group = m_stats.groups.at(index.row());
    switch (role) {
    case KindRole: return kindOf(group);
    case NameRole: return group.name;
    case MinutesRole: return group.minutes;
    case ShareRole: return m_stats.share(group.minutes);
    case LengthRole: {
        // The groups come with the most minutes first, so the first one's
        // are what every bar is measured against.
        const int most = m_stats.groups.first().minutes;
        return most > 0 ? double(group.minutes) / most : 0.0;
    }
    default: return {};
    }
}

QHash<int, QByteArray> StatsModel::roleNames() const {
    return {{KindRole, "kind"}, {NameRole, "name"}, {MinutesRole, "minutes"}, {ShareRole, "share"},
            {LengthRole, "length"}};
}

QVariantList StatsModel::periods() const {
    QVariantList days;
    for (const Stats::Period period : Periods)
        days << Stats::daysOf(period);
    return days;
}

QVariantList StatsModel::bars() const {
    int most = 0;
    for (const Stats::Bar &bar : m_stats.bars)
        most = std::max(most, bar.minutes);
    QVariantList bars;
    for (const Stats::Bar &bar : m_stats.bars) {
        bars << QVariantMap{{"begins", bar.begins.toString(Qt::ISODate)},
                            {"ends", bar.ends.toString(Qt::ISODate)},
                            {"minutes", bar.minutes},
                            {"length", most > 0 ? double(bar.minutes) / most : 0.0}};
    }
    return bars;
}

void StatsModel::setPeriod(int period) {
    if (period == m_period || period < 0 || period >= Periods.size())
        return;
    m_period = period;
    refresh();
}

QString StatsModel::groupAt(int row) const {
    return row >= 0 && row < m_stats.groups.size() ? keyOf(m_stats.groups.at(row)) : QString();
}

int StatsModel::rowOf(const QString &group) const {
    for (int row = 0; row < m_stats.groups.size(); ++row)
        if (keyOf(m_stats.groups.at(row)) == group)
            return row;
    return -1;
}

void StatsModel::refresh() {
    beginResetModel();
    m_stats = m_backend->stats(Periods.at(m_period));
    endResetModel();
    emit changed();
}
