#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QPointer>
#include <QNetworkReply>

class ExternalIp final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)

public:
    explicit ExternalIp(bool enabled, QObject *parent = nullptr);
    QString address() const { return m_address; }
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    friend class NetworkReplyTest;
    bool m_enabled;
    bool m_busy = false;
    QString m_address;
    QString m_status;
    QNetworkAccessManager m_manager;
    QTimer m_timer;
    QPointer<QNetworkReply> m_reply;
};
