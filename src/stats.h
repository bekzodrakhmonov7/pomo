#pragma once

#include <QDate>
#include <QString>

// The stats: the counts of finished focus sessions, added up from what a
// Pomo saved in its state directory. The history there has a line for every
// focus session that ran to its end, which the timer writes as the session
// finishes.
//
// Nothing else reads the history. All of it is read from files, so no Pomo
// needs to be open, and nothing here runs a program or goes on the network.
namespace Stats {

// The day a moment belongs to. A day turns over at four in the morning, so
// a session that runs past midnight still belongs to the evening.
QDate dayOf(qint64 ms);

// The sessions finished today, in the last seven days and ever, and the
// minutes of focus they add up to. A session counts for the day its end
// belongs to, and the last seven days are today and the six days before it.
// `now` is the present moment, as clock time. This is what `pomo stats`
// prints.
struct Counts { int today = 0, week = 0, all = 0; int todayMinutes = 0, weekMinutes = 0, allMinutes = 0; };
Counts counts(const QString &stateDirectory, qint64 now);

}  // namespace Stats
