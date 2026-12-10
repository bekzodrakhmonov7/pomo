#include "rig.h"

// The end of a phase: the alarm, the notification, and what answers them.
class AlarmTests : public PomoTest {
    Q_OBJECT

private slots:
    void aFinishedPhaseRingsTheAlarm()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_COMPARE(readFile(bell.played), bell.sound + "\n");

        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.played), bell.sound + "\n" + bell.sound + "\n");
        QTRY_VERIFY(!bell.alarm->ringing());
        QVERIFY(bell.alarm->error().isEmpty());
    }

    void anUnansweredAlarmRingsAgainAFewTimes()
    {
        Bell bell;
        bell.alarm->setRepeat(60, 2);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QVERIFY(bell.rig.backend->waiting());
        QTRY_COMPARE(readFile(bell.played).count('\n'), 3);
        QTest::qWait(300);
        QCOMPARE(readFile(bell.played).count('\n'), 3);

        // Answered, it is not rung for again.
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.played).count('\n'), 4);
        bell.rig.backend->toggle();
        QVERIFY(!bell.rig.backend->waiting());
        QTest::qWait(300);
        QCOMPARE(readFile(bell.played).count('\n'), 4);
    }

    void aMutedAlarmShowsItselfInstead()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_COMPARE(readFile(bell.played), bell.sound + "\n");
        QTest::qWait(200);
        QVERIFY(!QFile::exists(bell.shown));

        bell.alarm->setEnabled(false);
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.shown), QString("-m Time to focus -d 6000\n"));
    }

    void theEndOfABreakMayHaveItsOwnSoundAndVolume()
    {
        Bell bell;
        const QString gong = bell.rig.dir.filePath("gong, soft.oga");
        writeFile(gong, "any file will do");
        // Written the way a person would, unquoted, comma and all.
        QFile conf(bell.rig.dir.filePath("pomo.conf"));
        QVERIFY(conf.open(QIODevice::Append));
        conf.write("sound_break=" + gong.toUtf8() + "\nvolume=40\n");
        conf.close();

        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_COMPARE(readFile(bell.played), "--volume=0.40 " + bell.sound + "\n");
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_COMPARE(readFile(bell.played), "--volume=0.40 " + bell.sound + "\n--volume=0.40 " + gong + "\n");
    }

    void aWaitingPhaseIsAnsweredByAnyTouch()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(rig.backend->waiting());
        QCOMPARE(rig.backend->waitingSince(), rig.now);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
        QVERIFY(rig.dismissed.isEmpty());

        // Starting the break takes the notification down with it.
        rig.backend->toggle();
        QVERIFY(!rig.backend->waiting());
        QCOMPARE(rig.dismissed, QStringList{"Time for a break"});

        // A skip is not a phase running out: nothing waits.
        rig.backend->skip();
        QVERIFY(!rig.backend->waiting());
    }

    void skippingOrRestartingNeverRings()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.backend->skip();
        bell.rig.backend->reset();
        QVERIFY(!bell.alarm->ringing());
        QVERIFY(!QFile::exists(bell.played));
    }

    void touchingTheTimerStopsTheAlarm()
    {
        Bell bell(30);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_VERIFY(QFile::exists(bell.played));
        QVERIFY(bell.alarm->ringing());

        bell.rig.backend->toggle();
        QTRY_VERIFY(!bell.alarm->ringing());
        QVERIFY(bell.alarm->error().isEmpty());
    }

    void aMutedAlarmStaysSilentAndIsRemembered()
    {
        Bell bell(30);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_VERIFY(QFile::exists(bell.played));

        // Muting cuts off a ring that is under way, too.
        bell.alarm->toggle();
        QVERIFY(!bell.alarm->enabled());
        QTRY_VERIFY(!bell.alarm->ringing());
        QFile::remove(bell.played);

        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        // Shown instead, and not played.
        QTRY_COMPARE(readFile(bell.shown), QString("-m Time to focus -d 6000\n"));
        QVERIFY(!bell.alarm->ringing());
        QVERIFY(!QFile::exists(bell.played));

        Alarm reopened(bell.rig.backend.get(), "true");
        QVERIFY(!reopened.enabled());
    }

    void noAlarmForAPhaseThatEndedWhileTheComputerSlept()
    {
        Bell bell;
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000 + 3600000);
        QCOMPARE(bell.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(bell.rig.notes, QStringList{"Time for a break"});
        QVERIFY(!bell.alarm->ringing());
        QVERIFY(!QFile::exists(bell.played));
    }

    void reportsAMissingAlarmSound()
    {
        Bell bell;
        QFile::remove(bell.sound);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QVERIFY(bell.alarm->error().contains(bell.sound));
        QVERIFY(!QFile::exists(bell.played));

        // The next ring that works takes the complaint back, once its player
        // has started.
        writeFile(bell.sound, "any file will do");
        bell.rig.backend->toggle();
        bell.rig.pass(5 * 60000);
        QTRY_VERIFY(bell.alarm->error().isEmpty());
    }

    void reportsAPlayerThatIsMissingOrFails()
    {
        Bell bell(0, 1);
        bell.rig.backend->toggle();
        bell.rig.pass(25 * 60000);
        QTRY_VERIFY(bell.alarm->error().contains("player couldn't play"));

        Alarm missing(bell.rig.backend.get(), bell.rig.dir.filePath("no-such-player"));
        missing.ring();
        QTRY_VERIFY(missing.error().contains("no-such-player is missing"));
    }

    void aMissingPlayerStaysReportedFromOneRingToTheNext()
    {
        // The sound is there, and the player handed over isn't, as a bare
        // pw-play isn't where it is not installed. Each time the trouble
        // changes, the window and the bar are told what it says now.
        Rig rig;
        const QString sound = rig.dir.filePath("ring.oga");
        writeFile(sound, "any file will do");
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("alarm/sound", sound);
        QStringList told;
        Alarm alarm(rig.backend.get(), rig.dir.filePath("no-such-player"));
        QObject::connect(&alarm, &Alarm::changed, [&] { told << alarm.error(); });
        const QString missing = "Couldn't ring the alarm: no-such-player is missing.";

        rig.backend->toggle();
        rig.pass(25 * 60000);
        QTRY_COMPARE(told, QStringList{missing});

        // The ring at the end of the break finds it missing too, and the
        // trouble isn't taken back and told again in between.
        rig.backend->toggle();
        rig.pass(5 * 60000);
        QTest::qWait(200);
        QCOMPARE(told, QStringList{missing});
    }

    void anAlarmWithNoPlayerRingsNothingAndReportsNothing()
    {
        // A sound to play, and no player to play it with. A player looked up
        // on the PATH would be the guard's stand-in.
        Rig rig;
        const QString sound = rig.dir.filePath("ring.oga");
        writeFile(sound, "any file will do");
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("alarm/sound", sound);
        Alarm alarm(rig.backend.get());
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(!alarm.ringing());
        QTest::qWait(200);
        QVERIFY(alarm.error().isEmpty());
    }

    void reportsAMissingNotifier()
    {
        Rig rig;
        rig.notifierWorks = false;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(!rig.backend->error().isEmpty());
    }

    void aTimerHandedNoNotifierSendsNothingAndTakesNothingDown()
    {
        // A timer handed neither, as a look's is. A notification it sent by
        // itself would go through the guard's stand-in for Omarchy's sender,
        // and be taken down through its stand-in for the shell.
        QTemporaryDir dir;
        qint64 now = march(10, 12);
        Backend timer(dir.filePath("pomo.conf"), [&now] { return now; });
        timer.toggle();
        now += 25 * 60000;
        timer.tick();
        QVERIFY(timer.waiting());
        // Answered: the break starts.
        timer.toggle();
        QVERIFY(!timer.waiting());
        QTest::qWait(200);
        QVERIFY(timer.error().isEmpty());
    }
};

QTEST_MAIN(AlarmTests)
#include "alarm_tests.moc"
