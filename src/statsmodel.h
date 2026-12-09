#pragma once

#include <QObject>

#include "backend.h"

// The stats as the window shows them: the finished focus sessions of the
// last seven days and the minutes they add up to.
//
// It follows the timer, which writes the history and owns the task list: a
// focus session that just finished is in the total at once.
class StatsModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(int sessions READ sessions NOTIFY changed)
    Q_PROPERTY(int minutes READ minutes NOTIFY changed)

public:
    explicit StatsModel(Backend *backend, QObject *parent = nullptr);

    // The total of the period.
    int sessions() const { return m_stats.sessions; }
    int minutes() const { return m_stats.minutes; }

signals:
    void changed();

private:
    void refresh();

    Backend *m_backend;
    // The stats as the timer last gave them.
    Stats::Summary m_stats;
};
