#include "tasklist.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <iterator>

TaskList::TaskList(const QString &directory, Clock clock)
    : m_file(directory + "/tasks.json"),
      m_clock(clock ? clock : [] { return QDateTime::currentMSecsSinceEpoch(); }) {
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonArray tasks = QJsonDocument::fromJson(file.readAll()).object().value("tasks").toArray();
    for (const QJsonValue &value : tasks) {
        const QJsonObject saved = value.toObject();
        Task task;
        task.id = saved.value("id").toString();
        task.name = tidy(saved.value("name").toString());
        const QString state = saved.value("state").toString();
        task.state = state == "done" ? Done : state == "removed" ? Removed : state == "gone" ? Gone : Open;
        task.addedAt = qint64(saved.value("addedAt").toDouble());
        task.doneAt = qint64(saved.value("doneAt").toDouble());
        if (saved.value("source").toString() == "github") {
            task.source = GitHub;
            task.repository = saved.value("repository").toString();
            task.number = saved.value("number").toInt();
            task.url = saved.value("url").toString();
            task.openedAgainAt = qint64(saved.value("openedAgainAt").toDouble());
        } else {
            // The file has it only for a task that was renamed since.
            task.addedAs = saved.contains("addedAs") ? tidy(saved.value("addedAs").toString()) : task.name;
        }
        if (!task.id.isEmpty() && !task.name.isEmpty())
            m_tasks.append(task);
    }
}

QString TaskList::Task::mark() const {
    // GitHub writes an issue the way its id is made.
    return isIssue() ? issueId(repository, number) : QString();
}

QString TaskList::tidy(const QString &name) {
    // One line with no tabs, so it stays one row of the list and one field
    // of the history.
    return name.simplified().left(120).trimmed();
}

TaskList::Task TaskList::named(const QString &untidy) const {
    const QString name = tidy(untidy);
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.isOpen() && known.name == name; });
    return it == m_tasks.end() ? Task() : *it;
}

TaskList::Task TaskList::findOrAdd(const QString &untidy) {
    const QString name = tidy(untidy);
    if (name.isEmpty())
        return {};
    const Task known = named(name);
    if (!known.id.isEmpty())
        return known;
    Task task;
    // A local task's id is twelve digits out of the hat. A number counted
    // up would start over with a lost file, and the history would then take
    // a new task for an old one.
    task.id = QString::number(QRandomGenerator::global()->generate64(), 16).rightJustified(16, '0').left(12);
    task.name = name;
    task.addedAs = name;
    task.addedAt = m_clock();
    m_tasks.append(task);
    save();
    return task;
}

int TaskList::indexOf(const QString &id) const {
    for (int at = 0; at < m_tasks.size(); ++at) {
        if (m_tasks[at].id == id)
            return at;
    }
    return -1;
}

TaskList::Task TaskList::task(const QString &id) const {
    // Asked for one that is not there, a list gives a task with no id.
    return m_tasks.value(indexOf(id));
}

TaskList::Task TaskList::addedUnder(const QString &name) const {
    // The tasks are in the order added, so the first is the earliest.
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.source == Local && known.addedAs == name; });
    return it == m_tasks.end() ? Task() : *it;
}

QVector<TaskList::Task> TaskList::open() const {
    QVector<Task> open;
    std::copy_if(m_tasks.begin(), m_tasks.end(), std::back_inserter(open),
                 [](const Task &task) { return task.isOpen(); });
    return open;
}

// A repository is an owner and a name, in the letters GitHub allows them.
// Nothing else gets into an issue's id, which is a field of a line of the
// history.
static const char ownerAndName[] = "[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+";

QString TaskList::issueId(const QString &repository, int number) {
    return QString("%1#%2").arg(repository).arg(number);
}

QString TaskList::repositoryIn(const QString &id) {
    static const QRegularExpression issue(QString("^(%1)#[1-9][0-9]*$").arg(ownerAndName));
    return issue.match(id).captured(1);
}

bool TaskList::takeIssues(const QVector<Issue> &answer, const QSet<QString> &unsure) {
    static const QRegularExpression repository(QString("^%1$").arg(ownerAndName));
    // A source that is switched off has asked nothing, and has no answer.
    if (!m_gitHub)
        return false;
    bool changed = false;
    QSet<QString> given;
    for (const Issue &issue : answer) {
        const QString name = tidy(issue.title);
        if (issue.number <= 0 || name.isEmpty() || !repository.match(issue.repository).hasMatch())
            continue;
        const QString id = issueId(issue.repository, issue.number);
        given.insert(id);
        // What the answer has of an issue it may be behind on goes unheard.
        if (unsure.contains(id))
            continue;
        const int at = indexOf(id);
        if (at < 0) {
            Task taken;
            taken.id = id;
            taken.name = name;
            taken.source = GitHub;
            taken.addedAt = m_clock();
            taken.repository = issue.repository;
            taken.number = issue.number;
            taken.url = issue.url;
            m_tasks.append(taken);
            changed = true;
            continue;
        }
        Task &known = m_tasks[at];
        if (!known.isIssue())
            continue;
        if (known.state == Open || known.state == Gone) {
            // An issue the list has goes by the title GitHub has for it now.
            // One that was gone is given again: opened again there, or
            // assigned back.
            changed = changed || known.state != Open || known.name != name || known.url != issue.url;
            known.state = Open;
            known.name = name;
            known.url = issue.url;
        } else if (known.state == Done && m_clock() - known.doneAt >= SearchLag) {
            // Marked done here, which closed it, and given all the same,
            // by a search that has had its time to catch up: it was opened
            // again on GitHub, and the mark went with that.
            known.state = Open;
            known.doneAt = 0;
            known.name = name;
            known.url = issue.url;
            changed = true;
        }
    }
    // What GitHub no longer gives is closed there, or someone else's now.
    // That it does not give an issue it may be behind on says nothing, and
    // it may be behind on one that was opened again from here a moment ago.
    for (Task &task : m_tasks) {
        if (task.isIssue() && task.isOpen() && !given.contains(task.id) && !unsure.contains(task.id)
            && m_clock() - task.openedAgainAt >= SearchLag) {
            task.state = Gone;
            changed = true;
        }
    }
    if (changed)
        save();
    return changed;
}

bool TaskList::switchGitHub(bool on) {
    m_gitHub = on;
    // Nothing is saved: the file has these issues open either way, as the
    // last answer left them.
    bool changed = false;
    for (Task &task : m_tasks) {
        if (task.source == GitHub && task.state == (on ? Aside : Open)) {
            task.state = on ? Open : Aside;
            changed = true;
        }
    }
    return changed;
}

TaskList::Change TaskList::markDone(const QString &id) {
    const int at = indexOf(id);
    if (at < 0 || !m_tasks[at].isOpen())
        return {};
    m_tasks[at].state = Done;
    m_tasks[at].doneAt = m_clock();
    save();
    return {Change::MarkedDone, id, {}, {}};
}

bool TaskList::changeable(const QString &id) const {
    const Task known = task(id);
    return !known.id.isEmpty() && known.isOpen() && !known.isIssue();
}

TaskList::Change TaskList::rename(const QString &id, const QString &untidy) {
    const QString name = tidy(untidy);
    if (!changeable(id) || name.isEmpty() || name == task(id).name || !named(name).id.isEmpty())
        return {};
    Task &known = m_tasks[indexOf(id)];
    const Change change{Change::Renamed, id, known.name, name};
    known.name = name;
    save();
    return change;
}

TaskList::Change TaskList::remove(const QString &id) {
    if (!changeable(id))
        return {};
    m_tasks[indexOf(id)].state = Removed;
    save();
    return {Change::Removed, id, {}, {}};
}

TaskList::Task TaskList::twinOf(const QString &id, const QString &name) const {
    if (task(id).isIssue())
        return {};
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &known) {
        return known.id != id && known.isOpen() && !known.isIssue() && known.name == name;
    });
    return it == m_tasks.end() ? Task() : *it;
}

TaskList::Task TaskList::inTheWayOfTakingBack(const Change &change) const {
    const Task changed = task(change.id);
    // A task that comes back is open under the name it has. A rename taken
    // back gives a task the name it had, which matters for an open one.
    switch (change.kind) {
    case Change::MarkedDone:
    case Change::Removed: return twinOf(change.id, changed.name);
    case Change::Renamed: return changed.state == Open ? twinOf(change.id, change.from) : Task();
    case Change::Nothing: break;
    }
    return {};
}

TaskList::Task TaskList::inTheWayOfMakingAgain(const Change &change) const {
    // Marking done and removing take a task off the list, whatever it is
    // called. Only a rename made again gives an open task a name.
    return change.kind == Change::Renamed && task(change.id).state == Open ? twinOf(change.id, change.to) : Task();
}

void TaskList::takeBack(const Change &change) {
    const int at = indexOf(change.id);
    if (at < 0 || !inTheWayOfTakingBack(change).id.isEmpty())
        return;
    Task &known = m_tasks[at];
    switch (change.kind) {
    case Change::MarkedDone:
        if (!known.isDone())
            return;
        known.state = Open;
        known.doneAt = 0;
        // Of an issue this is the moment GitHub opened it again.
        if (known.isIssue())
            known.openedAgainAt = m_clock();
        break;
    case Change::Renamed:
        known.name = change.from;
        break;
    case Change::Removed:
        if (known.state != Removed)
            return;
        known.state = Open;
        break;
    case Change::Nothing:
        return;
    }
    save();
}

void TaskList::makeAgain(const Change &change) {
    const int at = indexOf(change.id);
    switch (change.kind) {
    case Change::MarkedDone:
        markDone(change.id);
        break;
    case Change::Renamed:
        if (at < 0 || !inTheWayOfMakingAgain(change).id.isEmpty())
            return;
        m_tasks[at].name = change.to;
        save();
        break;
    case Change::Removed:
        remove(change.id);
        break;
    case Change::Nothing:
        break;
    }
}

// Every task, those that have left the task list too, written in one piece.
void TaskList::save() const {
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QJsonArray tasks;
    for (const Task &task : m_tasks) {
        QJsonObject saved{
            {"id", task.id},
            {"name", task.name},
            {"source", task.source == GitHub ? "github" : "local"},
            // An issue that is set aside is written as the open one it is
            // once the source is on again.
            {"state", task.state == Done ? "done" : task.state == Removed ? "removed"
                          : task.state == Gone ? "gone" : "open"},
            {"addedAt", double(task.addedAt)},
            {"doneAt", double(task.doneAt)},
        };
        if (task.source == GitHub) {
            saved.insert("repository", task.repository);
            saved.insert("number", task.number);
            saved.insert("url", task.url);
            saved.insert("openedAgainAt", double(task.openedAgainAt));
        } else if (task.addedAs != task.name) {
            saved.insert("addedAs", task.addedAs);
        }
        tasks.append(saved);
    }
    const QByteArray json = QJsonDocument(QJsonObject{{"tasks", tasks}}).toJson(QJsonDocument::Compact);
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size())
        file.commit();
}
