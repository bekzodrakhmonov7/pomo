#include "rig.h"

void PomoTest::initTestCase()
{
    QQuickStyle::setStyle("Material");
    // The real gh is signed in as whoever runs the tests, and no test is to
    // run it. Each hands Pomo a stand-in of its own; should one ever leave
    // Pomo to find gh by itself, what it finds is this one, first on the
    // PATH: it goes nowhere and leaves a note, and cleanup() fails the test
    // that got there.
    QVERIFY(m_guard.isValid());
    script(m_guard.filePath("gh"), "echo \"$*\" >> '" + m_guard.filePath("reached").toUtf8() + "'\nexit 1\n");
    qputenv("PATH", m_guard.path().toUtf8() + ":" + qgetenv("PATH"));
    QCOMPARE(QStandardPaths::findExecutable("gh"), m_guard.filePath("gh"));
}

void PomoTest::cleanup()
{
    const QString reached = readFile(m_guard.filePath("reached"));
    QFile::remove(m_guard.filePath("reached"));
    QVERIFY2(reached.isEmpty(), qPrintable("Pomo was left to find gh by itself, and ran: gh " + reached));
}

void PomoTest::write(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}
