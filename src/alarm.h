#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

class Backend;

// Rings when a phase runs out, so the end of a focus session or a break is
// heard even when its notification isn't seen: behind a fullscreen window,
// or from across the room. It plays the desktop sound theme's alarm clock,
// or the file pomo.conf names under alarm/sound, and stops as soon as the
// timer is touched.
class Alarm : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // The player is pw-play, or paplay without it; tests pass their own.
    explicit Alarm(Backend *backend, const QString &player = {}, QObject *parent = nullptr);
    ~Alarm() override;

    bool enabled() const { return m_enabled; }
    bool ringing() const { return m_player.state() != QProcess::NotRunning; }
    QString error() const;

    // The file a ring plays; empty when the sound theme has no alarm.
    QString sound() const;

    Q_INVOKABLE void toggle();
    void setEnabled(bool enabled);
    void ring();
    void stop();

signals:
    void changed();

private:
    enum Trouble { None, Missing, Failed };
    void report(Trouble trouble, const QString &what = {});

    QString m_settingsFile;
    QString m_program;
    QProcess m_player;
    bool m_enabled = true;
    bool m_stopped = false;
    // Kept as what went wrong rather than as a sentence, so the sentence
    // follows a language switch.
    Trouble m_trouble = None;
    QString m_what;
};
