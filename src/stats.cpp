#include "stats.h"

#include <QDateTime>
#include <QFile>
#include <QList>
#include <algorithm>

QDate Stats::dayOf(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).addSecs(-4 * 3600).date();
}

Stats::Counts Stats::counts(const QString &stateDirectory, qint64 now) {
    Counts counts;
    QFile file(stateDirectory + "/history.log");
    if (!file.open(QIODevice::ReadOnly))
        return counts;
    const QDate today = dayOf(now);
    while (!file.atEnd()) {
        const QList<QByteArray> fields = file.readLine(1024).trimmed().split('\t');
        const QDateTime ended = QDateTime::fromString(QString::fromUtf8(fields.value(0)), Qt::ISODate);
        if (!ended.isValid())
            continue;
        const int minutes = std::clamp(fields.value(1).toInt(), 0, 180);
        const qint64 ago = dayOf(ended.toMSecsSinceEpoch()).daysTo(today);
        ++counts.all;
        counts.allMinutes += minutes;
        if (ago >= 0 && ago < 7) {
            ++counts.week;
            counts.weekMinutes += minutes;
        }
        if (ago == 0) {
            ++counts.today;
            counts.todayMinutes += minutes;
        }
    }
    return counts;
}
