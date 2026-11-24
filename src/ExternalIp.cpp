#include "ExternalIp.h"
#include "BoundedReply.h"

#include <QHostAddress>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

ExternalIp::ExternalIp(bool enabled, QObject *parent)
    : QObject(parent), m_enabled(enabled),
      m_status(enabled ? QStringLiteral("Not checked") : QStringLiteral("Disabled"))
{
    m_timer.setInterval(5 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &ExternalIp::refresh);
    if (m_enabled) {
        m_timer.start();
        QTimer::singleShot(0, this, &ExternalIp::refresh);
    }
}

void ExternalIp::setEnabled(bool enabled)
{
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    if (enabled) {
        m_status = QStringLiteral("Not checked");
        m_timer.start();
        if (!m_busy) QTimer::singleShot(0, this, &ExternalIp::refresh);
    } else {
        m_timer.stop();
        if (auto *reply = m_reply.data()) {
            m_reply.clear();
            // Do not accept a completion from an earlier opt-in session.
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
            reply->deleteLater();
        }
        m_busy = false;
        m_address.clear();
        m_status = QStringLiteral("Disabled");
    }
    Q_EMIT changed();
}

void ExternalIp::refresh()
{
    if (!m_enabled || m_busy) {
        return;
    }
    m_busy = true;
    m_status = QStringLiteral("Checking…");

    // Optional public IPv4 lookup, initiated only after explicit opt-in.
    // The separate GitHub release checker runs only on a button click.
    QNetworkRequest request(QUrl(QStringLiteral("https://api4.ipify.org")));
    request.setTransferTimeout(5000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    QNetworkReply *reply = m_manager.get(request);
    m_reply = reply;
    BoundedReply::watch(reply, this, 64, 5000, [this, reply](const BoundedReply::Result &result) {
        if (m_reply.data() != reply) { reply->deleteLater(); return; }
        m_reply.clear();
        const bool networkOk = reply->error() == QNetworkReply::NoError
                               && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const QByteArray &response = result.data;
        const QString candidate = QString::fromLatin1(response).trimmed();
        QHostAddress parsed;
        const bool addressOk = networkOk && !result.oversized && !result.timedOut
                               && parsed.setAddress(candidate)
                               && parsed.protocol() == QAbstractSocket::IPv4Protocol;
        if (!m_enabled) {
            m_busy = false;
            Q_EMIT changed();
            reply->deleteLater();
            return;
        }
        if (addressOk) {
            m_address = candidate;
            m_status = QStringLiteral("Current");
        } else {
            // Do not discard last known address on temporary failure.
            m_status = m_address.isEmpty() ? QStringLiteral("Unavailable")
                                           : QStringLiteral("Stale — lookup failed");
        }
        m_busy = false;
        Q_EMIT changed();
        reply->deleteLater();
    });
    Q_EMIT changed();
}
