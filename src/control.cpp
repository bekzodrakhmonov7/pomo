#include "control.h"

#include "alarm.h"
#include "backend.h"
#include "quiet.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QSaveFile>
#include <QDateTime>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>
#include <unistd.h>

QString Control::defaultDirectory() {
    QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    // Without a runtime directory of the user's own, one in the shared
    // temporary folder is at least named for the user.
    if (runtime.isEmpty())
        return QDir::tempPath() + "/pomo-" + QString::number(::getuid());
    return runtime + "/pomo";
}

std::unique_ptr<QLockFile> Control::claim(const QString &directory) {
    const QString in = directory.isEmpty() ? defaultDirectory() : directory;
    QDir().mkpath(in);
    QFile::setPermissions(in, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    // Two Pomos started in the same moment both find nobody to hand over
    // to; the lock lets one of them in. A lock a crash left behind names a
    // process that is gone, and is taken over.
    auto lock = std::make_unique<QLockFile>(in + "/lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock(0))
        return nullptr;
    return lock;
}

Control::Control(Backend *backend, const QString &directory, QObject *parent)
    : Control(backend, claim(directory), directory, parent) {}

Control::Control(Backend *backend, std::unique_ptr<QLockFile> lock, const QString &directory, QObject *parent)
    : QObject(parent), m_backend(backend), m_directory(directory.isEmpty() ? defaultDirectory() : directory),
      m_lock(std::move(lock)), m_owner(m_lock != nullptr) {
    if (!m_owner)
        return;

    // A socket left behind by a crash would block listening; the lock is
    // ours, so whatever is there now is stale.
    const QString socket = m_directory + "/control";
    QLocalServer::removeServer(socket);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_server.listen(socket);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::readyRead, client, [this, client] {
                while (client->canReadLine()) {
                    // A command is answered when it is done, which for all
                    // but one is at once; whoever sent it may have left by
                    // then.
                    const auto answer = [client = QPointer<QLocalSocket>(client)](const char *word) {
                        if (!client)
                            return;
                        client->write(word);
                        client->flush();
                    };
                    const bool known = handle(QString::fromUtf8(client->readLine()).trimmed(),
                                              [answer](bool done) { answer(done ? "ok\n" : "failed\n"); });
                    if (!known)
                        answer("unknown\n");
                }
            });
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });

    // One word to the shell for a burst of changes.
    m_tell.setSingleShot(true);
    m_tell.setInterval(40);
    connect(&m_tell, &QTimer::timeout, this, [this] {
        if (!m_shell.isEmpty())
            QProcess::startDetached(m_shell, {"-q", "pomo.timer", "refresh"});
    });

    connect(m_backend, &Backend::stateChanged, this, &Control::publish);
    connect(m_backend, &Backend::errorChanged, this, &Control::publish);
    publish();
}

void Control::attach(Alarm *alarm, Quiet *quiet) {
    m_alarm = alarm;
    m_quiet = quiet;
    if (!m_owner)
        return;
    if (alarm)
        connect(alarm, &Alarm::changed, this, &Control::publish);
    if (quiet)
        connect(quiet, &Quiet::changed, this, &Control::publish);
    publish();
}

Control::~Control() {
    // Another Pomo's files are not this one's to remove.
    if (!m_owner)
        return;
    // No file means no Pomo, so the bar widget hides itself.
    QFile::remove(statePath());
    if (!m_shell.isEmpty())
        QProcess::startDetached(m_shell, {"-q", "pomo.timer", "refresh"});
    m_server.close();
}

bool Control::handle(const QString &command, const std::function<void(bool done)> &then) {
    // The current task is marked done; with none there is nothing to mark.
    // `pomo task` takes no name that begins like a switch, so this is never
    // a task's name. An issue is done once GitHub has closed it, and that
    // is when the mark has its answer.
    if (command == "task --done") {
        m_backend->markDone(m_backend->taskId(), then);
        return true;
    }
    if (command == "toggle") m_backend->toggle();
    // Start and pause say where the timer should end up, so one sent twice,
    // or pressed on a notification that is no longer news, lands once.
    else if (command == "start") {
        // A first press on a timer left from yesterday brings up today's.
        for (int press = 0; press < 2 && !m_backend->running(); ++press)
            m_backend->toggle();
    } else if (command == "pause") {
        if (m_backend->running())
            m_backend->toggle();
    }
    else if (command == "undo") m_backend->undo();
    else if (command == "redo") m_backend->redo();
    else if (command == "new") m_backend->newCycle();
    // Once the answer is on its way.
    else if (command == "quit") QTimer::singleShot(0, this, &Control::quitRequested);
    else if (command == "skip") m_backend->skip();
    else if (command == "reset") m_backend->reset();
    else if (command == "longer") m_backend->adjust(1);
    else if (command == "shorter") m_backend->adjust(-1);
    else if (command == "show") emit showRequested();
    // The current task, by its name; with nothing after it, there is none.
    else if (command == "task" || command.startsWith("task ")) m_backend->setTask(command.mid(5));
    // Asks only whether a Pomo is there.
    else if (command == "ping") {}
    // On or off rather than a toggle, so a command sent twice lands once.
    else if (m_alarm && (command == "alarm on" || command == "alarm off")) m_alarm->setEnabled(command.endsWith("on"));
    else if (m_quiet && (command == "quiet on" || command == "quiet off")) m_quiet->setEnabled(command.endsWith("on"));
    else return false;
    if (then)
        then(true);
    return true;
}

void Control::publish() {
    if (!m_owner)
        return;
    // An upgrade replaces the program on disk while this one keeps running.
    const bool outdated = QFileInfo("/proc/self/exe").symLinkTarget().endsWith(" (deleted)");
    if (outdated != m_outdated) {
        m_outdated = outdated;
        emit outdatedChanged();
    }
    static const char *phases[] = {"focus", "short_break", "long_break"};
    QJsonObject state{
        {"phase", phases[m_backend->phase()]},
        {"running", m_backend->running()},
        // While running the widget counts down to endsAt by itself, so the
        // file changes only when the state does, not every second.
        {"endsAt", double(m_backend->endsAt())},
        {"remaining", m_backend->remaining()},
        {"total", m_backend->total()},
        {"completed", m_backend->completed()},
        {"cyclePosition", m_backend->cyclePosition()},
        {"cycleLength", m_backend->cycleLength()},
        // Lets the widget tell a live Pomo from a file a crash left behind.
        {"pid", double(QCoreApplication::applicationPid())},
        // Lets the widget say when it and Pomo are of different versions,
        // or when the Pomo that is open predates an upgrade.
        {"version", POMO_VERSION},
        // Since when a phase that ran out has waited for its user, or 0.
        {"waitingSince", double(m_backend->waitingSince())},
        {"outdated", m_outdated},
        {"task", m_backend->task()},
    };
    // What went wrong, a line each, as the window lists it.
    QStringList trouble{m_backend->error()};
    if (m_alarm)
        state["alarm"] = m_alarm->enabled();
    if (m_quiet) {
        state["quiet"] = m_quiet->enabled();
        state["silenced"] = m_quiet->holding();
        trouble << m_quiet->error();
    }
    if (m_alarm)
        trouble << m_alarm->error();
    trouble.removeAll(QString());
    state["trouble"] = trouble.join('\n');
    QSaveFile file(statePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
        file.commit();
    }
    if (!m_shell.isEmpty())
        m_tell.start();
}

Control::Answer Control::ask(const QString &command, const QString &directory, int patience) {
    QLocalSocket socket;
    socket.connectToServer((directory.isEmpty() ? defaultDirectory() : directory) + "/control");
    if (!socket.waitForConnected(500))
        return Nobody;
    socket.write(command.toUtf8() + "\n");
    socket.flush();
    if (!socket.waitForReadyRead(patience))
        return Late;
    const QByteArray word = socket.readLine().trimmed();
    return word == "ok" ? Done : word == "failed" ? Failed : Unknown;
}

QJsonObject Control::liveState(const QString &directory) {
    QFile file((directory.isEmpty() ? defaultDirectory() : directory) + "/state.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonObject state = QJsonDocument::fromJson(file.read(65536)).object();
    // A Pomo that was killed leaves its file behind.
    const qint64 pid = qint64(state.value("pid").toDouble());
    QFile name(QString("/proc/%1/comm").arg(pid));
    if (pid <= 0 || !name.open(QIODevice::ReadOnly) || name.readAll().trimmed() != "pomo")
        return {};
    // The file is written when the timer changes, not every second.
    if (state.value("running").toBool()) {
        const qint64 left = qint64(state.value("endsAt").toDouble()) - QDateTime::currentMSecsSinceEpoch();
        state["remaining"] = int(std::clamp<qint64>((left + 999) / 1000, 0, 86400));
    }
    return state;
}
