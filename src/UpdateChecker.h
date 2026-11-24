#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

// Manual-only, read-only GitHub release lookup. No network request is made
// until the user presses Check for Updates on the About page.
class UpdateChecker final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY changed)

public:
    explicit UpdateChecker(QString installedVersion, QObject *parent = nullptr);

    bool checking() const { return m_checking; }
    QString statusText() const { return m_statusText; }
    bool updateAvailable() const { return m_updateAvailable; }
    QString latestVersion() const { return m_latestVersion; }

    // -2: malformed version; -1: older; 0: same; +1: newer.
    static int compareReleaseVersions(const QString &tag, const QString &installed);

    Q_INVOKABLE void checkNow();

signals:
    void changed();

private:
    const QString m_installedVersion;
    QNetworkAccessManager m_network;
    bool m_checking = false;
    bool m_updateAvailable = false;
    QString m_latestVersion;
    QString m_statusText = QStringLiteral("Click Check for Updates to look for a published GitHub release.");
};
