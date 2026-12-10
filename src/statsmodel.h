#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QSet>

#include "backend.h"

// The stats as the window shows them, of one period at a time: its finished
// focus sessions and the minutes they add up to, and a row for each group
// the focus went to in it, the most minutes first. A row says what kind of
// group it is ("repository", "localTasks" or "noTask"), a repository's owner
// and name, the group's minutes, its share of the total as a whole percent,
// and how long its bar is, as the stats measure it: 1 for the row with the
// most minutes, and for the others as much less as they took less.
//
// A group can be opened: the rows of its tasks then stand under its own, the
// most minutes first. A task's row is of the kind "task", has the task's
// name, and its share and its bar are measured as the groups' are, against
// the period's total and the longest group. A group stays open while the
// stats change under it, a new period included, until it is closed.
//
// The chart has the latest of the period's bars, as many as it has room
// for, and a row's spark the latest of those, as many as a spark has room
// for: what its group or task took in each. The stats cut the bars, and
// measure them.
//
// Every day it hands over is noon of that day where the window is, which the
// view writes as it comes, and never has to parse. QML has a QDate as the
// start of its day in UTC, which west of UTC is the evening before.
//
// It follows the timer, which writes the history and owns the task list: a
// focus session that just finished is in the total and the rows at once.
class StatsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QVariantList periods READ periods CONSTANT)
    Q_PROPERTY(int period READ period WRITE setPeriod NOTIFY changed)
    Q_PROPERTY(int room READ room WRITE setRoom NOTIFY roomChanged)
    Q_PROPERTY(int sparkRoom READ sparkRoom WRITE setSparkRoom NOTIFY sparkRoomChanged)
    Q_PROPERTY(int sessions READ sessions NOTIFY changed)
    Q_PROPERTY(int minutes READ minutes NOTIFY changed)
    Q_PROPERTY(QVariantList bars READ bars NOTIFY barsChanged)
    Q_PROPERTY(double averageLength READ averageLength NOTIFY barsChanged)
    Q_PROPERTY(bool barsNamed READ barsNamed NOTIFY barsChanged)
    Q_PROPERTY(int barsWithFocus READ barsWithFocus NOTIFY changed)
    Q_PROPERTY(int barsInPeriod READ barsInPeriod NOTIFY changed)
    Q_PROPERTY(int before READ before NOTIFY changed)
    Q_PROPERTY(QDateTime first READ first NOTIFY changed)
    Q_PROPERTY(int daily READ daily NOTIFY changed)
    Q_PROPERTY(int run READ run NOTIFY changed)
    Q_PROPERTY(int longest READ longest NOTIFY changed)
    Q_PROPERTY(QVariantList hours READ hours NOTIFY changed)
    Q_PROPERTY(int busiestClock READ busiestClock NOTIFY changed)
    Q_PROPERTY(int busiestShare READ busiestShare NOTIFY changed)
    Q_PROPERTY(QVariantMap top READ top NOTIFY changed)

public:
    enum Role { KindRole = Qt::UserRole + 1, NameRole, MinutesRole, ShareRole, LengthRole, OpenRole, SparkRole };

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
    // The room the view has, in bars and never in pixels: how many bars its
    // chart has room for, and how many a spark of a row has. Both are 0
    // until a view gives them, and 0 keeps every bar. A new room cuts the
    // stats the model has anew: the chart's bars and the sparks for the
    // chart's, the sparks alone for a spark's. The rows stay as they are,
    // the history is not read again, and no day is made anew. A room of
    // less than none changes nothing.
    int room() const { return m_room; }
    void setRoom(int room);
    int sparkRoom() const { return m_sparkRoom; }
    void setSparkRoom(int room);

    // The total of the period.
    int sessions() const { return m_stats.sessions; }
    int minutes() const { return m_stats.minutes; }

    // How much was focused from day to day in the period: the bars its chart
    // has room for, the latest of the period's as the stats cut them, the
    // earliest first and today's last. Each has its first day and its last,
    // its sessions and their minutes, its length against the most minutes
    // one of them has, and whether it is the tallest, the latest of those
    // with that most. None is the tallest where no bar has any minutes.
    QVariantList bars() const { return m_bars; }
    // Where the line across those bars stands: what they have on average,
    // as a length against the same most.
    double averageLength() const { return m_inSight.averageLength; }
    // Whether each bar has the name of its day under it, as those of the
    // last seven days have, whose days are each a day of the week once.
    bool barsNamed() const { return m_stats.barsNamed; }
    // How many of the period's bars had any focus, and how many bars the
    // period has, as the stats count them: every bar of the period, however
    // many of them the chart has room for. The line over the chart says them.
    int barsWithFocus() const { return m_stats.barsWithFocus; }
    int barsInPeriod() const { return m_stats.barsInPeriod; }

    // The minutes of the period before, as many days as the chosen period
    // has: 0 for all time, which has none before it.
    int before() const { return m_stats.before; }
    // The day the history begins with; none while it has no session, a
    // time that isn't valid, which QML has as a date that is not a number.
    QDateTime first() const { return m_first; }
    // The minutes a day the period has on average.
    int daily() const { return m_stats.daily; }
    // The days in a row with a finished session up to today, or up to
    // yesterday while today has none yet, and the most there have been in
    // a row: of the whole history, whatever the period.
    int run() const { return m_stats.run; }
    int longest() const { return m_stats.longest; }
    // When the focus of the period was: the hours of a day that the stats
    // show, the earliest first, each with the hour of the clock it begins
    // at as "clock", as "minutes" its minutes on each day of the week,
    // Monday's first, as "busiest" whether it is one of the two busiest,
    // and as "length" and "strengths" how long it is on all the days and
    // how strong on each, as the stats measure them.
    QVariantList hours() const;
    // The two neighbouring hours with the most minutes between them: the
    // hour of the clock the first begins at, -1 where no hour has any, and
    // their share of the period's total.
    int busiestClock() const { return m_stats.busiestClock; }
    int busiestShare() const { return m_stats.share(m_stats.busiestMinutes); }
    // The task the period has the most minutes of, whatever its group: its
    // "name" and its "minutes". Empty where no session of the period has a
    // task.
    QVariantMap top() const;

    // What the group or the task of a row is known by while the rows change
    // places: a group by its kind and, for a repository, its owner and name,
    // and a task by its group and its own id. Empty for a row there isn't.
    // And the row that one is in, -1 for one that has none.
    Q_INVOKABLE QString keyAt(int row) const;
    Q_INVOKABLE int rowOf(const QString &key) const;

    // Opens the group of a row, or closes it where it is open. The row of
    // no task has no tasks to open, and a task's row is no group: those,
    // and a row there isn't, change nothing. The rows of the tasks come in
    // under the group's, or leave from under it: the rows above stay where
    // they are.
    Q_INVOKABLE void openOrClose(int row);
    // Closes every group.
    Q_INVOKABLE void closeAll();

    // Adds the stats up anew, for the moment it is now. The view asks for
    // this as it comes up, so they are of that moment at once: the timer
    // tells of a new day only at its next look at the clock.
    Q_INVOKABLE void refresh();

signals:
    void changed();
    // The bars in sight are others, and the line across them: with new
    // stats, and with a new room for the chart. refresh() emits both.
    void barsChanged();
    void roomChanged();
    void sparkRoomChanged();

private:
    // Cuts the stats in hand to the rooms: what of them is in sight, and the
    // chart's bars as QML is handed them, from every bar made with the
    // stats. refresh() does this as it makes the rows anew.
    void cutToTheRooms();
    // The same for a new room, and every row's spark said anew: the rows
    // stay the same rows.
    void cutAnew();
    // A row: a group, by its place among the groups of the stats, and for
    // a task's row the task's place among the group's tasks.
    struct Row { int group = 0, task = -1; };
    // The rows the groups and those of them that are open make.
    QVector<Row> rows() const;
    // The group a row is of, and its task: none for the group's own row.
    const Stats::Group &groupOf(const Row &row) const { return m_stats.groups.at(row.group); }
    const Stats::TaskTotal *taskOf(const Row &row) const {
        return row.task >= 0 ? &groupOf(row).tasks.at(row.task) : nullptr;
    }

    Backend *m_backend;
    int m_period = 0;
    int m_room = 0, m_sparkRoom = 0;
    // The stats as the timer last gave them, and what of them the rooms
    // have in sight.
    Stats::Summary m_stats;
    Stats::InSight m_inSight;
    // Every bar of the period and the day the history begins with, as QML
    // is handed them, made once with each new stats: noon of a day takes a
    // fifth of a millisecond to make in a zone with no daylight saving to
    // come, such as Phoenix or Tokyo. The bars in sight are taken from these,
    // each by the place the stats give it, so a new room makes no day anew.
    QVariantList m_everyBar;
    QDateTime m_first;
    // The bars in sight as QML is handed them, made with each cut: the view
    // reads them over and over.
    QVariantList m_bars;
    // The groups that are open, by what each is known by.
    QSet<QString> m_open;
    QVector<Row> m_rows;
};
