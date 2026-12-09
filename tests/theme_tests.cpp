#include "rig.h"

// The theme: the desktop's palette, and hearing from Hyprland that it
// changed.
class ThemeTests : public PomoTest {
    Q_OBJECT

private slots:
    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QCOMPARE(theme.background(), QColor("#0e0e10"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        // Quoted or bare, under an older name, with a comment after it.
        write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                 "theme_type = \"dark\"\n"
                                                 "accent = \"#112233\"\n"
                                                 "bg = #fafafa # paper\n"
                                                 "foreground = '#202020'\n");

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QVERIFY(theme.light());

        // A theme that doesn't say is told apart by its background.
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#0c0b0c\"\n");
        QTRY_COMPARE(theme.background(), QColor("#0c0b0c"));
        QVERIFY(!theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads()
    {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString calls = hypr.filePath("calls"), response = hypr.filePath("response.json");
        const QString command = script(hypr.filePath("hyprctl"),
            "echo >> '" + calls.toUtf8() + "'\ncat '" + response.toUtf8() + "'\n");
        auto asked = [&] { return readFile(calls).count('\n'); };
        write(response, "{\"int\":4}");
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(asked(), 2);
        QTRY_COMPARE(theme.radius(), 4);

        // Nothing polls: a new value is not seen until Hyprland says so.
        write(response, "{\"int\":10}");
        QTest::qWait(300);
        QCOMPARE(asked(), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(asked(), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(asked(), 3);
    }

    void themeReachesHyprlandOnceItListens()
    {
        QTemporaryDir dir, hypr;
        const QString response = hypr.filePath("response.json");
        const QString command = script(hypr.filePath("hyprctl"), "cat '" + response.toUtf8() + "'\n");
        write(response, "{\"int\":4}");
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        write(response, "{\"int\":8}");
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }
};

QTEST_MAIN(ThemeTests)
#include "theme_tests.moc"
