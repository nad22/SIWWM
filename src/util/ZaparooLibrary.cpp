#include "ZaparooLibrary.h"
#include "../AppCore.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

namespace {
constexpr int kSettingDelayMs = 2000;
constexpr int kFilesDelayMs   = 30000;   // lets a copy of many files finish
constexpr int kRetryMs        = 30000;   // Zaparoo may still be starting, or scanning
constexpr int kMaxFailures    = 10;
constexpr int kMaxWatched     = 1000;
constexpr int kCommandTimeoutMs = 60000;

QString tomlString(QString s) {
    return '"' + s.replace('\\', "\\\\").replace('"', "\\\"") + '"';
}
}

ZaparooLibrary::ZaparooLibrary(const QString &dataRoot, AppCore *appCore,
                               std::function<bool()> playing, QObject *parent)
    : QObject(parent)
    , m_dataRoot(dataRoot)
    , m_program(QDir::homePath() + "/.local/bin/zaparoo")
    , m_appCore(appCore)
    , m_playing(std::move(playing))
{
    if (!QFileInfo(m_program).isExecutable())
        return;
    m_updateTimer.setSingleShot(true);
    connect(&m_updateTimer, &QTimer::timeout, this, &ZaparooLibrary::update);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        m_failures = 0;
        m_updateTimer.start(kFilesDelayMs);
    });
    connect(m_appCore, &AppCore::moduleSettingChanged, this,
            [this](const QString &, const QString &key, const QVariant &) {
        if (key != QLatin1String("media_directory"))
            return;
        m_failures = 0;
        m_updateTimer.start(kSettingDelayMs);
    });
    m_updateTimer.start(kSettingDelayMs);
}

ZaparooLibrary::~ZaparooLibrary() {
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

QStringList ZaparooLibrary::mediaFolders() const {
    static const QList<QPair<QString, QString>> modules = {
        {"com.240mp.local_files", "/media"},
        {"com.240mp.tv", "/tv"},
        {"com.240mp.ambient_mode", "/ambient"},
    };
    QStringList folders;
    for (const auto &module : modules) {
        const QString set = m_appCore->get_setting(module.first, "media_directory").toString();
        folders << QDir::cleanPath(set.isEmpty() ? m_dataRoot + module.second : set);
    }
    folders.removeDuplicates();
    return folders;
}

void ZaparooLibrary::writeLauncher() {
    QStringList dirs;
    for (const QString &folder : mediaFolders())
        dirs << "  " + tomlString(folder);
    const QByteArray content = QStringLiteral(
        "# Written by SIWWM from its media folder settings; changes are overwritten.\n"
        "[[launchers.custom]]\n"
        "id = \"SIWWM\"\n"
        "system = \"Video\"\n"
        "media_dirs = [\n%1\n]\n"
        "file_exts = [\".mp4\", \".mkv\", \".avi\", \".mov\", \".m4v\", \".webm\", \".wmv\", \".flv\", "
        "\".f4v\", \".mpg\", \".mpeg\", \".vob\", \".iso\"]\n"
        "execute = \"/usr/local/bin/siwwm --play-media \\\"[[media_path]]\\\"\"\n"
        "lifecycle = \"blocking\"\n").arg(dirs.join(",\n")).toUtf8();

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                        + "/zaparoo/launchers";
    const QString path = dir + "/SIWWM.toml";
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == content)
        return;
    current.close();
    QDir().mkpath(dir);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit()) {
        qWarning("[Zaparoo] cannot write %s: %s", qPrintable(path), qPrintable(file.errorString()));
        return;
    }
    qInfo("[Zaparoo] media folders: %s", qPrintable(mediaFolders().join(", ")));
}

// Listing a large or remote library takes time, so it happens off the UI thread.
void ZaparooLibrary::watchFolders() {
    const QStringList folders = mediaFolders();
    QPointer<ZaparooLibrary> self(this);
    QThread *thread = QThread::create([folders, self] {
        QStringList dirs;
        for (const QString &folder : folders) {
            if (!QFileInfo(folder).isDir())
                continue;
            dirs << folder;
            QDirIterator it(folder, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext() && dirs.size() < kMaxWatched)
                dirs << it.next();
        }
        QMetaObject::invokeMethod(qApp, [self, dirs] {
            if (!self)
                return;
            const QStringList old = self->m_watcher.directories();
            if (!old.isEmpty())
                self->m_watcher.removePaths(old);
            if (!dirs.isEmpty())
                self->m_watcher.addPaths(dirs);
        });
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start(QThread::LowPriority);
}

void ZaparooLibrary::update() {
    // A scan competes with the video for the SD card and the CPU.
    if (m_process || m_playing()) {
        m_updateTimer.start(kRetryMs);
        return;
    }
    writeLauncher();
    watchFolders();
    m_commands = {{"-reload"}, {"-api", "media.generate:{\"systems\":[\"Video\"]}"}};
    runNext();
}

void ZaparooLibrary::runNext() {
    if (m_commands.isEmpty()) {
        m_failures = 0;
        qInfo("[Zaparoo] media scan requested");
        return;
    }
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    QTimer::singleShot(kCommandTimeoutMs, m_process, &QProcess::kill);
    const auto done = [this](bool ok) {
        QProcess *process = m_process;
        if (!process)
            return;
        m_process = nullptr;
        process->deleteLater();
        if (ok) {
            runNext();
            return;
        }
        m_commands.clear();
        const QString output = QString::fromUtf8(process->readAll()).trimmed().right(300);
        if (++m_failures >= kMaxFailures) {
            qWarning("[Zaparoo] media scan failed, giving up: %s", qPrintable(output));
            return;
        }
        qInfo("[Zaparoo] not ready, trying again: %s", qPrintable(output));
        m_updateTimer.start(kRetryMs);
    };
    connect(m_process, &QProcess::finished, this, [done](int code, QProcess::ExitStatus status) {
        done(status == QProcess::NormalExit && code == 0);
    });
    connect(m_process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(false);
    });
    m_process->start(m_program, m_commands.takeFirst());
}
