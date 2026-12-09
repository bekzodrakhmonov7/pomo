#include "statsmodel.h"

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
    case KindRole:
        return group.kind == Stats::Group::Repository ? QStringLiteral("repository")
               : group.kind == Stats::Group::LocalTasks ? QStringLiteral("localTasks") : QStringLiteral("noTask");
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

void StatsModel::refresh() {
    beginResetModel();
    m_stats = m_backend->stats(Stats::LastSevenDays);
    endResetModel();
    emit changed();
}
