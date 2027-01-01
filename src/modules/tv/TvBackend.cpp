#include "TvBackend.h"
#include "../../util/MpvLocator.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QStandardPaths>

TvBackend::TvBackend(const QString &appRoot, const QString &dataRoot, QObject *parent)
    : QObject(parent)
    , m_simulatorRoot(appRoot + "/third_party/tv-simulator")
    , m_dataRoot(dataRoot)
    , m_mediaRoot(dataRoot + "/tv")
{
    QFile file(m_dataRoot + "/config.json");
    if (file.open(QIODevice::ReadOnly)) {
        QJsonObject cfg = QJsonDocument::fromJson(file.readAll()).object();
        const QString dir = cfg["modules"].toObject()["com.240mp.tv"].toObject()
                                ["media_directory"].toString();
        if (!dir.isEmpty())
            setMediaRoot(dir);
    }
    QDir().mkpath(m_mediaRoot);
}

TvBackend::~TvBackend() {
    stopSimulator();
}

QString TvBackend::mediaRoot() const {
    return m_mediaRoot;
}

void TvBackend::setMediaRoot(const QString &path) {
    m_mediaRoot = path.isEmpty() ? m_dataRoot + "/tv" : path;
    QDir().mkpath(m_mediaRoot);
    qDebug("[TV] media root: %s", qPrintable(m_mediaRoot));
}

QString TvBackend::problem() const {
    if (QStandardPaths::findExecutable("python3").isEmpty())
        return QStringLiteral("PYTHON 3 IS NOT INSTALLED");
    if (!QFile::exists(m_simulatorRoot + "/tvsim/player/mpv_tv.py"))
        return QStringLiteral("THE TV SIMULATOR IS MISSING");
    return {};
}

void TvBackend::startSimulator(const QString &mpvSocket) {
    stopSimulator();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONPATH", m_simulatorRoot);
    env.insert("PYTHONUNBUFFERED", "1");
    m_process->setProcessEnvironment(env);

    QProcess *process = m_process;
    connect(process, &QProcess::readyRead, this, [process] {
        const QList<QByteArray> lines = process->readAll().trimmed().split('\n');
        for (const QByteArray &line : lines)
            qInfo("[TV] %s", line.constData());
    });
    const auto ended = [this, process] {
        process->deleteLater();
        if (m_process == process)
            m_process = nullptr;
    };
    connect(process, &QProcess::finished, this, [this, ended](int code, QProcess::ExitStatus status) {
        ended();
        if (code != 0 || status != QProcess::NormalExit) {
            qWarning("[TV] the simulator failed with code %d", code);
            emit simulatorFailed();
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, ended](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        ended();
        qWarning("[TV] the simulator could not be started");
        emit simulatorFailed();
    });
    process->start("python3", {"-m", "tvsim.player.mpv_tv",
                               "--socket", mpvSocket,
                               "--data", m_dataRoot + "/tv-simulator",
                               "--media", m_mediaRoot,
                               "--mpv", mpvbin::locate(),
                               "--first-name", "ORF 1"});
}

void TvBackend::stopSimulator() {
    if (!m_process)
        return;
    QProcess *process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    process->terminate();
    if (!process->waitForFinished(1000))
        process->kill();
    process->deleteLater();
}

void TvBackend::onSettingChanged(const QString &moduleId, const QString &key,
                                 const QVariant &value) {
    if (moduleId == QLatin1String("com.240mp.tv") &&
        key == QLatin1String("media_directory"))
        setMediaRoot(value.toString());
}
