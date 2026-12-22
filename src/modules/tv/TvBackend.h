#pragma once

#include <QObject>
#include <QVariantList>

class TvBackend : public QObject {
    Q_OBJECT
public:
    explicit TvBackend(const QString &dataRoot, QObject *parent = nullptr);

    Q_INVOKABLE QVariantList getVideoFiles() const;
    Q_INVOKABLE QString mediaRoot() const;
    Q_INVOKABLE void setMediaRoot(const QString &path);

public slots:
    void onSettingChanged(const QString &moduleId, const QString &key, const QVariant &value);

private:
    QString m_dataRoot;
    QString m_mediaRoot;
};
