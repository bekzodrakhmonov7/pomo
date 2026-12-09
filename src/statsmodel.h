#pragma once

#include <QAbstractListModel>

#include "backend.h"

// The stats as the window shows them: the finished focus sessions of the
// last seven days and the minutes they add up to, and a row for each group
// the focus went to in those days, the most minutes first. A row says what
// kind of group it is ("repository", "localTasks" or "noTask"), a
// repository's owner and name, the group's minutes, its share of the total
// as a whole percent, and how long its bar is: 1 for the row with the most
// minutes, and for the others as much less as they took less.
//
// It follows the timer, which writes the history and owns the task list: a
// focus session that just finished is in the total and the rows at once.
class StatsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int sessions READ sessions NOTIFY changed)
    Q_PROPERTY(int minutes READ minutes NOTIFY changed)

public:
    enum Role { KindRole = Qt::UserRole + 1, NameRole, MinutesRole, ShareRole, LengthRole };

    explicit StatsModel(Backend *backend, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The total of the period.
    int sessions() const { return m_stats.sessions; }
    int minutes() const { return m_stats.minutes; }

    // What the group of a row is known by while the rows change places: its
    // kind and, for a repository, its owner and name. Empty for a row there
    // isn't. And the row a group is in, -1 for one that has none.
    Q_INVOKABLE QString groupAt(int row) const;
    Q_INVOKABLE int rowOf(const QString &group) const;

    // Adds the stats up anew, for the moment it is now. The view asks for
    // this as it comes up: the timer tells of a new day only once it has
    // noticed one, which after a night with the lid closed can be a while.
    Q_INVOKABLE void refresh();

signals:
    void changed();

private:
    Backend *m_backend;
    // The stats as the timer last gave them.
    Stats::Summary m_stats;
};
