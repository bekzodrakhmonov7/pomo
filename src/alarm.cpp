#include "alarm.h"

#include "backend.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace {

// The alarm clock every freedesktop sound theme carries.
const char *const ThemeSound = "sounds/freedesktop/stereo/alarm-clock-elapsed.oga";

}  // namespace

Alarm::Alarm(Backend *backend, const QString &player, QObject *parent)
    : QObject(parent), m_settingsFile(backend->settingsFile()), m_program(player) {
    if (m_program.isEmpty())
        m_program = QStandardPaths::findExecutable("pw-play");
    if (m_program.isEmpty())
        m_program = QStandardPaths::findExecutable("paplay");

    m_enabled = QSettings(m_settingsFile, QSettings::IniFormat).value("alarm/enabled", true).toBool();

    // Nothing reads what the player prints, so it isn't kept.
    m_player.setStandardOutputFile(QProcess::nullDevice());
    m_player.setStandardErrorFile(QProcess::nullDevice());
    connect(&m_player, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            report(Missing, QFileInfo(m_program).fileName());
    });
    connect(&m_player, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        // Cut short on purpose is not a failure.
        if (!m_stopped && (status != QProcess::NormalExit || code != 0))
            report(Failed, QFileInfo(m_program).fileName());
    });

    connect(backend, &Backend::timeUp, this, &Alarm::ring);
    // Whoever touches the timer has heard it.
    connect(backend, &Backend::stateChanged, this, &Alarm::stop);
}

Alarm::~Alarm() {
    m_player.disconnect(this);
    if (ringing()) {
        m_player.kill();
        m_player.waitForFinished(1000);
    }
}

QString Alarm::sound() const {
    // Read each time, so a sound picked in pomo.conf is the next one heard.
    QString file = QSettings(m_settingsFile, QSettings::IniFormat).value("alarm/sound").toString();
    if (file.startsWith("~/"))
        file = QDir::homePath() + file.mid(1);
    return file.isEmpty() ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, ThemeSound) : file;
}

QString Alarm::error() const {
    switch (m_trouble) {
    case Missing: return tr("Couldn't ring the alarm: %1 is missing.").arg(m_what);
    case Failed: return tr("Couldn't ring the alarm: %1 couldn't play the sound.").arg(m_what);
    default: return {};
    }
}

void Alarm::report(Trouble trouble, const QString &what) {
    if (trouble == m_trouble && what == m_what)
        return;
    m_trouble = trouble;
    m_what = what;
    emit changed();
}

void Alarm::toggle() {
    setEnabled(!m_enabled);
}

void Alarm::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    QSettings(m_settingsFile, QSettings::IniFormat).setValue("alarm/enabled", m_enabled);
    stop();
    // An alarm that is off has nothing left to complain about.
    m_trouble = None;
    emit changed();
}

void Alarm::ring() {
    if (!m_enabled)
        return;
    if (ringing()) {
        m_stopped = true;
        m_player.kill();
        m_player.waitForFinished(1000);
    }
    const QString file = sound();
    if (m_program.isEmpty()) {
        report(Missing, "pw-play");
    } else if (file.isEmpty() || !QFileInfo::exists(file)) {
        report(Missing, file.isEmpty() ? QFileInfo(ThemeSound).fileName() : file);
    } else {
        report(None);
        m_stopped = false;
        m_player.start(m_program, {file});
    }
}

void Alarm::stop() {
    if (!ringing())
        return;
    m_stopped = true;
    m_player.terminate();
}
