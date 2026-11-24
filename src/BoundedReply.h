#pragma once

#include <QByteArray>
#include <QNetworkReply>
#include <QTimer>
#include <memory>
#include <utility>

namespace BoundedReply {
struct Result {
    QByteArray data;
    bool oversized = false;
    bool timedOut = false;
};

// Limit retained response bytes as they arrive, and enforce a wall-clock
// deadline in addition to QNetworkRequest's inactivity timeout. The caller
// owns completion and deletion; cancelling a reply disconnects that callback.
template<class Completion>
void watch(QNetworkReply *reply, QObject *receiver, qsizetype limit,
           int deadlineMs, Completion complete)
{
    auto result = std::make_shared<Result>();
    reply->setReadBufferSize(limit + 1);
    const auto drain = [reply, result, limit]() {
        if (result->oversized || result->timedOut) return;
        while (result->data.size() <= limit && reply->bytesAvailable() > 0) {
            const QByteArray chunk = reply->read(limit + 1 - result->data.size());
            if (chunk.isEmpty()) break;
            result->data += chunk;
        }
        if (result->data.size() > limit) {
            result->oversized = true;
            result->data.clear();
        }
    };
    QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply, result, drain]() {
        drain();
        if (result->oversized && !reply->isFinished()) reply->abort();
    });
    QObject::connect(reply, &QNetworkReply::finished, receiver,
                     [result, drain, complete = std::move(complete)]() mutable {
        drain();
        complete(*result);
    });
    QTimer::singleShot(deadlineMs, reply, [reply, result]() {
        if (!reply->isFinished()) {
            result->timedOut = true;
            result->data.clear();
            reply->abort();
        }
    });
}
} // namespace BoundedReply
