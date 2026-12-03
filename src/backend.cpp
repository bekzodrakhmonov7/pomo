#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <cmath>

namespace {

// Desktop notifications go through notify-send, which Omarchy's notification
// daemon (mako) picks up. Reports failure so the window can say so.
bool sendNotification(const QString &title, const QString &body) {
    const QString notifySend = QStandardPaths::findExecutable("notify-send");
    if (notifySend.isEmpty())
        return false;
    return QProcess::startDetached(notifySend, {"--app-name=Pomo", "--icon=pomo", title, body});
}

}  // namespace

Backend::Backend(const QString &settingsFile, Clock clock, Notifier notifier, QObject *parent)
    : QObject(parent),
      m_settingsFile(settingsFile.isEmpty()
                         ? QDir::homePath() + "/.config/pomo/pomo.conf" : settingsFile),
      m_clock(clock ? clock : [] { return QDateTime::currentMSecsSinceEpoch(); }),
      m_notifier(notifier ? notifier : sendNotification) {
    QSettings settings(m_settingsFile, QSettings::IniFormat);
    const char *keys[] = {"focus", "short_break", "long_break"};
    for (int i = 0; i < 3; ++i) {
        const int minutes = settings.value(QString("minutes/") + keys[i], m_lengths[i] / 60000).toInt();
        m_lengths[i] = std::clamp(minutes, 1, 180) * 60000;
    }

    m_totalMs = m_remainingMs = m_lengths[Focus];

    m_ticker.setInterval(200);
    connect(&m_ticker, &QTimer::timeout, this, &Backend::tick);
}

QString Backend::phaseName() const {
    switch (m_phase) {
    case ShortBreak: return tr("Short break");
    case LongBreak: return tr("Long break");
    default: return tr("Focus");
    }
}

qint64 Backend::remainingMs() const {
    return m_running ? std::max<qint64>(0, m_endMs - m_clock()) : m_remainingMs;
}

// Whole seconds rounded up, so the display reads 25:00 at the start and
// reaches 0:00 only when the phase is actually over.
int Backend::remaining() const {
    return int((remainingMs() + 999) / 1000);
}

double Backend::progress() const {
    return m_totalMs > 0 ? 1.0 - double(remainingMs()) / double(m_totalMs) : 0.0;
}

void Backend::changed() {
    m_lastSecond = remaining();
    emit stateChanged();
    emit remainingChanged();
}

void Backend::toggle() {
    if (m_running) {
        m_remainingMs = remainingMs();
        m_running = false;
        m_ticker.stop();
    } else {
        m_endMs = m_clock() + m_remainingMs;
        m_running = true;
        m_ticker.start();
    }
    changed();
}

void Backend::tick() {
    if (!m_running)
        return;
    if (remainingMs() <= 0) {
        advance();
        return;
    }
    if (remaining() != m_lastSecond) {
        m_lastSecond = remaining();
        emit remainingChanged();
    }
}

// A phase ran out: count it, tell the user, and line up the next one paused,
// so a break never starts while nobody is at the desk.
void Backend::advance() {
    const Phase finished = m_phase;
    Phase next;
    if (finished == Focus) {
        ++m_completed;
        next = m_completed % CycleLength == 0 ? LongBreak : ShortBreak;
        const int minutes = m_lengths[next] / 60000;
        notify(next == LongBreak ? tr("Time for a long break") : tr("Time for a break"),
               tr("Focus session done. Take %n minutes off.", "", minutes));
    } else {
        next = Focus;
        notify(tr("Time to focus"), tr("Break's over. Press Space in Pomo to start."));
    }
    startPhase(next);
    emit phaseFinished(finished);
}

void Backend::startPhase(Phase phase) {
    m_phase = phase;
    m_running = false;
    m_ticker.stop();
    m_totalMs = m_remainingMs = m_lengths[phase];
    changed();
}

void Backend::notify(const QString &title, const QString &body) {
    const QString error = m_notifier(title, body)
        ? QString() : tr("Couldn't show a notification: notify-send is missing.");
    if (error != m_error) {
        m_error = error;
        emit errorChanged();
    }
}

void Backend::skip() {
    remember();
    // Skipping focus doesn't count it as done.
    if (m_phase == Focus)
        startPhase(m_completed % CycleLength == CycleLength - 1 ? LongBreak : ShortBreak);
    else
        startPhase(Focus);
}

void Backend::reset() {
    remember();
    startPhase(m_phase);
}

// Changes the length of the current kind of phase, keeping the time already
// spent, and remembers it for next time.
void Backend::adjust(int minutes) {
    const qint64 length = std::clamp<qint64>(m_lengths[m_phase] + qint64(minutes) * 60000, 60000, 180 * 60000);
    const qint64 delta = length - m_lengths[m_phase];
    if (delta == 0)
        return;
    remember();
    m_lengths[m_phase] = int(length);
    m_totalMs = length;
    // Never shorten past what's left: at least one second remains, so the
    // phase finishes through the normal path with its notification.
    if (m_running)
        m_endMs = std::max(m_endMs + delta, m_clock() + 1000);
    else
        m_remainingMs = std::max<qint64>(m_remainingMs + delta, 1000);
    saveLengths();
    changed();
}

void Backend::saveLengths() {
    // QSettings writes through a temporary file and renames it into place.
    QSettings settings(m_settingsFile, QSettings::IniFormat);
    settings.setValue("minutes/focus", m_lengths[Focus] / 60000);
    settings.setValue("minutes/short_break", m_lengths[ShortBreak] / 60000);
    settings.setValue("minutes/long_break", m_lengths[LongBreak] / 60000);
}

Backend::Snapshot Backend::snapshot() const {
    Snapshot s{m_phase, remainingMs(), m_totalMs, m_completed, m_running, {}};
    std::copy(std::begin(m_lengths), std::end(m_lengths), s.lengths);
    return s;
}

void Backend::restore(const Snapshot &s) {
    m_phase = s.phase;
    m_totalMs = s.totalMs;
    m_completed = s.completed;
    m_running = s.running;
    const bool lengthsChanged = !std::equal(std::begin(m_lengths), std::end(m_lengths), s.lengths);
    std::copy(s.lengths, s.lengths + 3, m_lengths);
    if (m_running) {
        m_endMs = m_clock() + s.remainingMs;
        m_ticker.start();
    } else {
        m_remainingMs = s.remainingMs;
        m_ticker.stop();
    }
    if (lengthsChanged)
        saveLengths();
    changed();
}

void Backend::remember() {
    m_undo.append(snapshot());
    if (m_undo.size() > 100)
        m_undo.removeFirst();
    m_redo.clear();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo.append(snapshot());
    restore(m_undo.takeLast());
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo.append(snapshot());
    restore(m_redo.takeLast());
}
