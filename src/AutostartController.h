#pragma once

#include <QObject>
#include <QString>

class AutostartController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    enum State { Unknown, Disabled, Enabled };
    Q_ENUM(State)
    using QObject::QObject;

    State state() const { return m_state; }
    bool enabled() const { return m_state == Enabled; }
    bool known() const { return m_state != Unknown; }
    QString error() const { return m_error; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setEnabled(bool enabled);

signals:
    void changed();

private:
    void publish(State state, const QString &error);
    State m_state = Unknown;
    QString m_error;
};
