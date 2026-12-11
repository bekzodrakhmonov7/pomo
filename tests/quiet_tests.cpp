#include "rig.h"

// Quiet focus: Do Not Disturb while focus runs, and lifting it again
// whatever happens to Pomo or to the shell.
class QuietTests : public PomoTest {
    Q_OBJECT

private slots:
    void focusSilencesNotificationsUntilItEnds()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        QCOMPARE(hush.said(), (QStringList{"isDnd", "setDnd on"}));
        QCOMPARE(hush.state(), QString("on"));
        QVERIFY(QFile::exists(hush.note));

        hush.rig.pass(25 * 60000);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.said(), (QStringList{"isDnd", "setDnd on", "setDnd off"}));
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(!QFile::exists(hush.note));

        // A break is not kept quiet.
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QCOMPARE(hush.said().size(), 3);
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void pausingFocusLetsNotificationsBackIn()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        hush.rig.backend->toggle();
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));

        // Space pressed twice in a row ends where it began, with focus paused.
        hush.rig.backend->toggle();
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QVERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
    }

    void aDoNotDisturbTheUserSetIsLeftAlone()
    {
        Hush hush("on");
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QVERIFY(!hush.quiet->holding());

        hush.rig.pass(25 * 60000);
        QVERIFY(hush.settle());
        QCOMPARE(hush.said(), QStringList{"isDnd"});
        QCOMPARE(hush.state(), QString("on"));
    }

    void theBreakNotificationWaitsForDoNotDisturbToLift()
    {
        Hush hush;
        QString dndWhenNotified;
        hush.rig.onNote = [&] { dndWhenNotified = hush.state(); };
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.rig.pass(25 * 60000);
        // Still on its way: the shell hasn't lifted Do Not Disturb yet.
        QVERIFY(hush.rig.notes.isEmpty());
        QTRY_COMPARE(hush.rig.notes, QStringList{"Time for a break"});
        QCOMPARE(dndWhenNotified, QString("off"));
    }

    void switchingQuietOffLiftsItAndIsRemembered()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.quiet->toggle();
        QVERIFY(!hush.quiet->enabled());
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));

        // Off, focus leaves the shell alone.
        const int calls = hush.said().size();
        hush.rig.backend->toggle();
        hush.rig.backend->toggle();
        QVERIFY(hush.settle());
        QCOMPARE(hush.said().size(), calls);

        hush.open();
        QVERIFY(!hush.quiet->enabled());

        // Back on in the middle of focus, it silences right away.
        hush.quiet->toggle();
        QTRY_VERIFY(hush.quiet->holding());
    }

    void closingPomoLiftsDoNotDisturb()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.quiet.reset();
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(!QFile::exists(hush.note));
    }

    void aShellThatWentAwayDoesNotHoldUpClosing()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        QFile::remove(hush.handed);
        QElapsedTimer closing;
        closing.start();
        hush.quiet.reset();
        QVERIFY2(closing.elapsed() < 1000, qPrintable(QString::number(closing.elapsed()) + " ms"));
        // Still on, with the note, for the next Pomo to lift.
        QVERIFY(QFile::exists(hush.note));
    }

    void aPomoThatWasKilledLiftsWhatItLeftOn()
    {
        // Killed in the middle of focus: Do Not Disturb is on, with the note.
        Hush hush("on", false);
        writeFile(hush.note, "");
        hush.open();
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.said(), QStringList{"setDnd off"});
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(!QFile::exists(hush.note));
    }

    void aPomoKilledInFocusKeepsItQuietWhenFocusIsStillRunning()
    {
        Hush hush("on", false);
        hush.rig.backend->toggle();
        writeFile(hush.note, "");
        hush.open();
        QVERIFY(hush.settle());
        QVERIFY(hush.quiet->holding());
        QVERIFY(hush.said().isEmpty());

        hush.rig.pass(25 * 60000);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
    }

    void reportsAShellThatDoesNotAnswer()
    {
        Hush hush;
        writeFile(hush.broken, "");
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't silence notifications"));
        QVERIFY(!hush.quiet->holding());

        // The notification still goes out, and the next focus that works
        // takes the complaint back.
        hush.rig.pass(25 * 60000);
        QTRY_COMPARE(hush.rig.notes, QStringList{"Time for a break"});
        QFile::remove(hush.broken);
        hush.rig.backend->skip();
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void reportsAMissingShell()
    {
        Hush hush("off", false);
        hush.handed = hush.rig.dir.filePath("no-such-shell");
        hush.open();
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't silence notifications"));
        QVERIFY(!hush.quiet->holding());

        hush.rig.pass(25 * 60000);
        QTRY_COMPARE(hush.rig.notes, QStringList{"Time for a break"});
    }

    void withNoShellQuietFocusAsksNothingAndLetsTheNotificationThroughAtOnce()
    {
        // Handed no shell, as in a look: nobody is asked, nothing is
        // silenced, and there is nothing to report.
        Rig rig;
        Quiet quiet(rig.backend.get());
        rig.backend->toggle();
        QTest::qWait(200);
        QVERIFY(!quiet.holding());
        QVERIFY(quiet.error().isEmpty());

        rig.pass(25 * 60000);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
        QVERIFY(!quiet.holding());
        QVERIFY(quiet.error().isEmpty());
        QVERIFY(!QFile::exists(rig.dir.filePath("silenced")));
    }

    void withNoShellQuietFocusHoldsDoNotDisturbOnlyAsItsNoteSays()
    {
        // Focus runs, and the note beside the timer says Do Not Disturb is
        // held, as a look's files may.
        Rig rig;
        rig.backend->toggle();
        const QString note = rig.dir.filePath("silenced");
        writeFile(note, "");
        Quiet quiet(rig.backend.get());
        QVERIFY(quiet.holding());

        // With nobody to lift it, the end of focus lifts nothing, and its
        // notification doesn't wait for a shell that isn't there.
        rig.pass(25 * 60000);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
        QTest::qWait(200);
        QVERIFY(quiet.holding());
        QVERIFY(quiet.error().isEmpty());
        QVERIFY(QFile::exists(note));
    }

    void reportsADoNotDisturbItCouldNotLift()
    {
        Hush hush;
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        hush.quiet->setRetries({100000});
        writeFile(hush.broken, "");
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't turn notifications back on"));
        QVERIFY(hush.quiet->holding());
        QVERIFY(QFile::exists(hush.note));

        // It tries again the next time focus stops.
        QFile::remove(hush.broken);
        hush.rig.backend->toggle();
        hush.rig.backend->toggle();
        QTRY_VERIFY(!hush.quiet->holding());
        QVERIFY(hush.quiet->error().isEmpty());
        QCOMPARE(hush.state(), QString("off"));
    }

    void aDoNotDisturbItCouldNotLiftIsTriedAgainByItself()
    {
        Hush hush;
        hush.quiet->setRetries({50, 100});
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());

        // The shell is away as focus ends, and for a while after.
        writeFile(hush.broken, "");
        hush.rig.pass(25 * 60000);
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't turn notifications back on"));
        QTest::qWait(400);
        QVERIFY(hush.quiet->holding());
        QCOMPARE(hush.state(), QString("on"));

        // Nothing touches the timer; the break is not left silenced.
        QFile::remove(hush.broken);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void switchingQuietOffLiftsWhatCouldNotBeLifted()
    {
        Hush hush;
        hush.quiet->setRetries({100000});
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->holding());
        writeFile(hush.broken, "");
        hush.rig.backend->toggle();
        QTRY_VERIFY(!hush.quiet->error().isEmpty());

        // Still on, so still said, until D gets it lifted.
        hush.quiet->setEnabled(false);
        QVERIFY(hush.settle());
        QVERIFY(!hush.quiet->error().isEmpty());
        QFile::remove(hush.broken);
        hush.quiet->setEnabled(true);
        QTRY_VERIFY(!hush.quiet->holding());
        QCOMPARE(hush.state(), QString("off"));
        QVERIFY(hush.quiet->error().isEmpty());
    }

    void aShellThatSilencesButSaysItFailedIsStillLifted()
    {
        Hush hush("off", false);
        // It does what it is asked, then reports failure, as a shell that
        // answers too late does.
        hush.handed = script(hush.rig.dir.filePath("late-shell"),
            "echo \"$2${3:+ $3}\" >> '" + hush.calls.toUtf8() + "'\n"
            "case \"$2\" in\n"
            "  isDnd) cat '" + hush.dnd.toUtf8() + "' ;;\n"
            "  setDnd) echo \"$3\" > '" + hush.dnd.toUtf8() + "'; [ \"$3\" = on ] && exit 1; echo \"$3\" ;;\n"
            "esac\n");
        hush.open();
        hush.rig.backend->toggle();
        QTRY_VERIFY(hush.quiet->error().contains("Couldn't silence notifications"));
        QCOMPARE(hush.state(), QString("on"));
        // Kept on the books, with the note a killed Pomo would leave.
        QVERIFY(QFile::exists(hush.note));

        hush.rig.pass(25 * 60000);
        QTRY_COMPARE(hush.state(), QString("off"));
        QTRY_VERIFY(!QFile::exists(hush.note));
    }
};

QTEST_MAIN(QuietTests)
#include "quiet_tests.moc"
