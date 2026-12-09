#include "statsmodel.h"

StatsModel::StatsModel(Backend *backend, QObject *parent) : QObject(parent), m_backend(backend) {
    connect(backend, &Backend::tasksChanged, this, &StatsModel::refresh);
    refresh();
}

void StatsModel::refresh() {
    m_stats = m_backend->stats(Stats::LastSevenDays);
    emit changed();
}
