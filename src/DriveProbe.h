#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <optional>
#include <sys/types.h>
#include <signal.h>

namespace DriveStorage {
inline constexpr int ScanIntervalMs = 10000;
inline constexpr int ScanTimeoutMs = 5000;
inline constexpr int MaxReplyBytes = 1024 * 1024;
inline constexpr auto ProbeArgument = "--internal-drive-probe-v2";
inline constexpr auto LegacyProbeArgument = "--internal-drive-probe";
inline constexpr int ProtocolVersion = 2;
inline constexpr int MaxWorkers = 4;
inline constexpr int CapacityMaxAgeMs = 30000;
// Inherited by the child via posix_spawn; the open file description owns the lock.
inline constexpr int WorkerLockFd = 198;

struct Reading {
    QString mount, mountId, name, device, filesystem, block;
    bool listed = false;
    bool capacityValid = false;
    double usage = 0, used = 0, available = 0;
};
using MountIds = QHash<QString, QString>;
using Snapshot = QList<Reading>;
MountIds parseMountIds(const QByteArray &mountInfo);
std::optional<MountIds> mountIds();
Snapshot parseMountInventory(const QByteArray &mountInfo);
std::optional<Snapshot> mountInventory();
QByteArray scanVolume(const QString &mount, const QString &mountId);
QByteArray encode(const Snapshot &readings);
// Returns a close-on-exec locked descriptor or -1; never waits for a slot.
int acquireWorkerSlot();
bool validInheritedWorkerSlot(int fd);
std::optional<Snapshot> decode(const QByteArray &bytes);
void discardChangedMounts(Snapshot &snapshot, const MountIds &current);
}

// One child at a time. Even SIGKILL cannot immediately stop Linux D-state I/O;
// keep tracking that PID without waiting or spawning replacements until reaped.
class DriveProbe final : public QObject {
    Q_OBJECT
public:
    explicit DriveProbe(QString program, QStringList arguments,
                        int timeoutMs = DriveStorage::ScanTimeoutMs, QObject *parent = nullptr);
    ~DriveProbe() override;
    bool busy() const { return m_pid > 0; }
    bool timedOut() const { return m_timedOut; }
    bool start();
Q_SIGNALS:
    void completed(const QByteArray &reply);
    void failed();
private:
    friend class DriveProbeTest;
    class WorkerTimer;
    void poll();
    void closePipe();
    void abortScan();
    QString m_program;
    QStringList m_arguments;
    int m_timeoutMs;
    QPointer<WorkerTimer> m_timer;
    QElapsedTimer m_elapsed;
    QByteArray m_reply;
    pid_t m_pid = -1;
    int m_fd = -1;
    bool m_aborted = false;
    bool m_timedOut = false;
    // Private test seam for a child whose termination is deferred by the kernel.
    int (*m_signal)(pid_t, int) = ::kill;
    // Private test seam for timer setup allocation failure.
    WorkerTimer *(*m_createTimer)(QObject *) = nullptr;
};
