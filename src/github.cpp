#include "github.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <memory>

namespace {

// Every open issue assigned to whoever is signed in to gh, in any
// repository, the oldest first, so that issues join the task list in the
// order they were opened. Left to itself gh stops at thirty; a thousand is
// as many as GitHub's search gives.
const QStringList Search{"search", "issues", "--assignee", "@me", "--state", "open", "--sort", "created",
                         "--order", "asc", "--limit", "1000", "--json", "number,title,url,repository"};

// The issues in what gh printed for that search: a list, with an entry for
// each. Anything else is no answer at all, which is not the same as an answer
// of no issues. What an entry may hold is the task list's to say.
bool issuesIn(const QByteArray &printed, QVector<TaskList::Issue> *issues) {
    const QJsonDocument answer = QJsonDocument::fromJson(printed);
    if (!answer.isArray())
        return false;
    for (const QJsonValue &value : answer.array()) {
        const QJsonObject entry = value.toObject();
        issues->append({entry.value("repository").toObject().value("nameWithOwner").toString(),
                        entry.value("number").toInt(), entry.value("title").toString(),
                        entry.value("url").toString()});
    }
    return true;
}

}  // namespace

GitHub::GitHub(Backend *backend, const QString &gh, QObject *parent)
    : QObject(parent), m_backend(backend), m_gh(gh), m_enabled(switchedOn(backend->settingsFile())) {
    // Switched off, the source gives the task list nothing: the issues it
    // gave when it was on are set aside for as long.
    backend->switchGitHub(m_enabled);
    // And it tells GitHub nothing: the timer is given nobody to ask, and
    // leaves an issue as it is.
    if (m_enabled) {
        backend->setTeller([this](const TaskList::Task &issue, Backend::Telling what, std::function<void()> told,
                                  std::function<void(bool)> then) {
            tell(issue, what, std::move(told), std::move(then));
        });
    }
    connect(this, &GitHub::announced, backend, &Backend::announced);
}

bool GitHub::switchedOn(const QString &settingsFile) {
    // Left out, the source is off. Pomo never writes this key itself.
    return QSettings(settingsFile, QSettings::IniFormat).value("github/enabled", false).toBool();
}

GitHub::~GitHub() {
    // The timer has nobody to ask from here on.
    if (m_backend && m_enabled)
        m_backend->setTeller({});
    // Nothing gh says from here on has anyone left to hear it, and a gh
    // still at work is not left behind.
    for (QProcess *process : findChildren<QProcess *>()) {
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
}

void GitHub::stayOffline() {
    m_offline = true;
    if (m_backend && m_enabled)
        m_backend->setTeller({});
    // What GitHub was still to answer has nobody left to hear it.
    m_telling.clear();
}

void GitHub::refresh() {
    if (!m_enabled || m_offline || m_refreshing)
        return;
    m_refreshing = true;
    // An issue GitHub is being told of at this moment may be in the answer
    // as it was or as it will be.
    m_toldMeanwhile.clear();
    for (const Telling &telling : m_telling)
        m_toldMeanwhile.insert(telling.issue.id);
    run(Search, [this](const Answer &answer) { refreshed(answer); });
}

void GitHub::refreshed(Answer answer) {
    m_refreshing = false;
    QVector<TaskList::Issue> issues;
    // A gh that says it is fine and prints something else has not answered.
    if (answer.kind == Answer::Fine && !issuesIn(answer.printed, &issues))
        answer.kind = Answer::Failed;
    // Whatever went wrong, the task list stays as the last answer left it,
    // and what went wrong is there to be said until a refresh works. An
    // answer that came says nothing of the issues GitHub was told to close
    // or to open again while it was on its way: it may be from before.
    if (answer.kind == Answer::Fine && m_backend)
        m_backend->takeIssues(issues, m_toldMeanwhile);
    m_toldMeanwhile.clear();
    if (answer.kind != m_ended) {
        m_ended = answer.kind;
        emit errorChanged();
    }
}

QString GitHub::error() const {
    // Kept as how the refresh ended rather than as a sentence, so the
    // sentence follows a language switch.
    switch (m_ended) {
    case Answer::NoGh: return tr("Couldn't refresh the issues: gh is not installed.");
    case Answer::NotSignedIn: return tr("Couldn't refresh the issues: gh is not signed in.");
    case Answer::Failed: return tr("Couldn't refresh the issues: GitHub didn't answer.");
    case Answer::Fine: break;
    }
    return {};
}

void GitHub::tell(const TaskList::Task &issue, Backend::Telling what, std::function<void()> told,
                  std::function<void(bool worked)> then) {
    const bool underWay = tellingOf(issue.id) >= 0;
    if (!underWay)
        m_telling.append({issue, what, {}});
    Telling &telling = m_telling[tellingOf(issue.id)];
    if (then)
        telling.then.append(std::move(then));
    const bool closing = telling.what == Backend::Telling::Close;
    emit announced((closing ? tr("Closing on GitHub: %1") : tr("Reopening on GitHub: %1")).arg(issue.name));
    if (underWay)
        return;
    // gh closes the issue at the address it is given. Anything that is no
    // address it takes for a number in the repository of the folder it runs
    // in, which is some other issue: one that came without its address is
    // named to no gh.
    const QUrl address(issue.url, QUrl::StrictMode);
    if (!address.isValid() || (address.scheme() != "https" && address.scheme() != "http") || address.host().isEmpty()) {
        ended(issue.id, false, told);
        return;
    }
    // A search that is under way, or is started before gh has answered,
    // may see the issue as it was or as it will be.
    if (m_refreshing)
        m_toldMeanwhile.insert(issue.id);
    // gh says that it closed or reopened the issue by ending well, and that
    // is all that is asked of it: what it prints is for a person to read.
    run({"issue", closing ? "close" : "reopen", issue.url},
        [this, id = issue.id, told = std::move(told)](const Answer &answer) {
            ended(id, answer.kind == Answer::Fine, told);
        });
}

void GitHub::ended(const QString &id, bool worked, const std::function<void()> &told) {
    const int at = tellingOf(id);
    if (at < 0 || !m_backend)
        return;
    const Telling answered = m_telling.takeAt(at);
    // GitHub is what says whether an issue is closed. Where it could not be
    // told, the task stays as it was.
    if (worked) {
        told();
    } else {
        emit announced((answered.what == Backend::Telling::Close ? tr("Couldn't close on GitHub: %1")
                                                                 : tr("Couldn't reopen on GitHub: %1"))
                           .arg(answered.issue.name));
    }
    for (const auto &hear : answered.then)
        hear(worked);
}

int GitHub::tellingOf(const QString &id) const {
    for (int at = 0; at < m_telling.size(); ++at) {
        if (m_telling[at].issue.id == id)
            return at;
    }
    return -1;
}

void GitHub::run(const QStringList &arguments, std::function<void(const Answer &)> then) {
    // Nobody asks a source that stays offline to run anything. Should
    // someone, here is where it is not run all the same.
    if (m_offline) {
        then({Answer::Failed, {}});
        return;
    }
    const QString gh = m_gh.isEmpty() ? QStandardPaths::findExecutable("gh") : m_gh;
    if (gh.isEmpty()) {
        then({Answer::NoGh, {}});
        return;
    }
    auto *process = new QProcess(this);
    // gh has nobody to ask anything of, and what it complains of is in
    // English and not for showing: its exit code says what went wrong.
    process->setStandardInputFile(QProcess::nullDevice());
    process->setStandardErrorFile(QProcess::nullDevice());

    // A process that never started says so once, and one that ran says how
    // it ended once; whichever comes is the answer.
    auto answered = std::make_shared<bool>(false);
    const auto answer = [process, answered, then = std::move(then)](Answer::Kind kind) {
        if (*answered)
            return;
        *answered = true;
        const QByteArray printed = process->readAllStandardOutput();
        process->deleteLater();
        then({kind, printed});
    };
    connect(process, &QProcess::errorOccurred, this, [answer](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            answer(Answer::NoGh);
    });
    connect(process, &QProcess::finished, this, [answer](int code, QProcess::ExitStatus status) {
        // gh exits with 4 when nobody is signed in to it, before it goes on
        // the network at all.
        answer(status != QProcess::NormalExit ? Answer::Failed
               : code == 0 ? Answer::Fine : code == 4 ? Answer::NotSignedIn : Answer::Failed);
    });

    // A gh that hangs is given up on rather than waited for.
    auto *patience = new QTimer(process);
    patience->setSingleShot(true);
    connect(patience, &QTimer::timeout, process, &QProcess::kill);
    patience->start(m_patience);
    process->start(gh, arguments);
}
