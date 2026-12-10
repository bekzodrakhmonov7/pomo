#include "rig.h"

// A PATH of nothing but stand-ins for the programs of the desktop: one for
// each of Desktop::programs but those left out, which does nothing but fail.
// What the app's description looks for is found here or nowhere, whatever
// the computer that runs the tests has on its own PATH, which is put back
// when this goes.
struct StandIns {
    QTemporaryDir dir;
    QByteArray before = qgetenv("PATH");
    explicit StandIns(const QStringList &leftOut = {}) {
        for (const char *program : Desktop::programs) {
            if (!leftOut.contains(program))
                script(dir.filePath(program), "exit 1\n");
        }
        qputenv("PATH", dir.path().toUtf8());
    }
    ~StandIns() { qputenv("PATH", before); }
};

// What a description says: a line for each field that isn't left alone,
// with the path or the program it names, or the switch it turns. A new field
// of Desktop needs its line here.
static QStringList fields(const Desktop &desktop)
{
    QStringList lines;
    const std::pair<const char *, QString> paths[] = {
        {"languageFile", desktop.languageFile}, {"themeDirectory", desktop.themeDirectory},
        {"runtimeDirectory", desktop.runtimeDirectory}, {"alarmPlayer", desktop.alarmPlayer},
        {"quietShell", desktop.quietShell}, {"controlShell", desktop.controlShell}, {"gh", desktop.gh}};
    for (const auto &[field, path] : paths) {
        if (!path.isEmpty())
            lines << QString(field) + " " + path;
    }
    if (desktop.githubOffline)
        lines << "githubOffline";
    if (!desktop.hooks)
        lines << "no hooks";
    return lines;
}

// The description of the desktop a Pomo runs on, as the app takes it for the
// desktop and for a look. These tests look programs up, and run none.
class DesktopTests : public PomoTest {
    Q_OBJECT

private slots:
    void theAppsDesktopHasOmarchyShellRefreshTheBar()
    {
        StandIns path;
        QCOMPARE(fields(Desktop::ofThisComputer()),
                 QStringList{"controlShell " + path.dir.filePath("omarchy-shell")});
    }

    void withoutOmarchyShellTheAppsDesktopRefreshesNoBar()
    {
        StandIns path({"omarchy-shell"});
        QCOMPARE(fields(Desktop::ofThisComputer()), QStringList());
    }

    void aLookRunsNoGhAndNoHooksAndHandsTrueForThePlayerAndTheShell()
    {
        // Every program is there to be found, and a look looks for none.
        StandIns path;
        QCOMPARE(fields(Desktop::forALook("/tmp/look")),
                 (QStringList{"runtimeDirectory /tmp/look/run", "alarmPlayer true", "quietShell true", "githubOffline",
                              "no hooks"}));
    }
};

QTEST_MAIN(DesktopTests)
#include "desktop_tests.moc"
