#include "alarm.h"

#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace {

// The alarm clock every freedesktop sound theme carries.
const char *const ThemeSound = "sounds/freedesktop/stereo/alarm-clock-elapsed.oga";

}  // namespace

Alarm::Alarm(Backend *backend, const QString &player, const QString &display, QObject *parent)
    : QObject(parent), m_backend(backend), m_settingsFile(backend->settingsFile()), m_program(player),
      m_display(display) {
    if (m_program.isEmpty() && m_display.isEmpty())
        m_display = QStandardPaths::findExecutable("omarchy-osd");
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

    // Minutes between rings of an alarm nobody answers; 0 rings once.
    bool number = false;
    const int minutes = setting("alarm/repeat").toInt(&number);
    m_again.setInterval(std::clamp(number ? minutes : 3, 0, 60) * 60000);
    connect(&m_again, &QTimer::timeout, this, [this] {
        if (!m_backend || !m_backend->waiting() || ++m_rings > m_times) {
            m_again.stop();
            return;
        }
        ring(m_phase);
    });

    connect(backend, &Backend::timeUp, this, &Alarm::timeUp);
    // Whoever touches the timer has heard it. The phase changes before its
    // time is called, so this never cuts off the ring that follows.
    connect(backend, &Backend::stateChanged, this, [this] {
        m_again.stop();
        stop();
    });
}

void Alarm::setRepeat(int everyMs, int times) {
    m_again.setInterval(everyMs);
    m_times = times;
}

// One value of the [alarm] section of pomo.conf, read each time, so a change
// there is the next one used. Read as the line stands rather than through
// QSettings, which takes a comma in a path for a list and a semicolon for
// the start of a comment.
QString Alarm::setting(const QString &key) const {
    QFile file(m_settingsFile);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString name = key.section('/', 1);
    bool inSection = false;
    QString found;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine(4096)).trimmed();
        if (line.startsWith('[')) {
            inSection = line.compare("[" + key.section('/', 0, 0) + "]", Qt::CaseInsensitive) == 0;
        } else if (inSection && line.section('=', 0, 0).trimmed() == name && line.contains('=')) {
            found = line.section('=', 1).trimmed();
            // QSettings quotes what it writes when it has to.
            if (found.size() >= 2 && found.startsWith('"') && found.endsWith('"'))
                found = found.mid(1, found.size() - 2).replace("\\\"", "\"").replace("\\\\", "\\");
        }
    }
    return found;
}

void Alarm::timeUp(int phase) {
    m_phase = phase;
    m_rings = 0;
    if (!m_enabled) {
        // Silent, but not unseen: over a fullscreen window too.
        if (!m_display.isEmpty())
            QProcess::startDetached(m_display, {"-m", phase == Backend::Focus ? tr("Time for a break") : tr("Time to focus"),
                                                "-d", "6000"});
        return;
    }
    ring(phase);
    if (m_again.interval() > 0)
        m_again.start();
}

Alarm::~Alarm() {
    m_player.disconnect(this);
    if (ringing()) {
        m_player.kill();
        m_player.waitForFinished(1000);
    }
}

QString Alarm::sound(int phase) const {
    QString file = phase == Backend::Focus ? QString() : setting("alarm/sound_break");
    if (file.isEmpty())
        file = setting("alarm/sound");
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

void Alarm::ring(int phase) {
    if (!m_enabled)
        return;
    if (ringing()) {
        m_stopped = true;
        m_player.kill();
        m_player.waitForFinished(1000);
    }
    const QString file = sound(phase);
    // How loud, from 0 to 100; unset, as loud as the player plays.
    QStringList arguments;
    bool number = false;
    const int volume = std::clamp(setting("alarm/volume").toInt(&number), 0, 100);
    if (number)
        arguments << (QFileInfo(m_program).fileName() == "paplay"
                          ? "--volume=" + QString::number(volume * 65536 / 100)
                          : "--volume=" + QString::number(volume / 100.0, 'f', 2));
    arguments << file;
    if (m_program.isEmpty()) {
        report(Missing, "pw-play");
    } else if (file.isEmpty() || !QFileInfo::exists(file)) {
        report(Missing, file.isEmpty() ? QFileInfo(ThemeSound).fileName() : file);
    } else {
        report(None);
        m_stopped = false;
        m_player.start(m_program, arguments);
    }
}

void Alarm::stop() {
    if (!ringing())
        return;
    m_stopped = true;
    m_player.terminate();
}
