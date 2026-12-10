#pragma once

#include <QAbstractListModel>

#include "backend.h"

// The stats as the window shows them, of one period at a time: its finished
// focus sessions and the minutes they add up to, and a row for each group
// the focus went to in it, the most minutes first. A row says what kind of
// group it is ("repository", "localTasks" or "noTask"), a repository's owner
// and name, the group's minutes, its share of the total as a whole percent,
// and how long its bar is: 1 for the row with the most minutes, and for the
// others as much less as they took less.
//
// It follows the timer, which writes the history and owns the task list: a
// focus session that just finished is in the total and the rows at once.
class StatsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QVariantList periods READ periods CONSTANT)
    Q_PROPERTY(int period READ period WRITE setPeriod NOTIFY changed)
    Q_PROPERTY(int sessions READ sessions NOTIFY changed)
    Q_PROPERTY(int minutes READ minutes NOTIFY changed)
    Q_PROPERTY(QVariantList bars READ bars NOTIFY changed)

public:
    enum Role { KindRole = Qt::UserRole + 1, NameRole, MinutesRole, ShareRole, LengthRole };

    explicit StatsModel(Backend *backend, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The periods there are, in the order they are chosen in, each as the
    // number of its days: 7, 30, and 0 for all time, which has no number.
    QVariantList periods() const;
    // The period the stats are of: its place among those. A new model has
    // the first, the last seven days. Another one has the stats added up
    // for it at once, and a place that no period has changes nothing.
    int period() const { return m_period; }
    void setPeriod(int period);

    // The total of the period.
    int sessions() const { return m_stats.sessions; }
    int minutes() const { return m_stats.minutes; }

    // How much was focused from day to day in the period: its bars, as the
    // stats give them, the first day's first and today's last. Each has its
    // first day and its last, as in "2026-03-10", its minutes, and how tall
    // it is: 1 for the bar with the most minutes, the others as much less
    // as they took less, and 0 for every bar where none took any.
    QVariantList bars() const;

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
    int m_period = 0;
    // The stats as the timer last gave them.
    Stats::Summary m_stats;
};
