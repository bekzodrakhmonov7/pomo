#include "quiet.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

Quiet::Quiet(Backend *backend, const QString &shell, QObject *parent)
    : QObject(parent),
      m_backend(backend),
      m_settingsFile(backend->settingsFile()),
      m_noteFile(QFileInfo(backend->stateFile()).absolutePath() + "/silenced"),
      m_shell(shell.isEmpty() ? QStandardPaths::findExecutable("omarchy-shell") : shell) {
    m_enabled = QSettings(m_settingsFile, QSettings::IniFormat).value("quiet/enabled", true).toBool();
    m_holding = m_applied = QFile::exists(m_noteFile);

    // A shell that hangs is given up on rather than waited for.
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(3000);
    connect(&m_timeout, &QTimer::timeout, &m_process, &QProcess::kill);
    m_process.setStandardErrorFile(QProcess::nullDevice());
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        // Nothing else follows a program that never started.
        if (error == QProcess::FailedToStart)
            answered(false);
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        answered(status == QProcess::NormalExit && code == 0,
                 QString::fromUtf8(m_process.readAllStandardOutput()).trimmed());
    });

    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        // Still on, and still not wanted: as if the timer had just changed.
        if (m_holding && !wanted())
            m_applied = true;
        sync();
    });

    connect(backend, &Backend::stateChanged, this, &Quiet::sync);
    // A notification sent while Do Not Disturb is still on would be silenced
    // with the rest, so the timer's own wait for it to lift.
    backend->setNotificationGate([this](std::function<void()> send) { afterwards(std::move(send)); });
    sync();
}

Quiet::~Quiet() {
    release();
    // Nothing the shell says from here on has anyone left to hear it.
    m_process.disconnect(this);
    if (m_backend)
        m_backend->setNotificationGate({});
}

bool Quiet::wanted() const {
    return m_enabled && m_backend && m_backend->running() && m_backend->phase() == Backend::Focus;
}

QString Quiet::error() const {
    switch (m_trouble) {
    case Silence: return tr("Couldn't silence notifications: the Omarchy shell didn't answer.");
    case Lift: return tr("Couldn't turn notifications back on: the Omarchy shell didn't answer.");
    default: return {};
    }
}

void Quiet::toggle() {
    setEnabled(!m_enabled);
}

void Quiet::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    QSettings(m_settingsFile, QSettings::IniFormat).setValue("quiet/enabled", m_enabled);
    // Switched off with nothing held, it has nothing left to complain
    // about. A Do Not Disturb it couldn't lift is tried again right away,
    // and stays reported until it is off.
    if (!m_enabled && !m_holding)
        m_trouble = None;
    if (m_holding && !wanted())
        m_applied = true;
    emit changed();
    sync();
}

void Quiet::afterwards(std::function<void()> then) {
    m_waiting.push_back(std::move(then));
    sync();
}

// Brings Do Not Disturb in line with the timer, one question to the shell at
// a time, then lets through whatever waited for that.
void Quiet::sync() {
    if (m_step != Idle)
        return;
    const bool want = wanted();
    if (want != m_applied && !m_releasing) {
        m_applied = want;
        if (want && !m_holding) {
            ask(Asking, {"notifications", "isDnd"});
            return;
        }
        if (!want && m_holding) {
            ask(Lifting, {"notifications", "setDnd", "off"});
            return;
        }
    }
    while (!m_waiting.empty()) {
        const auto waiting = std::move(m_waiting);
        m_waiting.clear();
        for (const auto &then : waiting)
            then();
    }
}

void Quiet::ask(Step step, const QStringList &arguments) {
    m_step = step;
    if (m_shell.isEmpty()) {
        answered(false);
        return;
    }
    m_timeout.start();
    m_process.start(m_shell, arguments);
}

void Quiet::answered(bool ok, const QString &answer) {
    m_timeout.stop();
    const Step step = m_step;
    m_step = Idle;
    // An answer to nothing that was asked changes nothing.
    if (step == Idle)
        return;
    if (!ok) {
        report(step == Lifting ? Lift : Silence);
        if (step == Lifting && !m_releasing && !m_retries.isEmpty()) {
            m_retry.start(m_retries.value(std::min<qsizetype>(m_tries, m_retries.size() - 1)));
            ++m_tries;
        }
        // The shell was asked to silence and didn't say it had. It may have
        // done it all the same, answering late or not at all, so Pomo takes
        // it for held: it will be lifted when focus stops, and a Pomo that is
        // killed leaves the note for the next one.
        if (step == Silencing)
            setHolding(true);
    } else if (step == Asking) {
        // Already on means the user turned it on: theirs to keep, and to lift.
        // Off, it is turned on unless focus stopped while the shell answered.
        if (answer != "on" && wanted() && !m_releasing) {
            ask(Silencing, {"notifications", "setDnd", "on"});
            return;
        }
        report(None);
    } else {
        setHolding(step == Silencing);
        m_retry.stop();
        m_tries = 0;
        report(None);
    }
    sync();
}

void Quiet::setHolding(bool holding) {
    if (holding == m_holding)
        return;
    m_holding = holding;
    if (holding) {
        QDir().mkpath(QFileInfo(m_noteFile).absolutePath());
        QFile note(m_noteFile);
        if (note.open(QIODevice::WriteOnly))
            note.close();
    } else {
        QFile::remove(m_noteFile);
    }
    emit changed();
}

void Quiet::report(Trouble trouble) {
    if (trouble == m_trouble)
        return;
    m_trouble = trouble;
    emit changed();
}

void Quiet::release() {
    m_releasing = true;
    // Let the shell finish what it was asked, so its answer still counts.
    if (m_process.state() != QProcess::NotRunning && !m_process.waitForFinished(2000)) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    if (m_holding && !m_shell.isEmpty()) {
        m_step = Lifting;
        m_process.start(m_shell, {"notifications", "setDnd", "off"});
        if (!m_process.waitForFinished(2000)) {
            m_process.kill();
            m_process.waitForFinished(1000);
        }
    }
    m_releasing = false;
}
