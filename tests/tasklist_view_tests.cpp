#include "rig.h"

// The task list in the window: when Pomo opens on it, its rows and their
// order, the cursor, picking a task, and how it looks.
class TaskListViewTests : public PomoTest {
    Q_OBJECT

private slots:
    void pomoOpensOnTheTaskListWhenNothingIsUnderWay()
    {
        // A focus phase that hasn't begun: what there is to do comes first.
        {
            Window w;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QCOMPARE(w.view(), QString("tasks"));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
        // Anything under way is not to be taken out of sight: a phase that is
        // running, one paused partway, a break that waits to be started, and
        // a break that was skipped to.
        const QList<std::function<void(Rig &)>> underWay{
            [](Rig &rig) { rig.backend->toggle(); },
            [](Rig &rig) { rig.backend->toggle(); rig.pass(5 * 60000); rig.backend->toggle(); },
            [](Rig &rig) { rig.backend->toggle(); rig.pass(25 * 60000); },
            [](Rig &rig) { rig.backend->skip(); },
        };
        for (const auto &timer : underWay) {
            Window w(timer);
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QCOMPARE(w.view(), QString("timer"));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void tGoesBetweenTheTaskListAndTheTimer()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));

        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));

        // Esc leaves the task list for the timer, and is no way back.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Over the task list, Esc closes the shortcuts first.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Looking at the task list cost nothing.
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListShowsTheOpenTasksAndMarksTheCurrentOne()
    {
        // Three tasks named with `pomo task`, and the second picked again:
        // it is the current task, which is marked and comes first.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3: Multiplication and inverses", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3: Multiplication and inverses", "Read chapter 4"}));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QVERIFY(!item(w.window->contentItem(), "empty")->isVisible());

        // A task named from a terminal while the task list is up is in it at
        // once, and is the current task from then on.
        const QStringList three{"Lecture 3: Multiplication and inverses", "Problem set 2", "Read chapter 4"};
        QVERIFY(w.control.handle("task Write the report"));
        QTRY_COMPARE(w.names(), QStringList{"Write the report"} + three);
        QCOMPARE(w.names("current"), QStringList{"Write the report"});

        // With no current task, no row is marked, and the tasks are in the
        // order they were added.
        QVERIFY(w.control.handle("task"));
        QTRY_COMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), three + QStringList{"Write the report"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anEmptyTaskListSaysHowToAddTheFirstTask()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *empty = item(w.window->contentItem(), "empty");
        QVERIFY(empty && empty->isVisible());
        QCOMPARE(empty->property("text").toString(), QString("No tasks yet. Press A to add one."));
        QCOMPARE(w.names(), QStringList());

        // There is nothing to pick, so Enter leaves the task list where it is.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("tasks"));

        // In another language the line is in that language.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(empty->property("text").toString(), QString("Noch keine Aufgaben. Drück A, um eine hinzuzufügen."));

        // A does as it says, and the line goes with the first task.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Lecture 3");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY(!empty->isVisible());

        // It is back when the last task has left the task list.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList());
        QVERIFY(empty->isVisible());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorStartsOnTheCurrentTaskAndMovesWithTheKeys()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // The current task is the first row, and the others follow in the
        // order they were added.
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});

        // Down and up with the arrows, and no further than the last row and
        // the first.
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        // And with J and K.
        QTest::keyClick(w.window, Qt::Key_J);
        QTest::keyClick(w.window, Qt::Key_J);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_K);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Under the shortcuts the cursor stays where it is.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_K);
        QTest::keyClick(w.window, Qt::Key_K);
        QTest::keyClick(w.window, Qt::Key_Question);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Moving the cursor picks nothing and starts nothing.
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QVERIFY(!w.rig.backend->running());

        // The task list is left and shown again: the cursor is back on the
        // current task, and with no current task on the first row.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.control.handle("task"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLongTaskListIsShownWithTheCursorInSight()
    {
        // Thirty tasks, more than the window has rows for, and the third is
        // the current task.
        Window w([](Rig &rig) {
            for (int task = 1; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
            rig.backend->setTask("Task 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        // Whether the row of the task with this name is in sight.
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return visibleIn(row, list);
            return false;
        };

        // The current task's row is the first and the cursor is on it, so
        // the list is shown from the top.
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 3"});
        QTRY_VERIFY(sees("Task 3"));
        QVERIFY(sees("Task 1"));
        QVERIFY(!sees("Task 30"));

        // Left further down, where the keys took the cursor, and shown
        // again, it is back at the top with the cursor.
        for (int press = 0; press < 24; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 25"});
        QTRY_VERIFY(sees("Task 25"));
        QVERIFY(!sees("Task 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(sees("Task 3"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 3"});

        // So it is after the list was rolled away from the cursor, as the
        // wheel does, and left like that.
        list->setProperty("contentY", list->property("contentHeight").toReal() - list->height());
        QTRY_VERIFY(sees("Task 30"));
        QVERIFY(!sees("Task 3"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(sees("Task 3"));

        // And a window made smaller has fewer rows, the cursor's among them.
        for (int press = 0; press < 10; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 11"});
        QTRY_VERIFY(sees("Task 11"));
        w.window->resize(360, 480);
        QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);
        QTRY_VERIFY(sees("Task 11"));
        QVERIFY(!sees("Task 3"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void enterPicksTheTaskUnderTheCursorAndShowsTheTimer()
    {
        // Three tasks and no current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", ""})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(item(w.window->contentItem(), "task")->property("text").toString(), QString("Problem set 2"));
        // Time only ever runs after Space.
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);

        // A focus session finished from here is added to the task.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});

        // Back in the task list it is the marked row, the first, with the
        // cursor on it, and the Enter of the number pad picks as well.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QCOMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Enter);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        // The break that waits was not started by it.
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(!w.rig.backend->running());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aClickOnATaskPicksIt()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names().size(), 3);
        QQuickItem *third = w.rows().at(2);
        const QPoint onTheThird = third->mapToScene(QPointF(third->width() / 2, third->height() / 2)).toPoint();

        // The click that closes the shortcuts is not a click on the row
        // under them.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, onTheThird);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));

        // With the shortcuts away, it does what Enter does on that row.
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, onTheThird);
        QTRY_COMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRowSaysWhatItsTaskHasTaken()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // No focus session has finished yet, so no row has anything to say.
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.taken(), (QStringList{"", ""}));

        // One runs out with the task list in sight: the current task's row
        // says so at once.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(w.taken(), (QStringList{"1 session · 25 min", ""}));

        // A longer one after the break: the sessions are counted and their
        // minutes added up, the hours apart.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        for (int minute = 0; minute < 15; ++minute)
            QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        w.rig.pass(40 * 60000);
        QTRY_COMPARE(w.taken(), (QStringList{"2 sessions · 1 h 5 min", ""}));

        // A session that was skipped is added to no task, and neither is one
        // that finished with no current task.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        w.rig.pass(40 * 60000);
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 3: 2"}));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.taken(), (QStringList{"2 sessions · 1 h 5 min", ""}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListPutsWorkInProgressFirst()
    {
        // Five tasks, added in this order; then sessions finished for the
        // third, twice for the first, for the fourth and for the third
        // again; and the second, not started yet, is the current task.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Write the report", "Buy a notebook"})
                rig.backend->setTask(name);
            finish(rig, "Read chapter 4");
            finish(rig, "Lecture 3", 2);
            finish(rig, "Write the report");
            finish(rig, "Read chapter 4");
            rig.backend->setTask("Problem set 2");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The current task comes first; then the tasks that were worked on,
        // the one whose latest session is the latest first; then the one
        // that wasn't.
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Read chapter 4", "Write the report", "Lecture 3", "Buy a notebook"}));
        QCOMPARE(w.taken(), (QStringList{"", "2 sessions · 50 min", "1 session · 25 min", "2 sessions · 50 min", ""}));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        // It is the order `pomo tasks` prints them in.
        QCOMPARE(openTasks(w.rig.dir), w.names());

        // A task named from a terminal is the current task, so it is first.
        // The one that was goes back among those not started, which are in
        // the order they were added.
        QVERIFY(w.control.handle("task Email the registrar"));
        QTRY_COMPARE(w.names(), (QStringList{"Email the registrar", "Read chapter 4", "Write the report", "Lecture 3",
                                             "Problem set 2", "Buy a notebook"}));
        // With no current task the newest of them is the last.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Write the report", "Lecture 3", "Problem set 2",
                                             "Buy a notebook", "Email the registrar"}));
        QCOMPARE(w.names("current"), QStringList());

        // A task picked from further down is first when the task list is
        // shown again, and a session that finishes for it is in its row.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names().first(), QString("Lecture 3"));
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(w.taken().first(), QString("3 sessions · 1 h 15 min"));

        // No longer the current task, it stays first: its session is the
        // latest there is.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4", "Write the report", "Problem set 2",
                                         "Buy a notebook", "Email the registrar"}));
        QCOMPARE(w.taken(), (QStringList{"3 sessions · 1 h 15 min", "2 sessions · 50 min", "1 session · 25 min", "", "", ""}));
        QCOMPARE(openTasks(w.rig.dir), w.names());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskWorkedOnLastComesFirstWhateverTheClockSaid()
    {
        // A session for one task, and then one for another after the clock
        // was set back two hours, as a traveller's is: the history has the
        // later session at the earlier time.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3");
            rig.now -= 2 * 3600000;
            finish(rig, "Problem set 2");
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList history = readFile(w.rig.backend->historyFile()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(history.size(), 2);
        QVERIFY(history[1].section('\t', 0, 0) < history[0].section('\t', 0, 0));

        // The latest session is the one that finished last.
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskNamedBeforeTheTaskListKeepsTheSessionsItHadThen()
    {
        // What a Pomo from before the task list left behind: a timer whose
        // task is a name, and a history whose sessions have a name and no
        // id. Two are of that task, one each of two names that are in no
        // timer any more, and one is of no task.
        Rig old;
        const QString timer = old.backend->stateFile(), history = old.backend->historyFile();
        old.backend.reset();
        write(timer, QString("{\"phase\":0,\"running\":false,\"endsAt\":0,\"remainingMs\":1500000,\"totalMs\":1500000,"
                             "\"completed\":0,\"savedAt\":%1,\"task\":\"Lecture 3\"}").arg(old.now).toUtf8());
        const QByteArray before = "2026-03-08T10:00:00\t25\tLecture 3\n"
                                  "2026-03-08T11:00:00\t50\tLecture 3\n"
                                  "2026-03-09T10:00:00\t25\tProblem set 1\n"
                                  "2026-03-09T11:00:00\t25\tOld essay\n"
                                  "2026-03-09T12:00:00\t25\n";
        write(history, before);

        // The Pomo that has a task list takes the task in, and its row says
        // what the task took before there was a list.
        Window w({}, &old);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList{"Lecture 3"});
        QCOMPARE(w.taken(), QStringList{"2 sessions · 1 h 15 min"});
        // The stats have one line for it. A name that no task was ever
        // added under is counted under the name alone, as it always was,
        // and puts no task on the list.
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 3: 2", "Old essay: 1", "Problem set 1: 1"}));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});

        // A task added under a name the old history has takes those
        // sessions too, and the order has it as a task that was worked on:
        // before one that was added earlier and has no session, and, with
        // no current task, before the one whose latest session is older.
        const auto add = [&](const QString &name) {
            QTest::keyClick(w.window, Qt::Key_A);
            if (!QTest::qWaitFor([&] { return w.line() && w.line()->hasActiveFocus(); }))
                return;
            w.type(name);
            QTest::keyClick(w.window, Qt::Key_Return);
        };
        add("Reading");
        add("Problem set 1");
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 1", "Reading"}));
        QCOMPARE(w.taken(), (QStringList{"2 sessions · 1 h 15 min", "1 session · 25 min", ""}));
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 1", "Lecture 3", "Reading"}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 3: 2", "Old essay: 1", "Problem set 1: 1"}));

        // The sessions follow their task through a rename, as the ones with
        // an id do, and a session finished now is added to them.
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 1"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Backspace);
        w.type("4");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 1", "Lecture 4", "Reading"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "2 sessions · 1 h 15 min", ""}));
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 4", "Problem set 1", "Reading"}));
        QCOMPARE(w.taken(), (QStringList{"3 sessions · 1 h 40 min", "1 session · 25 min", ""}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 4: 3", "Old essay: 1", "Problem set 1: 1"}));

        // Where a name was given to a second task, once the first was done,
        // the old sessions are those of the first, the one added earliest.
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 4"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 4", "Reading"}));
        add("Problem set 1");
        const QStringList rows{"Lecture 4", "Reading", "Problem set 1"};
        const QStringList taken{"3 sessions · 1 h 40 min", "", ""};
        QTRY_COMPARE(w.names(), rows);
        QCOMPARE(w.taken(), taken);
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"(no task): 1", "Lecture 4: 3", "Old essay: 1", "Problem set 1: 1"}));

        // The history itself is as the old Pomo wrote it, with the one new
        // line after it, and the Pomo that is opened next reads it the same.
        QVERIFY(readFile(w.rig.backend->historyFile()).startsWith(QString::fromUtf8(before)));
        QCOMPARE(readFile(w.rig.backend->historyFile()).count('\n'), 6);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        Window next({}, &w.rig);
        QVERIFY(next.window);
        QVERIFY(QTest::qWaitForWindowExposed(next.window));
        QTRY_COMPARE(next.names(), rows);
        QCOMPARE(next.taken(), taken);
        QVERIFY2(next.warnings.isEmpty(), qPrintable(next.warnings.join('\n')));
    }

    void theCursorStaysOnItsTaskWhenTheOrderChanges()
    {
        // Three tasks: the first two were worked on, in that order, and the
        // third is the current task.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
            finish(rig, "Lecture 3");
            finish(rig, "Problem set 2");
            rig.backend->setTask("Read chapter 4");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2", "Lecture 3"}));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // Cleared, the current task goes from the first row to the last,
        // and the cursor goes with it.
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // The cursor on the row above, and a task picked from a terminal:
        // the rows change places under the cursor, which is still on its
        // task, and the keys go on from there.
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QVERIFY(w.control.handle("task Read chapter 4"));
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Problem set 2", "Lecture 3"}));
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        // So it is when a task that wasn't there is named, and takes the
        // first row.
        QVERIFY(w.control.handle("task Write the report"));
        QTRY_COMPARE(w.names(), (QStringList{"Write the report", "Problem set 2", "Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        // Enter picks the task the cursor is on, not the one that has its
        // old row.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theCursorIsKeptInSightWhenItsTaskGoesFarDownTheList()
    {
        // Thirty tasks, more than the window has rows for, none started, and
        // the newest is the current task: the first row.
        Window w([](Rig &rig) {
            for (int task = 1; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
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
        QTRY_COMPARE(w.names().mid(0, 3), (QStringList{"Task 30", "Task 1", "Task 2"}));
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        QTRY_VERIFY(sees("Task 30"));

        // Cleared, it is the last row, out of sight from the top of the
        // list. The list goes down to it.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_VERIFY(sees("Task 30"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        QVERIFY(sees("Task 29"));
        QVERIFY(!sees("Task 1"));

        // Picked again from a terminal, it is back at the top, and so is
        // the list.
        QVERIFY(w.control.handle("task Task 30"));
        QTRY_VERIFY(sees("Task 30") && sees("Task 1"));
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        QCOMPARE(w.names().mid(0, 3), (QStringList{"Task 30", "Task 1", "Task 2"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSmallWindowLeavesATasksNameItsRoom()
    {
        // A name as long as a name gets, with twelve sessions of 25 minutes.
        const QString longest = QString("Write the chapter on the history of timekeeping ").repeated(3).left(120);
        Window w([&](Rig &rig) { finish(rig, longest, 12); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto name = [&] { return item(w.rows().first(), "name"); };
        const auto sessions = [&] { return item(w.rows().first(), "sessions"); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };

        // At its usual size the window spells out what the task has taken,
        // after the name, which is cut short to leave it the room.
        QTRY_COMPARE(w.taken(), QStringList{"12 sessions · 5 h"});
        QTRY_VERIFY(name()->property("truncated").toBool());
        QVERIFY(!sessions()->property("truncated").toBool());
        QVERIFY(right(name()) <= left(sessions()) && right(sessions()) <= 460);

        // In the smallest window the count goes without its word, in German
        // as well, and the larger part of the row is still the name's.
        for (const char *language : {"en", "de"}) {
            write(w.rig.dir.filePath("language"), QByteArray(language) + "\n");
            QTRY_COMPARE(w.translator.language(), QString(language));
            w.window->resize(460, 600);
            QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 460.0 - 28);
            QTRY_COMPARE(w.taken(), QStringList{language == QByteArray("de") ? "12 Einheiten · 5 Std." : "12 sessions · 5 h"});
            w.window->resize(360, 480);
            QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);
            QTRY_COMPARE(w.taken(), QStringList{language == QByteArray("de") ? "12 · 5 Std." : "12 · 5 h"});
            QTRY_VERIFY(name()->property("truncated").toBool());
            QCOMPARE(name()->property("lineCount").toInt(), 1);
            QVERIFY(!sessions()->property("truncated").toBool());
            QVERIFY(left(name()) >= 0 && right(name()) <= left(sessions()) && right(sessions()) <= 360);
            QVERIFY(name()->width() > 2 * sessions()->width());
        }

        // Read from the right, the numbers are on the left of the name.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(w.rows().size() == 1 && right(sessions()) <= left(name()));
        QCOMPARE(w.taken(), QStringList{"۱۲ · ۵ h"});
        QVERIFY(left(sessions()) >= 0 && right(name()) <= 360);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatATaskHasTakenIsWrittenInTheLanguage()
    {
        // One session of 25 minutes, two of 30 and five of 30.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4"})
                rig.backend->setTask(name);
            rig.backend->adjust(5);
            finish(rig, "Read chapter 4", 5);
            finish(rig, "Problem set 2", 2);
            rig.backend->adjust(-5);
            finish(rig, "Lecture 3");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "2 sessions · 1 h", "5 sessions · 2 h 30 min"}));

        // In German, with its word for one and for more than one.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.taken(), (QStringList{"1 Einheit · 25 Min.", "2 Einheiten · 1 Std.", "5 Einheiten · 2 Std. 30 Min."}));
        // Russian has a third word, for two to four.
        write(w.rig.dir.filePath("language"), "ru\n");
        QTRY_COMPARE(w.taken(), (QStringList{"1 сессия · 25 мин", "2 сессии · 1 ч", "5 сессий · 2 ч 30 мин"}));
        // And Persian, which Pomo has no words for, has digits of its own,
        // as the timer's are written.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(w.taken(), (QStringList{"۱ session · ۲۵ min", "۲ sessions · ۱ h", "۵ sessions · ۲ h ۳۰ min"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void nClearsTheCurrentTaskInEitherView()
    {
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("Problem set 2");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("current"), QStringList{"Problem set 2"});

        // In the task list: no row is marked any more, both tasks are still
        // there, and the bottom line says what happened.
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("No task"));
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.view(), QString("tasks"));

        // In the timer's view, with the task picked again, which the bottom
        // line no longer denies.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("No task"));
        QVERIFY(!task->isVisible());
        QCOMPARE(w.view(), QString("timer"));

        // A focus session that finishes now is added to no task.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"(no task): 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theBottomLineNamesALongTaskInOneLine()
    {
        // A name as long as a name gets, in the smallest window.
        const QString longest = QString("Write the chapter on the history of timekeeping ").repeated(3).left(120);
        Window w([&](Rig &rig) { rig.backend->setTask(longest); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.window->resize(360, 480);
        QQuickItem *status = item(w.window->contentItem(), "status");
        QVERIFY(status);
        QTRY_COMPARE(status->width(), 360.0 - 2 * 28);
        const qreal oneLine = status->height();

        // What was done is said with the task's name, cut short where the
        // line ends: the views above it keep their room.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), "Done: " + longest);
        QTRY_VERIFY(status->property("truncated").toBool());
        QCOMPARE(status->property("lineCount").toInt(), 1);
        QCOMPARE(status->height(), oneLine);
        // A name is shown as it was typed, whatever is in it.
        QCOMPARE(status->property("textFormat").toInt(), int(Qt::PlainText));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListFollowsTheThemeTheLayoutAndTheLanguage()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names("current"), QStringList{"Lecture 3"});
        // The row's parts as they are now: a list that turns around makes
        // its rows anew.
        const auto mark = [&] { return item(w.rows().first(), "current"); };
        const auto name = [&] { return item(w.rows().first(), "name"); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };

        // The current task's mark and name are in the theme's accent, and
        // in another theme's as soon as there is one.
        QCOMPARE(mark()->property("color").value<QColor>(), QColor("#FFD60A"));
        QCOMPARE(name()->property("color").value<QColor>(), QColor("#FFD60A"));
        QVERIFY(QDir(w.rig.dir.path()).mkpath("theme"));
        write(w.rig.dir.filePath("theme/colors.toml"), "accent = \"#112233\"\nbackground = \"#fafafa\"\nforeground = \"#202020\"\n");
        QTRY_COMPARE(mark()->property("color").value<QColor>(), QColor("#112233"));
        QCOMPARE(name()->property("color").value<QColor>(), QColor("#112233"));

        // Left to right the mark comes before the name, which starts beside
        // it. Persian is read from the right, and there the mark is on the
        // right, and the name starts from there, whatever it is written in.
        const auto startsFrom = [&] { return name()->property("effectiveHorizontalAlignment").toInt(); };
        QVERIFY(left(mark()) >= 0 && right(mark()) <= left(name()));
        QCOMPARE(startsFrom(), int(Qt::AlignLeft));
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_VERIFY(w.rows().size() == 1 && left(mark()) >= right(name()));
        QVERIFY(left(name()) >= 0 && right(mark()) <= w.window->width());
        QCOMPARE(startsFrom(), int(Qt::AlignRight));

        // And what the view says is in the language.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.status(), QString("? zeigt die Tastenkürzel"));
        QTRY_VERIFY(w.rows().size() == 1 && right(mark()) <= left(name()));
        QCOMPARE(startsFrom(), int(Qt::AlignLeft));
        QTest::keyClick(w.window, Qt::Key_N);
        QCOMPARE(w.status(), QString("Keine Aufgabe"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListStaysReadableInTheSmallestWindow()
    {
        // Thirty tasks, more than the window has rows for, the first with a
        // name as long as a name gets.
        const QString longest = QString("Write the chapter on the history of timekeeping ").repeated(3).left(120);
        Window w([&](Rig &rig) {
            rig.backend->setTask(longest);
            for (int task = 2; task <= 30; ++task)
                rig.backend->setTask(QString("Task %1").arg(task));
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.window->resize(360, 480);
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        QTRY_COMPARE(list->mapToScene(QPointF(list->width(), 0)).x(), 360.0 - 28);

        // The long name is cut short in its one line, inside the window.
        QTRY_COMPARE(w.names("cursor"), QStringList{longest});
        QQuickItem *name = item(w.rows().first(), "name");
        QTRY_VERIFY(name->property("truncated").toBool());
        QCOMPARE(name->property("lineCount").toInt(), 1);
        QVERIFY(name->mapToScene(QPointF()).x() >= 0);
        QVERIFY(name->mapToScene(QPointF(name->width(), 0)).x() <= 360);
        QVERIFY(w.rows().at(1)->mapToScene(QPointF()).y() >= w.rows().first()->mapToScene(QPointF(0, w.rows().first()->height())).y());

        // The rows further down come into sight as the cursor reaches them.
        // Where the cursor's row is, from the top of the window, or -1 when
        // it is out of sight.
        const auto cursorAt = [&] {
            for (QQuickItem *row : w.rows())
                if (item(row, "cursor")->isVisible() && visibleIn(row, list))
                    return row->mapToScene(QPointF()).y();
            return -1.0;
        };
        QVERIFY(w.names().size() < 30);
        for (int press = 0; press < 29; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 30"});
        QVERIFY(cursorAt() > 0);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Task 28"});

        // The list stays where it is when its rows change places under the
        // cursor. Here the task in the row above the cursor's is picked from
        // a terminal, which takes it to the top of the list, out of sight:
        // the cursor's row is where it was.
        const auto sees = [&](const QString &task) {
            for (QQuickItem *row : w.rows())
                if (item(row, "name")->property("text").toString() == task)
                    return visibleIn(row, list);
            return false;
        };
        const qreal place = cursorAt();
        QVERIFY(place > 0);
        QVERIFY(sees("Task 27"));
        QVERIFY(w.control.handle("task Task 27"));
        QTRY_VERIFY(!sees("Task 27") && cursorAt() == place);
        QCOMPARE(w.names("cursor"), QStringList{"Task 28"});
        // Then one more is named, which is first as the current task, and
        // the one before is back above the cursor: every row is one further
        // down, the cursor's among them.
        const QList<QQuickItem *> rows = w.rows();
        const qreal aRow = rows.last()->mapToScene(QPointF()).y() - rows.at(rows.size() - 2)->mapToScene(QPointF()).y();
        QVERIFY(w.control.handle("task One more"));
        QTRY_VERIFY(sees("Task 27") && cursorAt() == place + aRow);
        QCOMPARE(w.names("cursor"), QStringList{"Task 28"});
        for (int press = 0; press < 3; ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Task 30"});
        QVERIFY(cursorAt() > 0);

        // Nor is the cursor lost when a language read from the right turns
        // the list around, and back.
        write(w.rig.dir.filePath("language"), "fa\n");
        QTRY_COMPARE(QGuiApplication::layoutDirection(), Qt::RightToLeft);
        QTRY_VERIFY(cursorAt() > 0);
        QCOMPARE(w.names("cursor"), QStringList{"Task 30"});
        write(w.rig.dir.filePath("language"), "en\n");
        QTRY_COMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);
        QTRY_VERIFY(cursorAt() > 0);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(TaskListViewTests)
#include "tasklist_view_tests.moc"
