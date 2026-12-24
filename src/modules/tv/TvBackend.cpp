#include "TvBackend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>

namespace {
const QStringList kVideoFilters = {
    "*.mp4", "*.mkv", "*.avi", "*.mov", "*.m4v", "*.webm",
    "*.wmv", "*.flv", "*.f4v", "*.mpg", "*.mpeg", "*.vob", "*.iso"
};
}

TvBackend::TvBackend(const QString &dataRoot, QObject *parent)
    : QObject(parent), m_dataRoot(dataRoot), m_mediaRoot(dataRoot + "/tv") {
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

QString TvBackend::mediaRoot() const {
    return m_mediaRoot;
}

void TvBackend::setMediaRoot(const QString &path) {
    m_mediaRoot = path.isEmpty() ? m_dataRoot + "/tv" : path;
    QDir().mkpath(m_mediaRoot);
    qDebug("[TV] media root: %s", qPrintable(m_mediaRoot));
}

QVariantList TvBackend::getVideoFiles() const {
    QVariantList result;
    QDir dir(m_mediaRoot);
    if (!dir.exists()) {
        qWarning("[TV] media directory does not exist: %s", qPrintable(m_mediaRoot));
        return result;
    }

    const QFileInfoList files = dir.entryInfoList(kVideoFilters, QDir::Files, QDir::Name);
    qInfo("[TV] media directory=%s files=%lld", qPrintable(m_mediaRoot),
          static_cast<long long>(files.size()));
    for (const QFileInfo &file : files) {
        result.append(QVariantMap{
            {"name", file.fileName()},
            {"path", file.absoluteFilePath()}
        });
    }
    return result;
}

void TvBackend::onSettingChanged(const QString &moduleId, const QString &key,
                                 const QVariant &value) {
    if (moduleId == QLatin1String("com.240mp.tv") &&
        key == QLatin1String("media_directory"))
        setMediaRoot(value.toString());
}
