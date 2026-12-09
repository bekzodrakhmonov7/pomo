#include "tasklist.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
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
        task.state = state == "done" ? Done : state == "removed" ? Removed : Open;
        task.addedAt = qint64(saved.value("addedAt").toDouble());
        task.doneAt = qint64(saved.value("doneAt").toDouble());
        if (!task.id.isEmpty() && !task.name.isEmpty())
            m_tasks.append(task);
    }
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
    task.addedAt = m_clock();
    m_tasks.append(task);
    save();
    return task;
}

TaskList::Task TaskList::task(const QString &id) const {
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(), [&](const Task &known) { return known.id == id; });
    return it == m_tasks.end() ? Task() : *it;
}

QVector<TaskList::Task> TaskList::open() const {
    QVector<Task> open;
    std::copy_if(m_tasks.begin(), m_tasks.end(), std::back_inserter(open),
                 [](const Task &task) { return task.state == Open; });
    return open;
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

void TaskList::takeBack(const Change &change) {
    const auto it = std::find_if(m_tasks.begin(), m_tasks.end(),
                                 [&](const Task &known) { return known.id == change.id; });
    if (it == m_tasks.end())
        return;
    switch (change.kind) {
    case Change::MarkedDone:
        if (it->state != Done)
            return;
        it->state = Open;
        it->doneAt = 0;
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
        if (it == m_tasks.end())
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
        tasks.append(QJsonObject{
            {"id", task.id},
            {"name", task.name},
            {"source", "local"},
            {"state", task.state == Done ? "done" : task.state == Removed ? "removed" : "open"},
            {"addedAt", double(task.addedAt)},
            {"doneAt", double(task.doneAt)},
        });
    }
    const QByteArray json = QJsonDocument(QJsonObject{{"tasks", tasks}}).toJson(QJsonDocument::Compact);
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size())
        file.commit();
}
