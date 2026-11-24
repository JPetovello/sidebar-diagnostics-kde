#include "BoundedReply.h"
#include "ExternalIp.h"
#include <QtTest>
#include <cstring>

// Deterministic streamed replies: no network, DNS, credentials or live services.
class FakeReply final : public QNetworkReply {
public:
    explicit FakeReply(QObject *parent = nullptr) : QNetworkReply(parent) {
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }
    void append(const QByteArray &data) {
        if (isFinished()) return;
        pending += data;
        emit readyRead();
    }
    void finish() {
        if (isFinished()) return;
        setFinished(true);
        emit finished();
    }
    void abort() override {
        if (isFinished()) return;
        setError(QNetworkReply::OperationCanceledError, QStringLiteral("aborted"));
        finish();
    }
    qint64 bytesAvailable() const override {
        return pending.size() + QNetworkReply::bytesAvailable();
    }
    bool isSequential() const override { return true; }
protected:
    qint64 readData(char *data, qint64 maximum) override {
        const qint64 count = qMin<qint64>(maximum, pending.size());
        if (!count) return isFinished() ? -1 : 0;
        std::memcpy(data, pending.constData(), static_cast<size_t>(count));
        pending.remove(0, count);
        return count;
    }
private:
    QByteArray pending;
};

class NetworkReplyTest final : public QObject {
    Q_OBJECT
private slots:
    void streamedExactLimit() {
        FakeReply reply;
        BoundedReply::Result result;
        int completions = 0;
        BoundedReply::watch(&reply, this, 8, 1000, [&](const auto &r) { result = r; ++completions; });
        reply.append("abcd");
        reply.append("efgh");
        QVERIFY(!reply.isFinished());
        reply.finish();
        QCOMPARE(completions, 1);
        QCOMPARE(result.data, QByteArray("abcdefgh"));
        QVERIFY(!result.oversized && !result.timedOut);
    }
    void oversizedAbortsImmediately() {
        FakeReply reply;
        BoundedReply::Result result;
        int completions = 0;
        BoundedReply::watch(&reply, this, 8, 1000, [&](const auto &r) { result = r; ++completions; });
        reply.append("abcdefgh");
        reply.append("i");
        QVERIFY(reply.isFinished());
        QCOMPARE(completions, 1);
        QVERIFY(result.oversized);
        QVERIFY(result.data.isEmpty());
    }
    void deadlineAbortsIncompleteResponse() {
        FakeReply reply;
        BoundedReply::Result result;
        int completions = 0;
        BoundedReply::watch(&reply, this, 64, 30, [&](const auto &r) { result = r; ++completions; });
        reply.append("partial");
        QTRY_COMPARE(completions, 1);
        QVERIFY(reply.isFinished());
        QVERIFY(result.timedOut);
        QVERIFY(result.data.isEmpty());
    }
    void disablingCancelsAndDiscardsPreviousSession() {
        ExternalIp ip(false);
        ip.m_enabled = true; // No startup request; inject the in-flight reply.
        ip.m_busy = true;
        ip.m_address = QStringLiteral("192.0.2.1");
        auto *reply = new FakeReply(&ip);
        ip.m_reply = reply;
        int completions = 0;
        BoundedReply::watch(reply, &ip, 64, 1000, [&](const auto &) { ++completions; });
        ip.setEnabled(false);
        QVERIFY(reply->isFinished());
        QCOMPARE(completions, 0);
        QVERIFY(!ip.enabled());
        QVERIFY(!ip.busy());
        QVERIFY(ip.address().isEmpty());
        QVERIFY(ip.m_reply.isNull());
        QCOMPARE(ip.status(), QStringLiteral("Disabled"));
    }
};

QTEST_GUILESS_MAIN(NetworkReplyTest)
#include "NetworkReplyTest.moc"
