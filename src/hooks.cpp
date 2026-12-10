#include "hooks.h"

#include "backend.h"

#include <QFileInfo>
#include <QProcess>

Hooks::Hooks(Backend *backend, const QString &runner, const QString &directory, QObject *parent)
    : QObject(parent), m_backend(backend), m_runner(runner), m_directory(directory),
      m_running(backend->running()), m_phase(backend->phase()) {
    connect(backend, &Backend::stateChanged, this, &Hooks::changed);
    connect(backend, &Backend::timeUp, this, [this](int phase) { run("end", phase); });
}

void Hooks::changed() {
    if (!m_backend)
        return;
    const bool running = m_backend->running();
    const int phase = m_backend->phase();
    if (running && !m_running)
        run("start", phase);
    // Stopped where it stood. A phase that ran out, or was skipped, has
    // stopped too, but that is not a pause.
    else if (!running && m_running && phase == m_phase && !m_backend->waiting())
        run("pause", phase);
    m_running = running;
    m_phase = phase;
}

void Hooks::run(const QString &event, int phase) {
    if (m_runner.isEmpty() || m_directory.isEmpty())
        return;
    // Most people have no hook; nothing is started for them.
    const QString hook = m_directory + "/pomo";
    if (!QFileInfo::exists(hook) && !QFileInfo::exists(hook + ".d"))
        return;
    static const char *phases[] = {"focus", "short_break", "long_break"};
    QStringList words{"pomo", event, phases[std::clamp(phase, 0, 2)]};
    // The task comes last, and only when there is one.
    if (!m_backend->task().isEmpty())
        words << m_backend->task();
    QProcess::startDetached(m_runner, words);
}
