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
    return source == GitHub ? QString("%1#%2").arg(repository).arg(number) : QString();
}

QString TaskList::tidy(const QString &name) {
    // One line with no tabs, so it stays one row of the list and one field
    // of the history.
    return name.simplified().left(120).trimmed();
}

TaskList::Task TaskList::named(const QString &untidy) const {
    const QString name = tidy(untidy);
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.state == Open && known.name == name; });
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

TaskList::Task TaskList::task(const QString &id) const {
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &known) { return known.id == id; });
    return it == m_tasks.end() ? Task() : *it;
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
                 [](const Task &task) { return task.state == Open; });
    return open;
}

QString TaskList::issueId(const QString &repository, int number) {
    return QString("%1#%2").arg(repository).arg(number);
}

bool TaskList::takeIssues(const QVector<Issue> &answer, const QSet<QString> &unsure) {
    // A repository is an owner and a name, in the letters GitHub allows
    // them. Nothing else gets into an id, which is a field of a line of the
    // history.
    static const QRegularExpression ownerAndName("^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$");
    // A source that is switched off has asked nothing, and has no answer.
    if (!m_gitHub)
        return false;
    bool changed = false;
    QSet<QString> given;
    for (const Issue &issue : answer) {
        const QString name = tidy(issue.title);
        if (issue.number <= 0 || name.isEmpty() || !ownerAndName.match(issue.repository).hasMatch())
            continue;
        const QString id = issueId(issue.repository, issue.number);
        given.insert(id);
        // What the answer has of an issue it may be behind on goes unheard.
        if (unsure.contains(id))
            continue;
        const auto known = std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &task) { return task.id == id; });
        if (known == m_tasks.end()) {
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
        } else if (known->source == GitHub && (known->state == Open || known->state == Gone)) {
            // An issue the list has goes by the title GitHub has for it now.
            // One that was gone is given again: opened again there, or
            // assigned back.
            changed = changed || known->state != Open || known->name != name || known->url != issue.url;
            known->state = Open;
            known->name = name;
            known->url = issue.url;
        } else if (known->source == GitHub && known->state == Done && m_clock() - known->doneAt >= SearchLag) {
            // Marked done here, which closed it, and given all the same,
            // by a search that has had its time to catch up: it was opened
            // again on GitHub, and the mark went with that.
            known->state = Open;
            known->doneAt = 0;
            known->name = name;
            known->url = issue.url;
            changed = true;
        }
    }
    // What GitHub no longer gives is closed there, or someone else's now.
    // That it does not give an issue it may be behind on says nothing, and
    // it may be behind on one that was opened again from here a moment ago.
    for (Task &task : m_tasks) {
        if (task.source == GitHub && task.state == Open && !given.contains(task.id) && !unsure.contains(task.id)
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
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.state == Open && known.id == id; });
    if (it == m_tasks.end())
        return {};
    it->state = Done;
    it->doneAt = m_clock();
    save();
    return {Change::MarkedDone, id, {}, {}};
}

bool TaskList::changeable(const QString &id) const {
    const Task known = task(id);
    return !known.id.isEmpty() && known.state == Open && known.source == Local;
}

TaskList::Change TaskList::rename(const QString &id, const QString &untidy) {
    const QString name = tidy(untidy);
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &known) { return known.id == id; });
    if (!changeable(id) || name.isEmpty() || name == it->name || !named(name).id.isEmpty())
        return {};
    const Change change{Change::Renamed, id, it->name, name};
    it->name = name;
    save();
    return change;
}

TaskList::Change TaskList::remove(const QString &id) {
    if (!changeable(id))
        return {};
    std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &known) { return known.id == id; })->state = Removed;
    save();
    return {Change::Removed, id, {}, {}};
}

TaskList::Task TaskList::twinOf(const QString &id, const QString &name) const {
    if (task(id).source != Local)
        return {};
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &known) {
        return known.id != id && known.state == Open && known.source == Local && known.name == name;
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
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.id == change.id; });
    if (it == m_tasks.end() || !inTheWayOfTakingBack(change).id.isEmpty())
        return;
    switch (change.kind) {
    case Change::MarkedDone:
        if (it->state != Done)
            return;
        it->state = Open;
        it->doneAt = 0;
        // Of an issue this is the moment GitHub opened it again.
        if (it->source == GitHub)
            it->openedAgainAt = m_clock();
        break;
    case Change::Renamed:
        it->name = change.from;
        break;
    case Change::Removed:
        if (it->state != Removed)
            return;
        it->state = Open;
        break;
    case Change::Nothing:
        return;
    }
    save();
}

void TaskList::makeAgain(const Change &change) {
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.id == change.id; });
    switch (change.kind) {
    case Change::MarkedDone:
        markDone(change.id);
        break;
    case Change::Renamed:
        if (it == m_tasks.end() || !inTheWayOfMakingAgain(change).id.isEmpty())
            return;
        it->name = change.to;
        save();
        break;
    case Change::Removed:
        remove(change.id);
        break;
    case Change::Nothing:
        break;
    }
}

// The whole list, done tasks too, written in one piece.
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
