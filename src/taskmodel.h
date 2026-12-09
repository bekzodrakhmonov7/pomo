#pragma once

#include <QAbstractListModel>
#include <QVector>

class Backend;

// The task list as the window shows it: a row for each open task, in the
// order the timer works out, with the current task first. A row says the
// task's name, what marks it as one from elsewhere (an issue's repository and
// number; a local task has no mark), whether it is the current task, and what
// it has taken: its finished focus sessions and the minutes they add up to.
//
// It follows the timer, which owns the task list: a task that was just
// named, one that just became the current task, and a focus session that
// just finished are in the rows at once, and the rows in their new order.
class TaskModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { NameRole = Qt::UserRole + 1, MarkRole, CurrentRole, SessionsRole, MinutesRole };

    explicit TaskModel(Backend *backend, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_rows.size(); }
    // The id of the task in a row, empty for a row there isn't; and the row
    // a task is in, -1 for a task that is in none.
    Q_INVOKABLE QString idAt(int row) const;
    Q_INVOKABLE int rowOf(const QString &id) const;

signals:
    void countChanged();

private:
    struct Row {
        QString id, name, mark;
        bool current;
        int sessions, minutes;
    };

    void refresh();

    Backend *m_backend;
    QVector<Row> m_rows;
};
