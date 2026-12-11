#include "rig.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// Copies a folder and everything in it, when there is one. What is copied
// is only read.
static void copyFolder(const QString &from, const QString &to)
{
    if (!QFileInfo(from).isDir())
        return;
    QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next(), copy = to + file.mid(from.size());
        QDir().mkpath(QFileInfo(copy).absolutePath());
        QFile::copy(file, copy);
    }
}

// Made before main(), so before any test class has a say.
const Guard guard;

Guard::Guard()
{
    QTemporaryDir dir(QDir::tempPath() + "/pomo-guard-XXXXXX");
    if (!dir.isValid()) {
        // No test runs where nothing stands in for the desktop's programs.
        std::fprintf(stderr, "FAIL!  : The guard could make no folder in %s: %s\n", qPrintable(QDir::tempPath()),
                     qPrintable(dir.errorString()));
        std::_Exit(1);
    }
    dir.setAutoRemove(false);
    folder = dir.path();
    standIns = folder + "/bin";
    reached = folder + "/reached";
    home = folder + "/home";
    config = home + "/.config";
    state = home + "/.local/state";
    runtime = folder + "/run";

    for (const QString &made : {standIns, config, state, runtime})
        QDir().mkpath(made);
    QFile::setPermissions(runtime, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    for (const char *program : Desktop::programs)
        script(standIn(program), "echo \"" + QByteArray(program) + " $*\" >> '" + reached.toUtf8() + "'\nexit 1\n");

    // The platform theme a session may have Qt load, Omarchy's qtengine,
    // reads the font from its config, and with none the window falls back
    // to another font, which lays the window out otherwise than the tests
    // were written for. So its folder comes along from the desktop's config
    // folder, while Qt has yet to start: read, never written, and nothing
    // else of the desktop's home is reached.
    QString desktopConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (desktopConfig.isEmpty())
        desktopConfig = QDir::homePath() + "/.config";
    copyFolder(desktopConfig + "/qtengine", config + "/qtengine");

    const QByteArray path = qgetenv("PATH");
    qputenv("PATH", path.isEmpty() ? standIns.toUtf8() : standIns.toUtf8() + ':' + path);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", config.toUtf8());
    qputenv("XDG_STATE_HOME", state.toUtf8());
    qputenv("XDG_RUNTIME_DIR", runtime.toUtf8());
}

// What the stand-ins were asked, from their notes: each call with its
// program first, as in "gh search issues".
static QString calls(const QString &notes)
{
    return notes.trimmed().split('\n').join("; ");
}

// After main(), where Qt may have let go of what reading a file takes, so
// in plain C++. A stand-in reached outside a test, or in a class's own
// cleanup(), was reported by no cleanup() of PomoTest's: it fails the
// program, which can't then return what main() returned.
Guard::~Guard()
{
    std::string notes;
    if (std::ifstream file{reached.toStdString()})
        notes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    std::error_code ignored;
    std::filesystem::remove_all(folder.toStdString(), ignored);
    if (notes.empty())
        return;
    std::fprintf(stderr, "FAIL!  : Reached the guard's stand-in for a program of the desktop, which no cleanup() "
                         "reported: %s\n", qPrintable(calls(QString::fromStdString(notes))));
    std::fflush(nullptr);
    std::_Exit(1);
}

void PomoTest::initTestCase()
{
    QQuickStyle::setStyle("Material");
    // The guard was set up before main(), whatever the test class declares.
    for (const char *program : Desktop::programs)
        QCOMPARE(QStandardPaths::findExecutable(program), guard.standIn(program));
    QCOMPARE(QDir::homePath(), guard.home);
    QCOMPARE(qEnvironmentVariable("XDG_CONFIG_HOME"), guard.config);
    QCOMPARE(qEnvironmentVariable("XDG_STATE_HOME"), guard.state);
    QCOMPARE(qEnvironmentVariable("XDG_RUNTIME_DIR"), guard.runtime);
    // Qt turns down a runtime folder that others may open, and finds one of
    // its own.
    QCOMPARE(QFile::permissions(guard.runtime),
             QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadUser | QFile::WriteUser
                 | QFile::ExeUser);
    QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation), guard.runtime);
    QVERIFY(guard.folder.startsWith(QDir::tempPath() + '/'));
}

void PomoTest::cleanup()
{
    const QString reached = readFile(guard.reached).trimmed();
    QFile::remove(guard.reached);
    QVERIFY2(reached.isEmpty(), qPrintable("Reached the guard's stand-in for a program of the desktop, where a test "
                                           "hands Pomo one of its own: " + calls(reached)));
}

void PomoTest::write(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}
