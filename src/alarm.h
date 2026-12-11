#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QString>

class Backend;

// Rings when a phase runs out, so the end of a focus session or a break is
// heard even when its notification isn't seen: behind a fullscreen window,
// or from across the room. It plays the desktop sound theme's alarm clock,
// or the file pomo.conf names under alarm/sound, and stops as soon as the
// timer is touched. Left unanswered, it rings again every few minutes, a
// few times, so someone who stepped away for the break is called back.
// Muted, it shows the desktop's on-screen display instead, which a
// fullscreen window doesn't hide the way it hides a notification.
class Alarm : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // The player, pw-play or paplay on the desktop, rings it, and the
    // display, omarchy-osd, shows it while it is off. With no player it rings
    // nothing and reports nothing, and with no display nothing is shown. A
    // player handed over that is missing is reported.
    explicit Alarm(Backend *backend, const QString &player = {}, const QString &display = {},
                   QObject *parent = nullptr);
    ~Alarm() override;

    bool enabled() const { return m_enabled; }
    bool ringing() const { return m_player.state() != QProcess::NotRunning; }
    QString error() const;

    // The file a ring plays when this phase runs out; empty when the sound
    // theme has no alarm. The end of a break may have a sound of its own.
    QString sound(int phase = 0) const;
    // How often an unanswered alarm rings again, and how many times.
    void setRepeat(int everyMs, int times);

    Q_INVOKABLE void toggle();
    void setEnabled(bool enabled);
    void ring(int phase = 0);
    void stop();

signals:
    void changed();

private:
    enum Trouble { None, Missing, Failed };
    void report(Trouble trouble, const QString &what = {});
    void timeUp(int phase);
    QString setting(const QString &key) const;

    QPointer<Backend> m_backend;
    QString m_settingsFile;
    QString m_program;
    QString m_display;
    QTimer m_again;
    int m_phase = 0, m_rings = 0, m_times = 3;
    QProcess m_player;
    bool m_enabled = true;
    bool m_stopped = false;
    // Kept as what went wrong rather than as a sentence, so the sentence
    // follows a language switch.
    Trouble m_trouble = None;
    QString m_what;
};
