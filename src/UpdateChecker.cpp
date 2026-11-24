#include "UpdateChecker.h"
#include "BoundedReply.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QVersionNumber>
#include <utility>

namespace {
QVersionNumber parseStrictVersion(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral(R"(^v?(\d+)\.(\d+)\.(\d+)$)"));
    const auto match = pattern.match(text);
    if (!match.hasMatch())
        return {};
    bool firstOk = false;
    bool secondOk = false;
    bool thirdOk = false;
    const int major = match.captured(1).toInt(&firstOk);
    const int minor = match.captured(2).toInt(&secondOk);
    const int patch = match.captured(3).toInt(&thirdOk);
    if (!firstOk || !secondOk || !thirdOk)
        return {};
    return QVersionNumber({major, minor, patch});
}
} // namespace

UpdateChecker::UpdateChecker(QString installedVersion, QObject *parent)
    : QObject(parent), m_installedVersion(std::move(installedVersion)), m_network(this)
{
}

int UpdateChecker::compareReleaseVersions(const QString &tag, const QString &installed)
{
    const QVersionNumber available = parseStrictVersion(tag);
    const QVersionNumber current = parseStrictVersion(installed);
    if (available.isNull() || current.isNull())
        return -2;
    const int result = QVersionNumber::compare(available, current);
    return (result > 0) ? 1 : ((result < 0) ? -1 : 0);
}

void UpdateChecker::checkNow()
{
    if (m_checking)
        return;

    m_checking = true;
    m_updateAvailable = false;
    m_latestVersion.clear();
    m_statusText = QStringLiteral("Checking published GitHub releases…");
    emit changed();

    QNetworkRequest request(QUrl(QStringLiteral(
        "https://api.github.com/repos/JPetovello/sidebar-diagnostics-kde/releases/latest")));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "SidebarDiagnosticsKDE-manual-update-check");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(8000);

    QNetworkReply *reply = m_network.get(request);
    BoundedReply::watch(reply, this, 65536, 8000, [this, reply](const BoundedReply::Result &result) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = reply->error();
        const QByteArray &data = result.data;
        reply->deleteLater();

        m_checking = false;
        if (result.oversized) {
            m_statusText = QStringLiteral("GitHub returned more release data than expected.");
        } else if (result.timedOut) {
            m_statusText = QStringLiteral("GitHub release check timed out. Try again later.");
        } else if (status == 404) {
            m_statusText = QStringLiteral("No accessible public GitHub release found. The repository may be private or no release has been published.");
        } else if (status == 403 || status == 429) {
            m_statusText = QStringLiteral("GitHub could not complete the check (access or rate limit). Try later.");
        } else if (status != 200 || error != QNetworkReply::NoError) {
            m_statusText = QStringLiteral("Unable to check GitHub releases. Check your connection.");
        } else {
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
            const QString tag = doc.isObject()
                ? doc.object().value(QStringLiteral("tag_name")).toString() : QString();
            const int comparison = compareReleaseVersions(tag, m_installedVersion);
            if (parseError.error != QJsonParseError::NoError || comparison == -2) {
                m_statusText = QStringLiteral("GitHub returned an unrecognized release version.");
            } else {
                m_latestVersion = tag.startsWith(QLatin1Char('v'))
                    ? tag : QStringLiteral("v") + tag;
                m_updateAvailable = comparison > 0;
                m_statusText = m_updateAvailable
                    ? QStringLiteral("%1 is available. Download and install it manually from GitHub Releases.")
                          .arg(m_latestVersion)
                    : QStringLiteral("No newer published release found. Installed: v%1.")
                          .arg(m_installedVersion);
            }
        }
        emit changed();
    });
}
