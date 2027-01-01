#pragma once

#include <QObject>
#include <QProcess>

// TV mode: runs the TV simulator next to mpv. The simulator (third_party/tv-simulator) is a
// separate GPL-2.0 program; it is only ever started as a process and talks to mpv's IPC socket.
class TvBackend : public QObject {
    Q_OBJECT
public:
    explicit TvBackend(const QString &appRoot, const QString &dataRoot, QObject *parent = nullptr);
    ~TvBackend() override;

    // Empty when the simulator can run, else what is missing.
    Q_INVOKABLE QString problem() const;
    // Call after mpv was launched; the simulator ends by itself when mpv does.
    Q_INVOKABLE void startSimulator(const QString &mpvSocket);
    Q_INVOKABLE QString mediaRoot() const;
    Q_INVOKABLE void setMediaRoot(const QString &path);

signals:
    // It ended although mpv may still be running.
    void simulatorFailed();

public slots:
    void onSettingChanged(const QString &moduleId, const QString &key, const QVariant &value);

private:
    void stopSimulator();

    QString   m_simulatorRoot;
    QString   m_dataRoot;
    QString   m_mediaRoot;
    QProcess *m_process = nullptr;
};
