#include "rig.h"

// GitHub issues in the task list: what the search brings, keeping up with
// it, a gh that fails or is slow, and the source switched off.
class GitHubIssuesTests : public PomoTest {
    Q_OBJECT

private slots:
    void theIssuesAssignedToMeAreInTheTaskListOnceTheSourceIsSwitchedOn()
    {
        // A local task, and two open issues assigned to me, in two
        // repositories.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The task list is what a new Pomo shows, and showing it asks GitHub:
        // the issues are tasks in the one list, after the local one that was
        // there before them.
        QCOMPARE(w.view(), QString("tasks"));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        // It took one search, for the open issues assigned to whoever is
        // signed in to gh, in any repository.
        QCOMPARE(w.gh.said(), QStringList{"search issues --assignee @me --state open --sort created --order asc"
                                          " --limit 1000 --json number,title,url,repository"});

        // Pomo writes pomo.conf itself when the alarm is muted, and the
        // source is still switched on in what it wrote.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        const QSettings conf(w.rig.dir.filePath("pomo.conf"), QSettings::IniFormat);
        QCOMPARE(conf.value("alarm/enabled").toBool(), false);
        QCOMPARE(conf.value("github/enabled").toBool(), true);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssuesRowCarriesItsRepositoryAndNumber()
    {
        // A local task that was worked on, and two issues, the second in a
        // repository with a long name and with a title too long for a row.
        const QString longTitle = QString("Write up what the meeting decided about the release ").repeated(3).left(120);
        Window w([&](Rig &rig) {
            finish(rig, "Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("bekzodrakhmonov7/pomo-omarchy", 1047, longTitle)});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", longTitle}));

        // Each issue's row says where the issue is, the way GitHub writes
        // it, and a local task's row has nothing of the kind.
        QCOMPARE(w.marks(), (QStringList{"", "acme/app#12", "bekzodrakhmonov7/pomo-omarchy#1047"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));

        // The mark is under the name, in the row, and leaves the name the
        // row's width: a long title is cut short as any long name is.
        QQuickItem *list = item(w.window->contentItem(), "tasks");
        QVERIFY(list);
        const auto part = [&](int row, const char *name) { return item(w.rows().at(row), name); };
        const auto top = [](QQuickItem *of) { return of->mapToScene(QPointF()).y(); };
        const auto bottom = [](QQuickItem *of) { return of->mapToScene(QPointF(0, of->height())).y(); };
        const auto left = [](QQuickItem *of) { return of->mapToScene(QPointF()).x(); };
        const auto right = [](QQuickItem *of) { return of->mapToScene(QPointF(of->width(), 0)).x(); };
        for (const QSize &size : {QSize(460, 600), QSize(360, 480)}) {
            w.window->resize(size);
            QTRY_COMPARE(right(list), size.width() - 28.0);
            for (int row : {1, 2}) {
                QTRY_VERIFY(bottom(part(row, "name")) <= top(part(row, "mark")));
                QVERIFY(top(w.rows().at(row)) <= top(part(row, "name")));
                QVERIFY(bottom(part(row, "mark")) <= bottom(w.rows().at(row)));
                QCOMPARE(left(part(row, "mark")), left(part(row, "name")));
                QVERIFY(right(part(row, "mark")) <= right(w.rows().at(row)));
                QCOMPARE(part(row, "mark")->property("lineCount").toInt(), 1);
                QCOMPARE(part(row, "name")->property("lineCount").toInt(), 1);
            }
            QVERIFY(!part(1, "mark")->property("truncated").toBool());
            QVERIFY(part(2, "name")->property("truncated").toBool());
            // A local task's name stays in the middle of its row, to the
            // pixel that an odd height leaves over.
            const qreal above = top(part(0, "name")) - top(w.rows().at(0));
            QVERIFY(qAbs(above - (bottom(w.rows().at(0)) - bottom(part(0, "name")))) <= 1);
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void enterOnAnIssueMakesItTheCurrentTaskAndItsSessionsAreAddedToIt()
    {
        // A local task that was worked on, and two issues.
        Window w([](Rig &rig) {
            finish(rig, "Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("home/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));

        // Enter on the second issue, as on any task: it is the current task,
        // and the timer shows, under its title and not started.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Write up the meeting"));
        QVERIFY(!w.rig.backend->running());

        // A focus session that finishes is added to it. The history has the
        // title, and the id its sessions are counted by: the issue's
        // repository and number.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QVERIFY(readFile(w.rig.backend->historyFile()).endsWith("\t25\tWrite up the meeting\thome/notes#3\n"));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Write up the meeting: 1"}));

        // The task list has it first, as the current task, and its row says
        // what it has taken beside where it is.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Write up the meeting", "Lecture 3", "Fix the crash on resume"}));
        QCOMPARE(w.names("current"), QStringList{"Write up the meeting"});
        QCOMPARE(w.marks(), (QStringList{"home/notes#3", "", "acme/app#12"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "1 session · 25 min", ""}));

        // A Pomo opened on these files finds the issue its current task.
        {
            Rig::Reopen again(w.rig);
            QCOMPARE(again->task(), QString("Write up the meeting"));
        }

        // Issues and local tasks are in the one order. With no current task
        // that is the task worked on last first, here the issue, and the
        // local task once it has the later session; the issue nobody has
        // worked on stays last.
        QTest::keyClick(w.window, Qt::Key_N);
        QTRY_COMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names(), (QStringList{"Write up the meeting", "Lecture 3", "Fix the crash on resume"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting", "Fix the crash on resume"}));
        QCOMPARE(w.marks(), (QStringList{"", "home/notes#3", "acme/app#12"}));
        QCOMPARE(w.taken(), (QStringList{"2 sessions · 50 min", "1 session · 25 min", ""}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 2", "Write up the meeting: 1"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueIsRenamedAndRemovedOnGitHubAndNotWithEOrDelete()
    {
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Lecture 3", "Fix the crash on resume"};
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});

        // With the cursor on the issue, each of the two keys leaves the
        // issue as it is and says why in the bottom line, which said
        // something else the moment before.
        for (const Qt::Key key : {Qt::Key_E, Qt::Key_Delete}) {
            QTest::keyClick(w.window, Qt::Key_M);
            QVERIFY(w.status().startsWith("Alarm o"));
            QTest::keyClick(w.window, key);
            QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
            // E opened no line to type a name into.
            QVERIFY(!w.line());
            QCOMPARE(w.names(), both);
            QCOMPARE(w.marks(), (QStringList{"", "acme/app#12"}));
            QCOMPARE(openTasks(w.rig.dir), both);
        }
        // Nothing was done, so there is nothing for Ctrl+Z to take back, and
        // gh was asked for the issues and told of nothing.
        QVERIFY(!w.rig.backend->canUndo());
        QCOMPARE(w.gh.told(), QStringList());

        // In another language the line is in that language.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.translator.language(), QString("de"));
        QTest::keyClick(w.window, Qt::Key_Delete);
        QCOMPARE(w.status(), QString("Issues werden auf GitHub geändert"));

        // The local task beside it is Pomo's own to change, as ever.
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.status(), QString("Entfernt: Lecture 3"));
        QCOMPARE(w.gh.told(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aAndPomoTaskOnlyEverAddLocalTasks()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});

        // A task typed in with A is a local one, whatever it is called: its
        // row has no mark, and it is Pomo's own to rename and to remove.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("acme/app#13 Tidy the settings");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "acme/app#13 Tidy the settings"}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", ""}));
        QCOMPARE(w.names("cursor"), QStringList{"acme/app#13 Tidy the settings"});
        QTest::keyClick(w.window, Qt::Key_E);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_A, Qt::ControlModifier);
        w.type("Tidy the settings");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));

        // So is one named with `pomo task` from a terminal.
        QVERIFY(w.control.handle("task Read chapter 4"));
        QTRY_COMPARE(w.names(), (QStringList{"Read chapter 4", "Fix the crash on resume", "Tidy the settings"}));
        QCOMPARE(w.marks(), (QStringList{"", "acme/app#12", ""}));
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Delete);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));
        QCOMPARE(w.status(), QString("Removed: Read chapter 4"));

        // The title of an issue, typed in, adds nothing: the task list has
        // no two tasks of one name, and the cursor goes to the issue.
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Tidy the settings"});
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Fix the crash on resume");
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.status(), QString("Already in the task list: Fix the crash on resume"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));
        // And `pomo task` with that title picks the issue.
        QVERIFY(w.control.handle("task Tidy the settings"));
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Tidy the settings"}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", ""}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Fix the crash on resume", "Tidy the settings"}));

        // gh was asked for the issues and told of nothing.
        QCOMPARE(w.gh.said().filter("search issues").size(), w.gh.said().size());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void askingGitHubDoesNotHoldTheWindowUp()
    {
        // An issue is assigned to me, and gh is slow: asked, it says nothing
        // for as long as it is held.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            const Gh gh(rig.dir);
            gh.assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
            writeFile(gh.held, "");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.gh.said().size(), 1);

        // The window is there with what it has, and does as it is told
        // meanwhile: a task is added, and the timer is started and paused.
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Read chapter 4");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        w.rig.pass(60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());

        // The task list is shown again while GitHub is still being asked,
        // which is no reason to ask a second time.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});

        // When the answer comes, the issue joins the task list. The cursor
        // is on the task it was on, and the timer as it was left.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4", "Fix the crash on resume"}));
        QCOMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.gh.said().size(), 1);
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 24 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSearchThatFailsLeavesTheTaskListAsItWas()
    {
        // An issue is assigned to me, and gh is broken, one way at a time.
        struct Way { const char *what; std::function<void(const Gh &)> breaks; };
        const QList<Way> ways{
            {"nobody is signed in to gh", [](const Gh &gh) { writeFile(gh.broken, "4"); }},
            {"gh fails, as it does with no network", [](const Gh &gh) { writeFile(gh.broken, "1"); }},
            {"gh says it is fine and prints nothing", [](const Gh &gh) { writeFile(gh.answer, ""); }},
            {"gh prints what is no list of issues", [](const Gh &gh) { writeFile(gh.answer, "{\"message\":\"Bad credentials\"}\n"); }},
            {"gh is not there to run", [](const Gh &gh) { QFile::remove(gh.program); }},
        };
        const QJsonObject issue = Gh::issue("acme/app", 12, "Fix the crash on resume");
        for (const Way &way : ways) {
            Window w([&](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                rig.backend->setTask("");
                switchGitHubOn(rig);
                const Gh gh(rig.dir);
                gh.assign({issue});
                way.breaks(gh);
            });
            QVERIFY2(w.window, way.what);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));

            // The task list shows, which asks GitHub, and nothing comes of
            // it: once the search has ended, badly, the list is the one it
            // was, and its tasks are there to pick as ever.
            QTRY_VERIFY2(!w.github.error().isEmpty(), way.what);
            QVERIFY2(!w.github.refreshing(), way.what);
            QVERIFY2(w.gh.said().size() == (QFile::exists(w.gh.program) ? 1 : 0), way.what);
            QVERIFY2(w.names() == QStringList{"Lecture 3"}, way.what);
            QVERIFY2(openTasks(w.rig.dir) == QStringList{"Lecture 3"}, way.what);
            QTest::keyClick(w.window, Qt::Key_Return);
            QVERIFY2(w.view() == "timer" && w.rig.backend->task() == "Lecture 3", way.what);
            QTest::keyClick(w.window, Qt::Key_N);

            // Mended, gh answers when the task list is shown again, and the
            // issue is in it: nothing is left of the failure.
            const Gh mended(w.rig.dir);
            QFile::remove(mended.broken);
            mended.assign({issue});
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY2(w.view() == "tasks", way.what);
            QTRY_VERIFY2(w.names() == (QStringList{"Lecture 3", "Fix the crash on resume"}), way.what);
            QVERIFY2(w.github.error().isEmpty(), way.what);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void aGhThatDoesNotAnswerIsGivenUpOn()
    {
        // Pomo opens on a break, so the timer is what shows, and nothing has
        // been asked of GitHub yet.
        Window w([](Rig &rig) {
            rig.backend->skip();
            switchGitHubOn(rig);
            const Gh gh(rig.dir);
            gh.assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
            writeFile(gh.held, "");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(!w.github.refreshing());
        QCOMPARE(w.gh.said(), QStringList());
        w.github.setPatience(100);

        // The task list is shown, and gh, asked, hangs. It is not waited for
        // for ever: the search ends with no answer, and no issue.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.github.refreshing());
        QTRY_COMPARE(w.gh.said().size(), 1);
        QVERIFY(w.answered());
        QCOMPARE(w.github.error(), QString("Couldn't refresh the issues: GitHub didn't answer."));
        QCOMPARE(w.names(), QStringList());

        // Shown again, the task list asks again, and a gh that answers by
        // then is heard. It is given the time to this once.
        QVERIFY(QFile::remove(w.gh.held));
        w.github.setPatience(30000);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.said().size(), 2);
        QCOMPARE(w.github.error(), QString());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatGhAnswersIsTakenInAsFarAsItNamesIssues()
    {
        // Among what gh prints are entries that name no issue: one with no
        // repository, one with no number, one with no title, and one in a
        // repository of a name GitHub gives to none. Two titles are not fit
        // for a row as they come: one is in two lines, with a tab, and one
        // is longer than a name gets.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({
                Gh::issue("acme/app", 12, "Fix\tthe crash\n  on resume"),
                QJsonObject{{"number", 5}, {"title", "In no repository"}},
                Gh::issue("acme/app", 0, "With no number"),
                Gh::issue("acme/app", 13, " \n "),
                Gh::issue("acme app/x\ty", 14, "In a repository of no name"),
                Gh::issue("Acme-Corp/app.js_2", 15, QString("x").repeated(200)),
            });
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The issues are taken in, their titles tidied as a task's name is,
        // and the rest is left out.
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", QString("x").repeated(120)}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", "Acme-Corp/app.js_2#15"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Fix the crash on resume", QString("x").repeated(120)}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void leftOutOfPomoConfTheGitHubSourceIsOffAndGhIsNeverRun()
    {
        // An issue is assigned to me, and pomo.conf says nothing of GitHub,
        // or says no. gh is held: asked, it would be at it for as long as
        // this takes.
        for (const char *conf : {"", "[github]\nenabled=false\n"}) {
            Window w([&](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                writeFile(rig.dir.filePath("pomo.conf"), conf);
                const Gh gh(rig.dir);
                gh.assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
                writeFile(gh.held, "");
            });
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QCOMPARE(w.view(), QString("tasks"));

            // The task list is shown, left and shown again, and F5 pressed:
            // no search is under way, and gh was not once run.
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            QCOMPARE(w.view(), QString("tasks"));
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(!w.github.refreshing());
            QCOMPARE(w.gh.said(), QStringList());
            QCOMPARE(w.names(), QStringList{"Lecture 3"});
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void anIssueThatGitHubNoLongerGivesLeavesTheTaskListAndKeepsItsSessions()
    {
        // A local task, and two open issues assigned to me.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));

        // A focus session is spent on the first issue. With no current task
        // after it, the task list has that issue first, as the task worked
        // on last.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QVERIFY(w.answered());
        QVERIFY(!w.rig.backend->canUndo());

        // On GitHub that issue is closed, or assigned to someone else: what
        // gh answers from here on has it no longer. At the next refresh, when
        // the task list is shown again, it has left the list.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 3);
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.marks(), (QStringList{"", "home/notes#3"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Write up the meeting"}));
        // Its session is in the stats as before, under its title.
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        // Nobody marked it done here, so there is no mark for Ctrl+Z to
        // take back.
        QVERIFY(!w.rig.backend->canUndo());

        // A Pomo opened on these files has the list without it as well.
        {
            Rig::Reopen again(w.rig);
            QStringList rows;
            for (const Backend::TaskRow &row : again->taskRows())
                rows << row.task.name;
            QCOMPARE(rows, (QStringList{"Lecture 3", "Write up the meeting"}));
        }

        // Opened again on GitHub, or assigned to me again, it is back with
        // the next answer: the task it was, with the session it had.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", "", "home/notes#3"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});

        // An answer of no issues at all takes every issue off the list, and
        // leaves the local task where it was.
        w.gh.assign({});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueGivenAnotherTitleOnGitHubShowsItAndKeepsItsSessions()
    {
        // An issue that a focus session was spent on, and is the current
        // task still, with the timer on the break after it.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY(w.answered());

        // On GitHub the issue is given another title. The next refresh
        // brings it: the row has the new title, and the session the issue
        // had under the old one.
        w.gh.assign({Gh::issue("acme/app", 12, "Fix the crash when the lid opens")});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), QStringList{"Fix the crash when the lid opens"});
        QCOMPARE(w.marks(), QStringList{"acme/app#12"});
        QCOMPARE(w.taken(), QStringList{"1 session · 25 min"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash when the lid opens"});
        // The stats have one line for it, under the new title.
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash when the lid opens: 1"});

        // It is the current task as before, and the timer's view and the
        // bar are told its new name.
        QCOMPARE(w.names("current"), QStringList{"Fix the crash when the lid opens"});
        QTest::keyClick(w.window, Qt::Key_T);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash when the lid opens"));
        QVERIFY(readFile(w.control.statePath()).contains("\"task\":\"Fix the crash when the lid opens\""));
        // The timer itself is as it was: the break is still waiting.
        QVERIFY(w.rig.backend->waiting());

        // A session finished from here on is written down under the new
        // title, for the same task.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QVERIFY(readFile(w.rig.backend->historyFile()).endsWith("\t25\tFix the crash when the lid opens\tacme/app#12\n"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash when the lid opens: 2"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueThatLeavesAsTheCurrentTaskIsTreatedAsADoneOneIs()
    {
        // A local task and two issues. The first issue is the current task,
        // and its focus phase has run for ten minutes.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QVERIFY(w.answered());
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        const auto published = [&] {
            return QJsonDocument::fromJson(readFile(w.control.statePath()).toUtf8()).object().value("task").toString();
        };

        // The issue is closed on GitHub while the phase runs. At the next
        // refresh it is off the task list, and still what the session under
        // way is for.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(published(), QString("Fix the crash on resume"));
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash on resume"));

        // X finds nothing to mark there, as with a task marked done: the
        // issue is closed already, or someone else's, and GitHub is told
        // nothing of it.
        QSignalSpy said(w.rig.backend.get(), &Backend::announced);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(said.count(), 0);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(!w.rig.backend->canUndo());

        // The phase runs out: the session is added to the issue, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(published(), QString());
        QVERIFY(!task->isVisible());

        // With no focus phase under way, here a break that waits, an issue
        // that leaves stops being the current task at once: the timer's
        // view, the bar and a Pomo opened later all have none.
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QTest::keyClick(w.window, Qt::Key_Down);
        QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Write up the meeting"));
        QCOMPARE(published(), QString("Write up the meeting"));
        w.gh.assign({});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(published(), QString());
        {
            Rig::Reopen again(w.rig);
            QCOMPARE(again->task(), QString());
        }
        // The break is still waiting to be started: nobody touched the timer.
        QVERIFY(w.rig.backend->waiting());

        // A focus phase paused partway is under way as well, and a skip is
        // the other way for it to be over. A skipped session is added
        // nowhere.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // Given again by GitHub before the phase is over, it is in the task
        // list again as the current task it never stopped being.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.names("current"), QStringList{"Fix the crash on resume"});

        // Gone once more, and the phase skipped: no current task, and no
        // session more than the one it had.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.gh.told(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void f5BringsTheIssuesUpToDateAndAsksOnlyOnceAtATime()
    {
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume"}));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);

        // An issue I assigned to myself a moment ago is not in the task list
        // yet. F5 asks GitHub there and then: the issue is in the list, which
        // stayed up meanwhile, with the cursor on the task it was on.
        w.gh.assign({crash, meeting});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.github.refreshing());
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.said().size(), 2);
        QCOMPARE(w.gh.said().at(1), w.gh.said().at(0));

        // gh is slow. While it is being asked, neither F5 again nor the task
        // list shown again asks a second time.
        writeFile(w.gh.held, "");
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_F5);
        QTRY_COMPARE(w.gh.said().size(), 3);
        QTest::keyClick(w.window, Qt::Key_F5);
        QTest::keyClick(w.window, Qt::Key_F5);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.github.refreshing());
        QVERIFY(QFile::remove(w.gh.held));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        // Asked once more after that, gh was called four times in all: a
        // call started meanwhile would have been noted by now.
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 4);

        // F5 held asks once, and not again each time it repeats.
        for (int i = 0; i < 5; ++i) {
            QKeyEvent repeat(QEvent::KeyPress, Qt::Key_F5, Qt::NoModifier, QString(), true);
            QCoreApplication::sendEvent(w.window, &repeat);
        }
        QVERIFY(!w.github.refreshing());
        QTest::keyRelease(w.window, Qt::Key_F5);

        // It is a key of the task list. Under the shortcuts it asks nothing,
        // like the list's other keys, and while a name is typed neither.
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github.refreshing());
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github.refreshing());
        QVERIFY(w.line() && w.line()->hasActiveFocus());
        QTest::keyClick(w.window, Qt::Key_Escape);
        // In the timer's view it asks nothing either.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github.refreshing());
        QCOMPARE(w.gh.said().size(), 4);

        // The timer was never touched by any of it.
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aRefreshThatFailsLeavesTheLastAnswerAndSaysWhatIsWrong()
    {
        // The three things that can be wrong, and the line for each. The
        // second and third last for as long as the stand-in's marker file is
        // there, with the exit code gh has for each in it.
        struct Way {
            const char *what;
            std::function<void(const Gh &)> breaks;
            QString line, german;
        };
        const QList<Way> ways{
            {"gh is not installed", [](const Gh &gh) { QFile::remove(gh.program); },
             "Couldn't refresh the issues: gh is not installed.",
             "Issues nicht aktualisiert: gh ist nicht installiert."},
            {"nobody is signed in to gh", [](const Gh &gh) { writeFile(gh.broken, "4"); },
             "Couldn't refresh the issues: gh is not signed in.",
             "Issues nicht aktualisiert: gh ist nicht angemeldet."},
            {"gh fails, as it does with no network", [](const Gh &gh) { writeFile(gh.broken, "1"); },
             "Couldn't refresh the issues: GitHub didn't answer.",
             "Issues nicht aktualisiert: GitHub hat nicht geantwortet."},
        };
        const QString hint("Press ? for shortcuts");
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        for (const Way &way : ways) {
            // A local task and an issue, which GitHub has answered with.
            Window w([&](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                rig.backend->setTask("");
                switchGitHubOn(rig);
                Gh(rig.dir).assign({crash});
            });
            QVERIFY2(w.window, way.what);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            const QStringList lastTime{"Lecture 3", "Fix the crash on resume"};
            QTRY_VERIFY2(w.names() == lastTime, way.what);
            QVERIFY(w.answered());
            QVERIFY2(w.status() == hint, way.what);

            // gh breaks. What its answer would be now is no issue at all,
            // which the stand-in prints before it fails: Pomo goes by how
            // gh ended. The refresh fails, the bottom line says what is
            // wrong, and the task list is as the last answer left it.
            way.breaks(w.gh);
            w.gh.assign({});
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(w.answered());
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));
            QVERIFY2(w.names() == lastTime, way.what);
            QVERIFY2(openTasks(w.rig.dir) == lastTime, way.what);

            // For as long as it is broken, every refresh ends the same way.
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY(w.answered());
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));
            QVERIFY2(w.names() == lastTime, way.what);

            // The line is in the language of the moment.
            write(w.rig.dir.filePath("language"), "de\n");
            QTRY_VERIFY2(w.status() == way.german, qPrintable(w.status()));
            write(w.rig.dir.filePath("language"), "en\n");
            QTRY_VERIFY2(w.status() == way.line, qPrintable(w.status()));

            // Local tasks work as usual, and so does the timer: a task is
            // added and picked, and a focus session started for it. The
            // line is one of the bottom line's notes, with the others.
            QTest::keyClick(w.window, Qt::Key_A);
            QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
            w.type("Read chapter 4");
            QTest::keyClick(w.window, Qt::Key_Return);
            QTRY_VERIFY2(w.names() == (QStringList{"Lecture 3", "Fix the crash on resume", "Read chapter 4"}), way.what);
            QVERIFY2(w.names("cursor") == QStringList{"Read chapter 4"}, way.what);
            QTest::keyClick(w.window, Qt::Key_Return);
            QVERIFY2(w.view() == "timer" && w.rig.backend->task() == "Read chapter 4", way.what);
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));
            QTest::keyClick(w.window, Qt::Key_Space);
            QVERIFY(w.rig.backend->running());
            QTRY_VERIFY2(w.status() == "Notifications silenced · " + way.line, qPrintable(w.status()));
            w.rig.pass(60000);
            QTest::keyClick(w.window, Qt::Key_Space);
            QVERIFY2(w.rig.backend->remaining() == 24 * 60, way.what);
            QTRY_VERIFY2(w.status() == way.line, qPrintable(w.status()));
            // An issue from last time is there to pick as well.
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY(w.answered());
            QVERIFY2(w.names() == (QStringList{"Read chapter 4", "Lecture 3", "Fix the crash on resume"}), way.what);
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Return);
            QVERIFY2(w.rig.backend->task() == "Fix the crash on resume", way.what);
            QVERIFY2(w.status() == way.line, qPrintable(w.status()));

            // Mended, gh answers the next refresh: the issues are up to
            // date, and the line has gone.
            const Gh mended(w.rig.dir);
            QFile::remove(mended.broken);
            mended.assign({crash, meeting});
            QTest::keyClick(w.window, Qt::Key_T);
            QVERIFY(w.answered());
            QVERIFY2(w.names() == (QStringList{"Fix the crash on resume", "Lecture 3", "Read chapter 4", "Write up the meeting"}),
                     qPrintable(w.names().join(", ")));
            QVERIFY2(w.status() == hint, qPrintable(w.status()));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void aSourceHandedNoGhAsksNothingAndSaysNothing()
    {
        // A Pomo with the source on and its gh: the issue assigned to me is
        // in its task list, from one search.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        auto first = std::make_unique<Window>([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        QTRY_COMPARE(first->names(), QStringList{"Fix the crash on resume"});
        QVERIFY(first->answered());
        QCOMPARE(first->gh.said().size(), 1);
        QVERIFY2(first->warnings.isEmpty(), qPrintable(first->warnings.join('\n')));

        // Pomo is opened again on what that one saved, with no gh, as a look
        // is: its source is on, and is not to go on the network. Its own
        // stand-in is held all the same: asked, it would be at it for as long
        // as this takes.
        Window w([](Rig &rig) { writeFile(Gh(rig.dir).held, ""); }, &first->rig,
                 [](Desktop &desktop) { desktop.gh.clear(); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // It opens on the task list, with the issue its files hold, and
        // asks nothing: not the first one's gh, which was asked once and
        // never again, nor any other.
        QCOMPARE(w.view(), QString("tasks"));
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.marks(), QStringList{"acme/app#12"});
        QVERIFY(!w.github.refreshing());
        QCOMPARE(first->gh.said().size(), 1);
        first.reset();

        // The task list shown again asks nothing, and F5 neither: the list
        // keeps the issue it has, and the bottom line has nothing to say of
        // GitHub.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(!w.github.refreshing());
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(!w.github.refreshing());
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));

        // Nor is GitHub told anything. With nobody to close it there, an
        // issue is not Pomo's to mark done: X is refused, in the task list
        // and in the timer's view, and the issue stays the open task it is.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QVERIFY(!w.rig.backend->canUndo());
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash on resume"});
        // Its own stand-in was never run, and a gh looked up on the PATH would
        // have been the guard's, which fails the test.
        QCOMPARE(w.gh.said(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theTaskListOpensWithTheIssuesFromLastTime()
    {
        // A Pomo that has GitHub's answer: two issues, beside a local task.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        const QJsonObject settings = Gh::issue("acme/app", 20, "Tidy the settings");
        auto first = std::make_unique<Window>([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        const QStringList lastTime{"Lecture 3", "Fix the crash on resume", "Write up the meeting"};
        QTRY_COMPARE(first->names(), lastTime);
        QVERIFY(first->answered());

        // Pomo is opened again later, on what that one saved. gh is slow
        // this time: asked, it says nothing yet. What it will say is another
        // list, with the first issue closed and a new one assigned.
        auto second = std::make_unique<Window>([&](Rig &rig) {
            const Gh gh(rig.dir);
            gh.assign({meeting, settings});
            writeFile(gh.held, "");
        }, &first->rig);
        first.reset();
        {
            Window &w = *second;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));

            // The task list is there at once, with the issues from last
            // time, while GitHub is being asked and has not answered.
            QCOMPARE(w.view(), QString("tasks"));
            QCOMPARE(w.names(), lastTime);
            QCOMPARE(w.marks(), (QStringList{"", "acme/app#12", "home/notes#3"}));
            QVERIFY(w.github.refreshing());
            QTRY_COMPARE(w.gh.said().size(), 1);
            QCOMPARE(w.names(), lastTime);
            // They are tasks to move among meanwhile, like any.
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Down);
            QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});

            // When the answer comes, the list is brought up to date under
            // the cursor, which stays on its task.
            QVERIFY(QFile::remove(w.gh.held));
            QVERIFY(w.answered());
            QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting", "Tidy the settings"}));
            QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
            QCOMPARE(w.gh.said().size(), 1);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Opened once more, with no network: the issues from last time are
        // in the list all the same, and stay, with a line saying why they
        // are not up to date.
        Window w([&](Rig &rig) {
            const Gh gh(rig.dir);
            gh.assign({});
            writeFile(gh.broken, "1");
        }, &second->rig);
        second.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList upToDate{"Lecture 3", "Write up the meeting", "Tidy the settings"};
        QCOMPARE(w.names(), upToDate);
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);
        QCOMPARE(w.names(), upToDate);
        QCOMPARE(w.status(), QString("Couldn't refresh the issues: GitHub didn't answer."));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void gitHubIsAskedNothingWhileTheWindowIsClosed()
    {
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume"}));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);

        // A focus session is started, and the window closed with the task
        // list up: Pomo goes on in the background. The list shown again was
        // the second time GitHub was asked.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 2);
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QVERIFY(w.rig.backend->running());

        // With the window closed an issue is assigned to me on GitHub, the
        // session runs out, and commands come from a terminal: a task is
        // named and cleared, the break skipped. None of it asks GitHub.
        w.gh.assign({crash, meeting});
        w.rig.pass(25 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(w.control.handle("task Read chapter 4"));
        QVERIFY(w.control.handle("task"));
        QVERIFY(w.control.handle("skip"));
        QVERIFY(!w.window->isVisible());
        QVERIFY(!w.github.refreshing());
        QCOMPARE(w.gh.said().size(), 2);

        // Brought back, the window opens on the task list, which asks: the
        // new issue is in it. That was the third call and no more, and one
        // started behind the closed window would have been noted by now.
        w.window->show();
        QTRY_COMPARE(w.view(), QString("tasks"));
        QTRY_COMPARE(w.gh.said().size(), 3);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Read chapter 4", "Write up the meeting"}));
        QCOMPARE(w.gh.said().size(), 3);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withTheSourceSwitchedOffTheTaskListHoldsLocalTasksOnly()
    {
        // A Pomo with the source on: a local task and two issues. A focus
        // session was spent on the first issue, which is the current task
        // still, with the break after it waiting.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("home/notes", 3, "Write up the meeting");
        auto first = std::make_unique<Window>([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        QTRY_COMPARE(first->names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QVERIFY(first->answered());
        QTest::keyClick(first->window, Qt::Key_Down);
        QTest::keyClick(first->window, Qt::Key_Return);
        QTest::keyClick(first->window, Qt::Key_Space);
        first->rig.pass(25 * 60000);
        QCOMPARE(first->rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(openTasks(first->rig.dir), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));

        // The source is switched off in pomo.conf, and Pomo opened again.
        // gh is held: asked, it would be at it for as long as this takes.
        auto second = std::make_unique<Window>([&](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=false\n");
            const Gh gh(rig.dir);
            gh.assign({});
            writeFile(gh.held, "");
        }, &first->rig);
        first.reset();
        {
            Window &w = *second;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));

            // The task list holds the local task and no issue, in the window
            // and for `pomo tasks`, and nothing is asked of gh: not when the
            // list is shown, and not with F5.
            QTest::keyClick(w.window, Qt::Key_T);
            QCOMPARE(w.view(), QString("tasks"));
            QCOMPARE(w.names(), QStringList{"Lecture 3"});
            QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
            QTest::keyClick(w.window, Qt::Key_F5);
            QVERIFY(!w.github.refreshing());
            QCOMPARE(w.gh.said(), QStringList());
            QCOMPARE(w.status(), QString("Press ? for shortcuts"));

            // An issue that was the current task is treated as a done one
            // is: with no focus phase under way, there is no current task.
            QCOMPARE(w.rig.backend->task(), QString());
            // What the issue took is in the stats as before.
            QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});

            // An issue's title is a name like any other now: `pomo task`
            // with it picks no issue, and adds a local task of that name.
            QVERIFY(w.control.handle("task Write up the meeting"));
            QTRY_COMPARE(w.names(), (QStringList{"Write up the meeting", "Lecture 3"}));
            QCOMPARE(w.marks(), (QStringList{"", ""}));
            QTest::keyClick(w.window, Qt::Key_Up);
            QCOMPARE(w.names("cursor"), QStringList{"Write up the meeting"});
            QTest::keyClick(w.window, Qt::Key_Delete);
            QCOMPARE(w.status(), QString("Removed: Write up the meeting"));
            QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // Switched on again, the issues are back as the last answer left
        // them, at once and before GitHub has answered: they were set aside,
        // not taken for closed. The one that was worked on has its session.
        Window w([&](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=true\n");
            const Gh gh(rig.dir);
            gh.assign({crash, meeting});
            writeFile(gh.held, "");
        }, &second->rig);
        second.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        const QStringList back{"Fix the crash on resume", "Lecture 3", "Write up the meeting"};
        QCOMPARE(w.names(), back);
        QCOMPARE(w.marks(), (QStringList{"acme/app#12", "", "home/notes#3"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QCOMPARE(openTasks(w.rig.dir), back);
        QVERIFY(w.github.refreshing());
        QVERIFY(QFile::remove(w.gh.held));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), back);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueKeptByItsFocusPhaseOutlastsTheSourceBeingSwitchedOff()
    {
        // An issue is the current task, and its focus phase is paused ten
        // minutes in, when Pomo is quit.
        auto first = std::make_unique<Window>([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(first->window);
        QVERIFY(QTest::qWaitForWindowExposed(first->window));
        QTRY_COMPARE(first->names(), (QStringList{"Lecture 3", "Fix the crash on resume"}));
        QVERIFY(first->answered());
        QTest::keyClick(first->window, Qt::Key_Down);
        QTest::keyClick(first->window, Qt::Key_Return);
        QTest::keyClick(first->window, Qt::Key_Space);
        first->rig.pass(10 * 60000);
        QTest::keyClick(first->window, Qt::Key_Space);
        QVERIFY(!first->rig.backend->running());

        // Opened again with the source switched off, Pomo shows the timer
        // where it was left, for the issue still: the session under way has
        // its task. The task list has no issue in it.
        // gh is held: asked, it would be at it for as long as this takes.
        Window w([](Rig &rig) {
            writeFile(rig.dir.filePath("pomo.conf"), "[github]\nenabled=false\n");
            writeFile(Gh(rig.dir).held, "");
        }, &first->rig);
        first.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->remaining(), 15 * 60);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QVERIFY(task && task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList());
        QTest::keyClick(w.window, Qt::Key_T);

        // X marks nothing done, and closes nothing: with the source off an
        // issue is not Pomo's to mark, which the bottom line says.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(!w.rig.backend->canUndo());

        // The phase runs out: the session is added to the issue, and after
        // it there is no current task. gh was never run.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(readFile(w.rig.backend->historyFile()).endsWith("\t25\tFix the crash on resume\tacme/app#12\n"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());
        QVERIFY(!w.github.refreshing());
        QCOMPARE(w.gh.said(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(GitHubIssuesTests)
#include "github_issues_tests.moc"
