#include "rig.h"

// The stats view in the window: G and the way back, the total of the last
// seven days, the rows of what the focus went to, the cursor, and how it
// looks.
class StatsViewTests : public PomoTest {
    Q_OBJECT

private slots:
    void gShowsTheStatsAndGoesBackToTheViewTheyWereShownFrom()
    {
        Window w([](Rig &rig) { rig.backend->setTask("Lecture 3"); });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));

        // From the task list, and back to it: by G, and by Esc, which from
        // the task list itself would have shown the timer.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("tasks"));

        // From the timer, and back to it.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Over the stats, Esc closes the shortcuts first.
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QCOMPARE(w.view(), QString("timer"));

        // Looking at the stats cost nothing.
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void tInTheStatsDoesWhatItWouldHaveDoneInTheViewUnderneath()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));

        // Shown from the task list, where T shows the timer.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        // Shown from the timer, where T shows the task list.
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));

        // T goes between the two as ever after that, and the way back from
        // the stats is to the view they are shown from now.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(!w.rig.backend->running());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void pomoNeverOpensOnTheStats()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QSignalSpy quit(&w.engine, &QQmlEngine::quit);

        // The window is closed over the stats while a focus phase runs,
        // which keeps Pomo going. It comes back on the timer, as it does
        // for anything under way.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QCOMPARE(quit.count(), 0);
        w.rig.pass(60000);
        w.window->show();
        QTRY_COMPARE(w.view(), QString("timer"));

        // With nothing under way it comes back on the task list, also
        // when the stats were shown from the timer.
        QTest::keyClick(w.window, Qt::Key_R);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("stats"));
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_COMPARE(quit.count(), 1);
        w.window->show();
        QTRY_COMPARE(w.view(), QString("tasks"));
        // And the way back from the stats is to there.
        QTest::keyClick(w.window, Qt::Key_G);
        QTest::keyClick(w.window, Qt::Key_G);
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(StatsViewTests)
#include "stats_view_tests.moc"
