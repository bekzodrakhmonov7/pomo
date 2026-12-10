#include "rig.h"

// Adding, renaming and removing local tasks in the window, and taking
// each of them back.
class TaskListEditTests : public PomoTest {
    Q_OBJECT

private slots:
    void aOpensALineAndEnterAddsTheTaskTypedIntoIt()
    {
        // Two tasks, the first the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY(!w.line());

        // A opens a line with nothing in it, and what is typed goes there.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        w.type("Read chapter 4");
        QCOMPARE(w.typed(), QString("Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));

        // Enter adds it as a task: the line is gone, the task is in the task
        // list with the cursor on it, and the bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.status(), QString("Added: Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        // Adding is not picking: the task list stays up, and the current
        // task is the one it was.
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(w.names("current"), QStringList{"Lecture 3"});

        // The keys are the task list's again: Enter picks the new task.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void escGivesUpTheLineAndAnEmptyNameAddsNothing()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        // The bottom line as it is while nothing has been said.
        const QString quiet("Press ? for shortcuts");

        // Esc gives up what was typed. It is the line's key meanwhile, and
        // not the task list's: the timer is not shown by it.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Not this one");
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.line());
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), quiet);

        // The line opens empty each time: what was given up is gone. Enter
        // on it adds nothing, and neither does a name that is only spaces.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("   ");
        QTest::keyClick(w.window, Qt::Key_Enter);
        QVERIFY(!w.line());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), quiet);
        QCOMPARE(w.view(), QString("tasks"));

        // With the line gone, Esc is the task list's again.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aClickOnATaskGivesUpTheNameBeingTyped()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QQuickItem *second = w.rows().at(1);
        const QPoint onTheSecond = second->mapToScene(QPointF(second->width() / 2, second->height() / 2)).toPoint();

        // A click on a row picks its task and shows the timer, with a name
        // half typed as without one. The name is given up by it.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Read chap");
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, onTheSecond);
        QTRY_COMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));

        // The keys are the window's again, in the timer's view and back in
        // the task list, where no line is left.
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(!w.line());
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void addingANameAnOpenTaskHasGoesToThatTask()
    {
        // Three tasks. The one added last is the current task, so the task
        // list has it first, with the cursor on it: the rows are not in the
        // order the tasks were added in.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList three{"Read chapter 4", "Lecture 3", "Problem set 2"};
        QTRY_COMPARE(w.names(), three);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // The name of the one added first, typed with spaces to spare: no
        // second task of that name is made, the cursor goes to the one there
        // is, in the row the task list has it in, and the bottom line says
        // why.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("  Lecture   3 ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.names(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        QCOMPARE(w.status(), QString("Already in the task list: Lecture 3"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));

        // A task that was marked done is open no longer: its name is free,
        // and adding it makes a new task, whose sessions are its own.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Lecture 3");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2", "Lecture 3"}));
        QCOMPARE(w.status(), QString("Added: Lecture 3"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskAddedOrFoundIsInSightInALongTaskList()
    {
        // Thirty tasks, more than the window has rows for, the first of
        // them the current one, with the cursor on it at the top.
        Window w([](Rig &rig) {
            for (int task = 1; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
            rig.backend->setTask("Task 1");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return visibleIn(row, list);
            return false;
        };
        QTRY_VERIFY(sees("Task 1"));
        QVERIFY(!sees("Task 30"));

        // The line takes its room from the list, and the cursor's row stays
        // in sight over it.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QVERIFY(sees("Task 1"));
        QVERIFY(w.line()->mapToScene(QPointF(0, w.line()->height())).y() <= w.window->height());

        // A task that is added is the last row, far out of sight. The list
        // goes down to it, and the cursor is on it.
        w.type("Task 31");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_VERIFY(sees("Task 31"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 31"});
        QVERIFY(!sees("Task 1"));

        // The line opened again leaves that last row in sight as well.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTRY_VERIFY(sees("Task 31"));

        // A name that a task out of sight has: the list goes to that task.
        w.type("Task 2");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_VERIFY(sees("Task 2"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 2"});
        QCOMPARE(w.status(), QString("Already in the task list: Task 2"));
        QVERIFY(!sees("Task 31"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTypedNameIsTidiedAsPomoTaskTidiesIt()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // Spaces before, after and in a row are not part of a name.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("  Write   the report ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), QStringList{"Write the report"});
        QCOMPARE(w.status(), QString("Added: Write the report"));
        // `pomo task` with the same spaces names that very task.
        QVERIFY(w.control.handle("task   Write   the report "));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Write the report"});
        QCOMPARE(w.rig.backend->task(), QString("Write the report"));

        // What is pasted may have tabs and more than one line in it. A name
        // is one line, without tabs.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QKeyEvent pasted(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString("Read\tchapter 4\n and 5"));
        QCoreApplication::sendEvent(w.window, &pasted);
        QCOMPARE(w.typed(), QString("Read\tchapter 4\n and 5"));
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Write the report", "Read chapter 4 and 5"}));

        // And it is no longer than 120 characters, however long it was typed.
        const QString typed = QString("Write the chapter on the history of timekeeping ").repeated(3);
        QCOMPARE(typed.size(), 144);
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type(typed);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names().size(), 3);
        QCOMPARE(w.names().last().size(), 120);
        QVERIFY(typed.startsWith(w.names().last()));
        QCOMPARE(openTasks(w.rig.dir).last(), w.names().last());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatIsTypedIntoTheLineIsTextAndNotAShortcut()
    {
        // Three tasks, the first row the current one, and the third just
        // marked done: something for Ctrl+Z to take back. The cursor is on
        // the second, the last row now.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        const QSignalSpy quit(&w.engine, &QQmlEngine::quit);

        // Every key that is a shortcut somewhere in the window, typed into
        // the line: each is a letter of the name and nothing else.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        const QString keys("q s r R x t g n m d j k h l a e ? + = -");
        w.type(keys);
        QCOMPARE(w.typed(), keys);
        QVERIFY(w.window->isVisible());
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(!w.window->property("helpVisible").toBool());
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY(w.alarm.enabled());
        QVERIFY(w.quiet.enabled());
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));

        // The keys that are no letters leave the window alone as well: the
        // arrows move no cursor, F1 shows no shortcuts, and Ctrl+Z takes
        // back what was typed last, not what was done to the task list.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_F1);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));
        QVERIFY(w.typed() != keys);
        QVERIFY(w.line() && w.line()->hasActiveFocus());

        // With the name given up, all of those keys are the window's again.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.line());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Lecture 3"}));
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_F1);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_F1);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());

        // Ctrl+Q is no letter of a name, and quits Pomo while one is typed
        // as at any other time.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(quit.count(), 0);
        QTest::keyClick(w.window, Qt::Key_Q, Qt::ControlModifier);
        QCOMPARE(quit.count(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void eRenamesTheTaskUnderTheCursorAndItsSessionsStayWithIt()
    {
        // Two tasks. One has a typo in its name, a finished focus session,
        // and is the current task.
        Window w([](Rig &rig) {
            rig.backend->setTask("Problem set 2");
            finish(rig, "Lectur 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lectur 3"});
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lectur 3: 1"});

        // E opens the line with the name in it, to be put right there.
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString("Lectur 3"));
        QTest::keyClick(w.window, Qt::Key_Backspace);
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("e 3");
        QCOMPARE(w.typed(), QString("Lecture 3"));
        // Nothing has changed before Enter.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lectur 3", "Problem set 2"}));

        // Enter renames the task: the row has the new name, with the cursor
        // still on it, and the bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Renamed: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.view(), QString("tasks"));

        // It is the task it was: its session is one line of the stats, under
        // the new name, and it is the current task still, by that name
        // wherever the name is given out.
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        QCOMPARE(w.names("current"), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(QJsonDocument::fromJson(readFile(w.control.statePath()).toUtf8()).object().value("task").toString(),
                 QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Lecture 3"));

        // The session after it goes on the same line.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 2"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskIsRenamedOnlyToANameOfItsOwn()
    {
        // Three tasks and no current one, the cursor on the first.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", ""})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList three{"Lecture 3", "Problem set 2", "Read chapter 4"};
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        const QString quiet("Press ? for shortcuts");
        // E, then the whole name typed over with another.
        const auto rename = [&](const QString &name) {
            QTest::keyClick(w.window, Qt::Key_E);
            QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
            QTest::keyClick(w.window, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(w.window, Qt::Key_Backspace);
            QCOMPARE(w.typed(), QString());
            w.type(name);
        };

        // Esc gives the new name up, and the task keeps the one it has.
        rename("Lecture 4");
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.line());
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.names(), three);
        // So it does with nothing typed in its place, and with only spaces.
        rename("");
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        rename("   ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.names(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        // And Enter on the name as it was renames nothing either: there is
        // nothing said, and nothing for Ctrl+Z to take back.
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.status(), quiet);
        QVERIFY(!w.rig.backend->canUndo());

        // A name another open task has stays that task's alone: the cursor
        // goes there, and the bottom line says why.
        rename("Read  chapter 4 ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QVERIFY(!w.line());
        QCOMPARE(w.names(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.status(), QString("Already in the task list: Read chapter 4"));
        QVERIFY(!w.rig.backend->canUndo());

        // A new name is tidied like any name.
        rename("  Read   chapter 5 ");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 5"}));
        QCOMPARE(w.status(), QString("Renamed: Read chapter 5"));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 5"});

        // With no task under the cursor there is nothing for E to rename.
        for (int task = 0; task < 3; ++task)
            QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList());
        QTest::keyClick(w.window, Qt::Key_E);
        QVERIFY(!w.line());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZTakesARenameBack()
    {
        // Two tasks, the one with the typo the current one, with a finished
        // session and the break after it behind it.
        Window w([](Rig &rig) {
            rig.backend->setTask("Problem set 2");
            rig.backend->setTask("Lectur 3");
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->toggle();
            rig.pass(5 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lectur 3"});
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };

        // Three actions: the task renamed, a minute more on the timer, and
        // the other task marked done.
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Backspace);
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("e 3");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});

        // Ctrl+Z takes them back in their order, the rename last: the task
        // has the name it had, in the task list, as the current task and in
        // the stats, and the bottom line says so.
        undo();
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        undo();
        QTRY_COMPARE(w.names(), (QStringList{"Lectur 3", "Problem set 2"}));
        QCOMPARE(w.status(), QString("Renamed back: Lectur 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lectur 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->task(), QString("Lectur 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lectur 3: 1"});
        undo();
        QCOMPARE(w.names(), (QStringList{"Lectur 3", "Problem set 2"}));

        // Ctrl+Shift+Z renames it again, and the rest after it.
        redo();
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.status(), QString("Renamed: Lecture 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        redo();
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        redo();
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});

        // A phase that ends by itself leaves a rename to be taken back.
        undo();
        undo();
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 2"});
        undo();
        QCOMPARE(w.status(), QString("Renamed back: Lectur 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lectur 3: 2"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void deleteTakesTheTaskUnderTheCursorOffTheTaskList()
    {
        // Three tasks, a finished focus session of the second and one of
        // the first after it, and no current task.
        Window w([](Rig &rig) {
            finish(rig, "Problem set 2");
            finish(rig, "Lecture 3");
            rig.backend->setTask("Read chapter 4");
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));

        // Delete on the second row: the task is off the task list, the
        // cursor is on the task that came after it, and the bottom line
        // says what was done, which is not marking it done.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.view(), QString("tasks"));
        // `pomo tasks` lists it no longer, and the stats still have what it
        // took, under its name.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1"}));

        // Under the shortcuts the task list's keys are off, Delete too.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTest::keyClick(w.window, Qt::Key_Question);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));

        // Its name is free again: a task added by that name is a new one,
        // and the sessions of the removed one are not its own.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Problem set 2");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4", "Problem set 2"}));
        QCOMPARE(w.status(), QString("Added: Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1", "Problem set 2: 1"}));

        // On the last row, the cursor goes up to the row that is the last
        // one now. After the only row the task list is empty, and there is
        // nothing for Delete to take off it.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), QStringList());
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QVERIFY(item(w.window->contentItem(), "empty")->isVisible());
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1", "Problem set 2: 1"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRemovedTaskThatIsTheCurrentOneIsTreatedAsADoneOneIs()
    {
        // Three tasks, the last the current one, and a focus phase that has
        // run for ten minutes.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});

        // Removed while the phase runs, it is off the task list and still
        // what the session under way is for.
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));

        // The phase runs out: the session is added to the task, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());

        // With no focus phase under way, here a break that waits, a current
        // task that is removed stops being the current task at once.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Removed: Lecture 3"));
        QCOMPARE(w.rig.backend->task(), QString());
        QTRY_COMPARE(w.names(), QStringList{"Read chapter 4"});

        // A focus phase paused partway is under way as well, and a skip is
        // the other way for it to be over. A skipped session is added
        // nowhere.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZBringsARemovedTaskBack()
    {
        // Three tasks, the second the current one and so the first row, and
        // nothing under way.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList all{"Problem set 2", "Lecture 3", "Read chapter 4"};
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };
        QTRY_COMPARE(w.names(), all);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z: the task is back in the task list, and the current task
        // again, which is the row it had, and the bottom line says so. The
        // cursor stays on the task it was on meanwhile.
        undo();
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.status(), QString("Back in the task list: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Ctrl+Shift+Z removes it once more, and Ctrl+Z brings it back.
        redo();
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        QCOMPARE(w.rig.backend->task(), QString());
        undo();
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // A task picked since the removal keeps its place as the current
        // one when the removed task comes back.
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        undo();
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));

        // Everything Ctrl+Z takes back is in one order. Four actions here,
        // the task list's and the timer's: the second row's task renamed, a
        // minute more, the third's removed, the first's marked done.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type(": inverses");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3: inverses"});
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3: inverses"});
        QCOMPARE(w.rig.backend->total(), 26 * 60);

        // They come back the last one first, each said in the bottom line.
        undo();
        QCOMPARE(w.status(), QString("Open again: Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses"}));
        undo();
        QCOMPARE(w.status(), QString("Back in the task list: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        undo();
        QCOMPARE(w.status(), QString("Renamed back: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3", "Problem set 2"}));

        // And are put back in the order they happened in.
        redo();
        QCOMPARE(w.status(), QString("Renamed: Lecture 3: inverses"));
        redo();
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Lecture 3: inverses", "Problem set 2"}));
        redo();
        QCOMPARE(w.status(), QString("Removed: Problem set 2"));
        redo();
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3: inverses"});
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3: inverses"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZLeavesNoTwoOpenTasksOfOneName()
    {
        // Four tasks, none of them the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Essay", "Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Essay", "Lecture 3", "Problem set 2", "Read chapter 4"}));
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };
        const auto add = [&](const QString &name) {
            QTest::keyClick(w.window, Qt::Key_A);
            if (!QTest::qWaitFor([&] { return w.line() && w.line()->hasActiveFocus(); }))
                return;
            w.type(name);
            QTest::keyClick(w.window, Qt::Key_Return);
        };

        // The first two are marked done, the third is removed, and the
        // fourth renamed: four steps for Ctrl+Z, and the names of the last
        // three are given to new tasks after that.
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("5");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), QStringList{"Read chapter 5"});
        add("Read chapter 4");
        add("Problem set 2");
        add("Lecture 3");
        const QStringList four{"Read chapter 5", "Read chapter 4", "Problem set 2", "Lecture 3"};
        QTRY_COMPARE(w.names(), four);
        QCOMPARE(w.status(), QString("Added: Lecture 3"));

        // Ctrl+Z would give the renamed task the name it had, which another
        // open task has by now. It does not: the bottom line says why, and
        // the task list is as it was.
        undo();
        QCOMPARE(w.status(), QString("Already in the task list: Read chapter 4"));
        QCOMPARE(w.names(), four);
        // That step is forgotten, so the next Ctrl+Z is for the one before
        // it, the removal, and the one after that for the second done mark.
        // Neither brings back a task whose name another open task has.
        undo();
        QCOMPARE(w.status(), QString("Already in the task list: Problem set 2"));
        undo();
        QCOMPARE(w.status(), QString("Already in the task list: Lecture 3"));
        QCOMPARE(w.names(), four);
        QCOMPARE(openTasks(w.rig.dir), four);
        // The first done mark is of a name nobody else has, and is taken
        // back as ever. Nothing that was refused is there to put back.
        undo();
        QCOMPARE(w.status(), QString("Open again: Essay"));
        const QStringList five{"Essay", "Read chapter 5", "Read chapter 4", "Problem set 2", "Lecture 3"};
        QTRY_COMPARE(w.names(), five);
        redo();
        QCOMPARE(w.status(), QString("Done: Essay"));
        QTRY_COMPARE(w.names(), four);
        redo();
        QCOMPARE(w.status(), QString("Done: Essay"));
        undo();
        QTRY_COMPARE(w.names(), five);

        // Ctrl+Shift+Z is held to the same: a rename that was taken back is
        // not made again once another open task has the name.
        for (int row = 0; row < 4; ++row)
            QTest::keyClick(w.window, Qt::Key_Up);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Essay"});
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type(" 1");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.status(), QString("Renamed: Essay 1"));
        undo();
        QCOMPARE(w.status(), QString("Renamed back: Essay"));
        add("Essay 1");
        const QStringList six = five + QStringList{"Essay 1"};
        QTRY_COMPARE(w.names(), six);
        redo();
        QCOMPARE(w.status(), QString("Already in the task list: Essay 1"));
        QCOMPARE(w.names(), six);
        QCOMPARE(openTasks(w.rig.dir), six);
        // And that step is forgotten as well.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        redo();
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(w.names(), six);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(TaskListEditTests)
#include "tasklist_edit_tests.moc"
