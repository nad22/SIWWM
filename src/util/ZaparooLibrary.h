#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>

class AppCore;
class QProcess;

// Keeps Zaparoo Core's media database in step with SIWWM's media folders.
//
// Zaparoo only scans folders named in a launcher file and only when it is told to. This
// writes that file from the folders set in SIWWM, and asks for a scan at startup, when a
// folder setting changes, and when files are added or removed. Does nothing if Zaparoo
// is not installed.
class ZaparooLibrary : public QObject {
    Q_OBJECT
public:
    ZaparooLibrary(const QString &dataRoot, AppCore *appCore, std::function<bool()> playing,
                   QObject *parent = nullptr);
    ~ZaparooLibrary() override;

private:
    QStringList mediaFolders() const;
    void writeLauncher();
    void watchFolders();
    void update();
    void runNext();

    QString m_dataRoot;
    QString m_program;
    AppCore *m_appCore;
    std::function<bool()> m_playing;
    QFileSystemWatcher m_watcher;
    QTimer m_updateTimer;
    QProcess *m_process = nullptr;
    QList<QStringList> m_commands;
    int m_failures = 0;
};
