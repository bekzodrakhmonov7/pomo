#include "taskmodel.h"

#include "backend.h"

#include <algorithm>

TaskModel::TaskModel(Backend *backend, QObject *parent) : QAbstractListModel(parent), m_backend(backend) {
    connect(backend, &Backend::tasksChanged, this, &TaskModel::refresh);
    refresh();
}

int TaskModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant TaskModel::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case NameRole: return row.name;
    case MarkRole: return row.mark;
    case CurrentRole: return row.current;
    case SessionsRole: return row.sessions;
    case MinutesRole: return row.minutes;
    default: return {};
    }
}

QHash<int, QByteArray> TaskModel::roleNames() const {
    return {{NameRole, "name"}, {MarkRole, "mark"}, {CurrentRole, "current"}, {SessionsRole, "sessions"},
            {MinutesRole, "minutes"}};
}

QString TaskModel::idAt(int row) const {
    return row >= 0 && row < m_rows.size() ? m_rows.at(row).id : QString();
}

int TaskModel::rowOf(const QString &id) const {
    for (int row = 0; row < m_rows.size(); ++row)
        if (m_rows.at(row).id == id)
            return row;
    return -1;
}

void TaskModel::refresh() {
    QVector<Row> rows;
    for (const Backend::TaskRow &row : m_backend->taskRows())
        rows.append({row.task.id, row.task.name, row.task.mark(), row.current, row.sessions, row.minutes});

    // The same tasks in the same rows have at most something new to say,
    // and whoever shows them keeps the rows it has. Anything else is another
    // list of rows.
    const bool sameTasks = rows.size() == m_rows.size()
        && std::equal(rows.begin(), rows.end(), m_rows.begin(), [](const Row &a, const Row &b) { return a.id == b.id; });
    if (sameTasks) {
        m_rows = rows;
        if (!m_rows.isEmpty())
            emit dataChanged(index(0), index(m_rows.size() - 1));
        return;
    }
    const int before = m_rows.size();
    beginResetModel();
    m_rows = rows;
    endResetModel();
    if (m_rows.size() != before)
        emit countChanged();
}
