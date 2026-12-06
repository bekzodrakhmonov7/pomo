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
#include <QSaveFile>
#include <QStandardPaths>

QString Control::defaultDirectory() {
    QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty())
        runtime = QDir::tempPath();
    return runtime + "/pomo";
}

Control::Control(Backend *backend, const QString &directory, QObject *parent)
    : QObject(parent), m_backend(backend), m_directory(directory.isEmpty() ? defaultDirectory() : directory) {
    QDir().mkpath(m_directory);
    QFile::setPermissions(m_directory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    // A socket left behind by a crash would block listening; a live Pomo
    // answers send() first in main, so whatever is there now is stale.
    const QString socket = m_directory + "/control";
    QLocalServer::removeServer(socket);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_server.listen(socket);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::readyRead, client, [this, client] {
                while (client->canReadLine()) {
                    const bool ok = handle(QString::fromUtf8(client->readLine()).trimmed());
                    client->write(ok ? "ok\n" : "unknown\n");
                }
                client->flush();
            });
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });

    connect(m_backend, &Backend::stateChanged, this, &Control::publish);
    connect(m_backend, &Backend::errorChanged, this, &Control::publish);
    publish();
}

void Control::attach(Alarm *alarm, Quiet *quiet) {
    m_alarm = alarm;
    m_quiet = quiet;
    if (alarm)
        connect(alarm, &Alarm::changed, this, &Control::publish);
    if (quiet)
        connect(quiet, &Quiet::changed, this, &Control::publish);
    publish();
}

Control::~Control() {
    // No file means no Pomo, so the bar widget hides itself.
    QFile::remove(statePath());
    m_server.close();
}

bool Control::handle(const QString &command) {
    if (command == "toggle") m_backend->toggle();
    else if (command == "skip") m_backend->skip();
    else if (command == "reset") m_backend->reset();
    else if (command == "longer") m_backend->adjust(1);
    else if (command == "shorter") m_backend->adjust(-1);
    else if (command == "show") emit showRequested();
    // On or off rather than a toggle, so a command sent twice lands once.
    else if (m_alarm && (command == "alarm on" || command == "alarm off")) m_alarm->setEnabled(command.endsWith("on"));
    else if (m_quiet && (command == "quiet on" || command == "quiet off")) m_quiet->setEnabled(command.endsWith("on"));
    else return false;
    return true;
}

void Control::publish() {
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
}

Control::Answer Control::ask(const QString &command, const QString &directory) {
    QLocalSocket socket;
    socket.connectToServer((directory.isEmpty() ? defaultDirectory() : directory) + "/control");
    if (!socket.waitForConnected(500))
        return Nobody;
    socket.write(command.toUtf8() + "\n");
    socket.flush();
    if (!socket.waitForReadyRead(1000))
        return Nobody;
    return socket.readLine().trimmed() == "ok" ? Done : Unknown;
}
