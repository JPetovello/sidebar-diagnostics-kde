#include "DriveProbe.h"
#include "LocalSensors.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <cstdio>
#include <cstring>
#include <array>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <memory>
#include <new>
#include <unistd.h>

namespace {
QJsonObject reading(const QString &mount, const QString &id)
{
    return {{"mount", mount}, {"mountId", id}, {"name", mount},
            {"device", "/dev/test"}, {"filesystem", "ntfs3"}, {"block", "8:1"},
            {"listed", true}, {"capacityValid", true}, {"usage", 50.0},
            {"used", 10.0}, {"available", 10.0}};
}
QByteArray envelope(const QJsonArray &rows, int version = DriveStorage::ProtocolVersion)
{
    return QJsonDocument(QJsonObject{{"version", version}, {"volumes", rows}}).toJson(QJsonDocument::Compact);
}
QByteArray fixture()
{
    return envelope({reading("/", "10")});
}
DriveStorage::Reading mountReading(const QString &mount, const QString &id)
{
    DriveStorage::Reading r;
    r.mount = mount;
    r.mountId = id;
    r.block = "8:1";
    r.filesystem = "ntfs3";
    r.listed = true;
    return r;
}
int output(const QByteArray &bytes)
{
    return std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout) == size_t(bytes.size())
           && std::fflush(stdout) == 0 ? 0 : 1;
}
}

class DriveProbeTest : public QObject {
    Q_OBJECT
    static void holdThroughTimeout(DriveProbe &probe);
    static bool waitForWorker(DriveProbe &probe);
    static bool releaseHeldWorker(DriveProbe &probe);
    static QModelIndex usageIndex(const LocalSensors &s, const QString &path);
private Q_SLOTS:
    void mountInfoEscapesAndRemount();
    void sortedSnapshotAndRemoval();
    void independentCapacityAndRemount();
    void reusedMountIdRejectsObsoleteCallback_data();
    void reusedMountIdRejectsObsoleteCallback();
    void remountProbesWithObsoleteWorker();
    void repeatedRemountsLimitOverlap();
    void saturatedSchedulerExpiresAndRecovers();
    void sharedSlotsAndHealthyProgress();
    void invalidReplies();
    void delayedHelperKeepsEventLoopResponsive();
    void timeoutAndRecovery();
    void excessiveReplyIsRejected();
    void destructionDoesNotWait();
    void detachedWorkerIsReapedAfterExit();
    void failureHandlerCanDestroyProbe();
    void timerAllocationFailureCanRetry();
    void realHelperScan();
    void sensorModelContinuesDuringBlockedScan();
};

void DriveProbeTest::mountInfoEscapesAndRemount()
{
    const auto ids = DriveStorage::parseMountIds(
        "10 1 8:1 / / rw - ext4 /dev/sda1 rw\n"
        "11 10 8:2 / /media/Windows\\040Backup rw - ntfs3 /dev/sda2 rw\n"
        "12 10 8:3 / /media/a\\134b\\011c rw - ext4 /dev/sda3 rw\n"
        "invalid line\n");
    QCOMPARE(ids.size(), 3);
    QCOMPARE(ids.value("/"), QString("10"));
    QCOMPARE(ids.value("/media/Windows Backup"), QString("11"));
    QCOMPARE(ids.value("/media/a\\b\tc"), QString("12"));
}

void DriveProbeTest::sortedSnapshotAndRemoval()
{
    auto snapshot = DriveStorage::parseMountInventory(
        "11 10 8:2 / /media/Windows\\040Backup rw - ntfs3 /dev/sda2 rw\n"
        "10 1 8:1 / / rw - ext4 /dev/sda1 rw\n"
        "13 10 8:3 / /media/a rw - ext4 /dev/sda3 rw\n"
        "12 10 8:4 / /media/A rw - ext4 /dev/sda4 rw\n"
        "14 10 0:2 / /proc rw - proc proc rw\n");
    QCOMPARE(snapshot.size(), 4);
    QCOMPARE(snapshot.at(0).mount, QString("/"));
    QCOMPARE(snapshot.at(1).mount, QString("/media/A"));
    QCOMPARE(snapshot.at(2).mount, QString("/media/a"));
    QCOMPARE(snapshot.at(3).mount, QString("/media/Windows Backup"));
    QCOMPARE(snapshot.at(3).block, QString("8:2"));
    DriveStorage::MountIds live{{"/", "10"}, {"/media/A", "12"}, {"/media/a", "13"}};
    DriveStorage::discardChangedMounts(snapshot, live);
    QCOMPARE(snapshot.size(), 3);
    auto remount = DriveStorage::decode(envelope({reading("/media/Windows Backup", "99")}));
    QVERIFY(remount.has_value());
    DriveStorage::discardChangedMounts(*remount, live);
    QVERIFY(remount->isEmpty());
}

void DriveProbeTest::invalidReplies()
{
    QVERIFY(!DriveStorage::decode("{"));
    QVERIFY(!DriveStorage::decode("{}"));
    QVERIFY(!DriveStorage::decode("[{}]"));
    QVERIFY(!DriveStorage::decode(envelope({reading("/", "10")}, 1)));
    QVERIFY(!DriveStorage::decode(envelope({QJsonObject{}})));
    QVERIFY(!DriveStorage::decode(QByteArray(DriveStorage::MaxReplyBytes + 1, 'x')));
    auto a = reading("/", "10");
    QVERIFY(!DriveStorage::decode(envelope({a, a})));
    a["usage"] = 101.0;
    QVERIFY(!DriveStorage::decode(envelope({a})));
    a = reading("/", "10"); a["block"] = "../../etc:1";
    QVERIFY(!DriveStorage::decode(envelope({a})));
}

void DriveProbeTest::independentCapacityAndRemount()
{
    LocalSensors s;
    s.m_timer.stop(); // no event-loop waits in this synthetic model test
    auto inventory = [](const QString &backupId) {
        DriveStorage::Reading root, backup;
        root.mount = "/"; root.mountId = "10"; root.block = "8:1"; root.filesystem = "ntfs3";
        backup = root; backup.mount = "/media/backup"; backup.mountId = backupId;
        return DriveStorage::Snapshot{root, backup};
    };
    auto live = inventory("11");
    s.refreshDriveInventory(live);
    const LocalSensors::DriveIdentity root(s.m_driveReadings.at(0));
    const LocalSensors::DriveIdentity original(s.m_driveReadings.at(1));
    s.applyDriveReply(root, envelope({reading("/", "10")}), live);
    s.applyDriveReply(original, envelope({reading("/media/backup", "11")}), live);
    QVERIFY(s.m_driveReadings.at(0).capacityValid);
    QVERIFY(s.m_driveReadings.at(1).capacityValid);
    s.applyDriveReply(original, {}, std::nullopt);
    QVERIFY(s.m_driveReadings.at(1).capacityValid);
    s.applyDriveReply(original, "malformed", live);
    QVERIFY(s.m_driveReadings.at(0).capacityValid);
    QVERIFY(!s.m_driveReadings.at(1).capacityValid);
    // Mount disappears while a probe is held, then a new mount takes its path.
    s.refreshDriveInventory({inventory("11").first()});
    QCOMPARE(s.m_driveReadings.size(), 1);
    live = inventory("99");
    s.refreshDriveInventory(live);
    s.applyDriveReply(original, envelope({reading("/media/backup", "11")}), live);
    QVERIFY(!s.m_driveReadings.at(1).capacityValid);
    s.applyDriveReply(LocalSensors::DriveIdentity(s.m_driveReadings.at(1)),
                      envelope({reading("/media/backup", "99")}), live);
    QVERIFY(s.m_driveReadings.at(1).capacityValid);
    QVERIFY(s.m_driveReadings.at(0).capacityValid);
}

void DriveProbeTest::holdThroughTimeout(DriveProbe &probe)
{
    // The helper sleeps in userspace. Defer its signal for this one poll so
    // that the production timeout path leaves a live child owning its lock.
    const auto signal = probe.m_signal;
    probe.m_signal = [](pid_t, int) { return 0; };
    probe.m_timeoutMs = 0;
    probe.poll();
    probe.m_signal = signal;
}

bool DriveProbeTest::waitForWorker(DriveProbe &probe)
{
    QElapsedTimer limit;
    limit.start();
    // Poll without dispatching LocalSensors' queued real-inventory sample.
    while (probe.busy() && !limit.hasExpired(2500)) {
        probe.poll();
        if (probe.busy()) QTest::qSleep(5);
    }
    return !probe.busy();
}

bool DriveProbeTest::releaseHeldWorker(DriveProbe &probe)
{
    return probe.busy() && ::kill(probe.m_pid, SIGKILL) == 0 && waitForWorker(probe);
}

QModelIndex DriveProbeTest::usageIndex(const LocalSensors &s, const QString &path)
{
    for (int row = 0; row < s.rowCount(); ++row) {
        const auto index = s.index(row);
        if (s.data(index, LocalSensors::DriveMountRole).toString() == path
            && s.data(index, LocalSensors::SensorIdRole).toString().endsWith(".usage")) return index;
    }
    return {};
}

void DriveProbeTest::reusedMountIdRejectsObsoleteCallback_data()
{
    QTest::addColumn<bool>("success");
    QTest::addColumn<bool>("changeBlock");
    QTest::newRow("changed-block-success") << true << true;
    QTest::newRow("changed-block-failure") << false << true;
    QTest::newRow("changed-filesystem-success") << true << false;
    QTest::newRow("changed-filesystem-failure") << false << false;
}

void DriveProbeTest::reusedMountIdRejectsObsoleteCallback()
{
    QFETCH(bool, success);
    QFETCH(bool, changeBlock);
    const QString path = "/media/reused";
    const auto old = mountReading(path, "11");
    DriveStorage::Snapshot live{old};
    LocalSensors s;
    s.m_timer.stop();
    s.m_readDriveInventory = [&live] { return live; };
    s.sampleDrives(0);
    QCOMPARE(s.m_driveJobs.size(), size_t(1));
    auto &probe = *s.m_driveJobs.front().probe;
    Q_EMIT probe.completed(envelope({reading(path, "11")}));
    QVERIFY(s.m_driveReadings.front().capacityValid);

    // The mount table changes under the same path and ID before the cached model refreshes.
    if (changeBlock) live.front().block = "8:2";
    else live.front().filesystem = "ext4";
    QCOMPARE(s.m_driveReadings.front().block, old.block);
    QCOMPARE(s.m_driveReadings.front().filesystem, old.filesystem);
    auto stale = reading(path, "11");
    stale["usage"] = 80.0;
    if (success) Q_EMIT probe.completed(envelope({stale}));
    else Q_EMIT probe.failed();

    const auto observed = s.m_driveReadings.front();
    QVERIFY(releaseHeldWorker(probe));
    QVERIFY2(observed.capacityValid, "obsolete failure invalidated cached capacity");
    QCOMPARE(observed.usage, 50.0);
}

void DriveProbeTest::remountProbesWithObsoleteWorker()
{
    const QString path = "/media/fixture";
    DriveStorage::Snapshot live{mountReading(path, "11")};
    LocalSensors s;
    s.m_timer.stop();
    s.m_readDriveInventory = [&live] { return live; };
    s.sampleDrives(0);
    QCOMPARE(s.m_driveJobs.size(), size_t(1));
    auto &old = *s.m_driveJobs.front().probe;
    live = {mountReading(path, "99")};
    s.sampleDrives(1);
    QCOMPARE(s.m_driveJobs.size(), size_t(1));
    holdThroughTimeout(old);
    QVERIFY(old.busy() && old.timedOut());
    const int freeSlot = DriveStorage::acquireWorkerSlot();
    QVERIFY2(freeSlot >= 0, "the healthy replacement needs a free shared slot");
    ::close(freeSlot);
    s.sampleDrives(2);
    QCOMPARE(s.m_driveJobs.size(), size_t(2));
    QCOMPARE(s.m_driveJobs.back().identity.mountId, QString("99"));

    auto &replacement = *s.m_driveJobs.back().probe;
    QSignalSpy completed(&replacement, &DriveProbe::completed);
    QVERIFY(waitForWorker(replacement));
    QCOMPARE(completed.size(), 1);
    QVERIFY(old.busy());
    s.sampleDrives(3);
    auto index = usageIndex(s, path);
    QVERIFY(index.isValid());
    QVERIFY(s.data(index, LocalSensors::AvailableRole).toBool());
    QCOMPARE(s.data(index, LocalSensors::CurrentValueRole).toDouble(), 72.0);

    // Inject obsolete delivery at the callback boundary after the real IPC publication.
    Q_EMIT old.completed(envelope({reading(path, "11")}));
    Q_EMIT old.failed();
    QVERIFY(s.m_driveReadings.front().capacityValid);
    QCOMPARE(s.m_driveReadings.front().usage, 72.0);
    s.sampleDrives(4);
    index = usageIndex(s, path);
    QVERIFY(s.data(index, LocalSensors::AvailableRole).toBool());
    QCOMPARE(s.data(index, LocalSensors::CurrentValueRole).toDouble(), 72.0);
    QVERIFY(releaseHeldWorker(old));
}

void DriveProbeTest::repeatedRemountsLimitOverlap()
{
    const QString path = "/media/fixture";
    LocalSensors s;
    s.m_timer.stop();
    s.refreshDriveInventory({mountReading(path, "11")});
    s.sampleDriveCapacity(0);
    QCOMPARE(s.m_driveJobs.size(), size_t(1));
    auto &first = *s.m_driveJobs.front().probe;
    holdThroughTimeout(first);
    s.sampleDriveCapacity(DriveStorage::ScanIntervalMs);
    QCOMPARE(s.m_driveJobs.size(), size_t(1)); // unchanged identity stays excluded

    s.refreshDriveInventory({mountReading(path, "12")});
    s.sampleDriveCapacity(11000);
    QCOMPARE(s.m_driveJobs.size(), size_t(2));
    auto &second = *s.m_driveJobs.back().probe;
    holdThroughTimeout(second);
    QVERIFY(second.busy() && second.timedOut());
    for (int id = 13; id <= 15; ++id) {
        s.refreshDriveInventory({mountReading(path, QString::number(id))});
        s.sampleDriveCapacity(id * 1000);
        QCOMPARE(s.m_driveJobs.size(), size_t(2));
        QCOMPARE(s.m_driveJobs.back().identity.mountId, QString("12"));
    }

    QVERIFY(releaseHeldWorker(first));
    s.sampleDriveCapacity(16000);
    QCOMPARE(s.m_driveJobs.size(), size_t(2));
    QCOMPARE(s.m_driveJobs.front().identity.mountId, QString("12"));
    QCOMPARE(s.m_driveJobs.back().identity.mountId, QString("15"));
    QVERIFY(second.busy());
    QVERIFY(releaseHeldWorker(second));
    QVERIFY(releaseHeldWorker(*s.m_driveJobs.back().probe));
}

void DriveProbeTest::saturatedSchedulerExpiresAndRecovers()
{
    const QString pending = "/media/pending";
    DriveStorage::Snapshot live{mountReading(pending, "99")};
    LocalSensors s;
    s.m_timer.stop();
    s.m_readDriveInventory = [&live] { return live; };
    s.sampleDrives(0);
    QCOMPARE(s.m_driveJobs.size(), size_t(1));
    QVERIFY(waitForWorker(*s.m_driveJobs.front().probe));
    s.sampleDrives(1);
    QVERIFY(s.m_driveReadings.last().capacityValid);
    // Age the cached IPC sample without sleeping through the 30-second TTL.
    const qint64 expireAt = DriveStorage::ScanIntervalMs + 100;
    s.m_driveLastSuccess[pending] = expireAt - DriveStorage::CapacityMaxAgeMs;

    for (int i = 0; i < DriveStorage::MaxWorkers; ++i)
        live.append(mountReading(QString("/media/held%1").arg(i), QString::number(i + 10)));
    s.sampleDrives(2);
    QCOMPARE(s.m_driveJobs.size(), size_t(DriveStorage::MaxWorkers));
    for (auto &job : s.m_driveJobs) {
        holdThroughTimeout(*job.probe);
        QVERIFY(job.probe->busy() && job.probe->timedOut());
    }

    LocalSensors other;
    other.m_timer.stop();
    other.refreshDriveInventory({mountReading("/media/other", "100")});
    other.sampleDriveCapacity(0);
    QVERIFY(other.m_driveJobs.empty());
    s.sampleDrives(expireAt - 1);
    QVERIFY(s.data(usageIndex(s, pending), LocalSensors::AvailableRole).toBool());
    s.sampleDrives(expireAt);
    QVERIFY(!s.data(usageIndex(s, pending), LocalSensors::AvailableRole).toBool());
    s.sampleDrives(expireAt + 1000);
    QCOMPARE(s.m_driveJobs.size(), size_t(DriveStorage::MaxWorkers));

    const auto releasedMount = s.m_driveJobs.front().identity.mount;
    QVERIFY(releaseHeldWorker(*s.m_driveJobs.front().probe));
    live.removeIf([&](const auto &r) { return r.mount == releasedMount; });
    s.sampleDrives(expireAt + 2000);
    QCOMPARE(s.m_driveJobs.size(), size_t(DriveStorage::MaxWorkers));
    QCOMPARE(s.m_driveJobs.back().identity.mount, pending);
    auto &recovery = *s.m_driveJobs.back().probe;
    QSignalSpy completed(&recovery, &DriveProbe::completed);
    QVERIFY(waitForWorker(recovery));
    QCOMPARE(completed.size(), 1);
    s.sampleDrives(expireAt + 2001);
    QCOMPARE(s.m_driveJobs.size(), size_t(DriveStorage::MaxWorkers - 1));
    const auto index = usageIndex(s, pending);
    QVERIFY(s.data(index, LocalSensors::AvailableRole).toBool());
    QCOMPARE(s.data(index, LocalSensors::CurrentValueRole).toDouble(), 64.0);

    other.sampleDriveCapacity(expireAt + 2000);
    QCOMPARE(other.m_driveJobs.size(), size_t(1));
    QVERIFY(releaseHeldWorker(*other.m_driveJobs.front().probe));
    for (auto &job : s.m_driveJobs) QVERIFY(releaseHeldWorker(*job.probe));
}

void DriveProbeTest::sharedSlotsAndHealthyProgress()
{
    // Hold termination deliberately, simulating the audit's D-state lifecycle
    // condition without creating a real uninterruptible filesystem task.
    struct Cleanup {
        pid_t pid = -1;
        ~Cleanup() { if (pid > 0) ::kill(pid, SIGKILL); }
    } cleanup;
    {
        DriveProbe held(QCoreApplication::applicationFilePath(), {"--fixture-hang"}, 10000);
        QVERIFY(held.start());
        cleanup.pid = held.m_pid;
        held.m_signal = [](pid_t, int) { errno = EAGAIN; return -1; };
    }
    QVERIFY(::kill(cleanup.pid, 0) == 0);
    std::array<int, DriveStorage::MaxWorkers - 1> heldFds{};
    for (auto &fd : heldFds) fd = DriveStorage::acquireWorkerSlot();
    const bool allHeld = std::all_of(heldFds.begin(), heldFds.end(), [](int fd) { return fd >= 0; });
    const int extra = DriveStorage::acquireWorkerSlot();
    if (extra >= 0) ::close(extra);
    for (const int fd : heldFds) if (fd >= 0) ::close(fd);
    QVERIFY(allHeld);
    QCOMPARE(extra, -1);
    // A replacement controller can still sample a healthy volume using a
    // different slot while the orphan retains its original slot.
    DriveProbe healthy(QCoreApplication::applicationFilePath(), {"--fixture-real"}, 3000);
    QSignalSpy completed(&healthy, &DriveProbe::completed);
    QVERIFY(healthy.start());
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 3500);
    QVERIFY(::kill(cleanup.pid, 0) == 0);
    auto reply = DriveStorage::decode(completed.at(0).at(0).toByteArray());
    QVERIFY(reply && reply->first().capacityValid);
    QCOMPARE(::kill(cleanup.pid, SIGKILL), 0);
    QTRY_VERIFY_WITH_TIMEOUT(::kill(cleanup.pid, 0) == -1 && errno == ESRCH, 2500);
    cleanup.pid = -1;
}

void DriveProbeTest::delayedHelperKeepsEventLoopResponsive()
{
    DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-delay"}, 3000);
    QSignalSpy completed(&probe, &DriveProbe::completed), failed(&probe, &DriveProbe::failed);
    int ticks = 0;
    QTimer heartbeat;
    connect(&heartbeat, &QTimer::timeout, this, [&] { ++ticks; });
    heartbeat.start(20);
    QVERIFY(probe.start());
    QVERIFY(probe.busy());
    QVERIFY(!probe.start()); // no overlapping process
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 3000);
    QCOMPARE(failed.size(), 0);
    QVERIFY(ticks >= 5);
    QVERIFY(!probe.busy());
    QCOMPARE(completed.at(0).at(0).toByteArray(), fixture());
}

void DriveProbeTest::timeoutAndRecovery()
{
    DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-hang"}, 250);
    QSignalSpy completed(&probe, &DriveProbe::completed), failed(&probe, &DriveProbe::failed);
    QVERIFY(probe.start());
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!probe.busy(), 2500);
    QCOMPARE(completed.size(), 0);
    QVERIFY(probe.start()); // same instance can retry after reaping
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 2, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!probe.busy(), 2500);
    QCOMPARE(completed.size(), 0);
    DriveProbe recovery(QCoreApplication::applicationFilePath(), {"--fixture-fast"}, 3000);
    QSignalSpy success(&recovery, &DriveProbe::completed);
    QVERIFY(recovery.start());
    QTRY_COMPARE_WITH_TIMEOUT(success.size(), 1, 3000);
}

void DriveProbeTest::excessiveReplyIsRejected()
{
    DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-large"}, 3000);
    QSignalSpy completed(&probe, &DriveProbe::completed), failed(&probe, &DriveProbe::failed);
    QVERIFY(probe.start());
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 4000);
    QTRY_VERIFY_WITH_TIMEOUT(!probe.busy(), 2500);
    QCOMPARE(completed.size(), 0);
}

void DriveProbeTest::destructionDoesNotWait()
{
    QElapsedTimer timer;
    timer.start();
    pid_t child = -1;
    {
        DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-hang"});
        QVERIFY(probe.start());
        child = probe.m_pid;
    }
    QVERIFY(timer.elapsed() < 1000);
    QTRY_VERIFY_WITH_TIMEOUT(::kill(child, 0) == -1 && errno == ESRCH, 2500);
}

void DriveProbeTest::detachedWorkerIsReapedAfterExit()
{
    pid_t child = -1;
    {
        DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-delay"});
        // Let the worker exit on its own after the controller is gone.
        probe.m_signal = [](pid_t, int) { return 0; };
        QVERIFY(probe.start());
        child = probe.m_pid;
    }
    // Signal 0 checks whether the PID exists without itself reaping the child.
    QTRY_VERIFY_WITH_TIMEOUT(::kill(child, 0) == -1 && errno == ESRCH, 2500);
}

void DriveProbeTest::failureHandlerCanDestroyProbe()
{
    auto probe = std::make_unique<DriveProbe>(QCoreApplication::applicationFilePath(),
                                            QStringList{"--fixture-hang"}, 100);
    connect(probe.get(), &DriveProbe::failed, this, [&probe] { probe.reset(); });
    QVERIFY(probe->start());
    const pid_t child = probe->m_pid;
    QTRY_VERIFY_WITH_TIMEOUT(!probe, 2500);
    QTRY_VERIFY_WITH_TIMEOUT(::kill(child, 0) == -1 && errno == ESRCH, 2500);
}

void DriveProbeTest::timerAllocationFailureCanRetry()
{
    DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-fast"});
    QSignalSpy completed(&probe, &DriveProbe::completed), failed(&probe, &DriveProbe::failed);
    probe.m_createTimer = [](QObject *) -> DriveProbe::WorkerTimer * { throw std::bad_alloc(); };
    QVERIFY(!probe.start());
    QCOMPARE(failed.size(), 1);
    QVERIFY(!probe.busy());
    QCOMPARE(probe.m_fd, -1);
    std::array<int, DriveStorage::MaxWorkers> slotFds{};
    for (auto &fd : slotFds) fd = DriveStorage::acquireWorkerSlot();
    const bool allSlotsAvailable = std::all_of(slotFds.begin(), slotFds.end(), [](int fd) { return fd >= 0; });
    for (const int fd : slotFds) if (fd >= 0) ::close(fd);
    QVERIFY(allSlotsAvailable);

    probe.m_createTimer = nullptr;
    QVERIFY(probe.start());
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 2500);
    QCOMPARE(failed.size(), 1);
}

void DriveProbeTest::realHelperScan()
{
    // Same scan and IPC as production, no artificial mounts or root required.
    DriveProbe probe(QCoreApplication::applicationFilePath(), {"--fixture-real"}, 5000);
    QSignalSpy completed(&probe, &DriveProbe::completed);
    QVERIFY(probe.start());
    QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 5500);
    auto snapshot = DriveStorage::decode(completed.at(0).at(0).toByteArray());
    QVERIFY(snapshot.has_value());
    QVERIFY(!snapshot->isEmpty());
    QCOMPARE(snapshot->first().mount, QString("/"));
    QVERIFY(snapshot->first().capacityValid);
}

void DriveProbeTest::sensorModelContinuesDuringBlockedScan()
{
    LocalSensors sensors; // The root helper fixture sleeps in production helper mode.
    const auto historyCount = [&sensors](const QString &id) {
        for (int i = 0; i < sensors.rowCount(); ++i) {
            const auto index = sensors.index(i, 0);
            if (sensors.data(index, LocalSensors::SensorIdRole).toString() == id)
                return sensors.data(index, LocalSensors::HistoryRole).toList().size();
        }
        return qsizetype(0);
    };
    QTRY_VERIFY_WITH_TIMEOUT(historyCount("memory.load") >= 2, 3500);
    QTRY_VERIFY_WITH_TIMEOUT(historyCount("cpu.load") >= 1, 3500);
    QCOMPARE(historyCount("disk.root"), qsizetype(0));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 4 && !std::strcmp(argv[1], DriveStorage::ProbeArgument)) {
        if (!DriveStorage::validInheritedWorkerSlot(DriveStorage::WorkerLockFd)) return 1;
        const auto path = QFile::decodeName(argv[2]);
        const auto id = QString::fromLatin1(argv[3]);
        if ((path == "/media/fixture" || path == "/media/pending") && id == "99") {
            auto row = reading(path, id);
            row["usage"] = path == "/media/fixture" ? 72.0 : 64.0;
            return output(envelope({row}));
        }
        QThread::sleep(30); return 1;
    }
    if (argc == 2) {
        if (!std::strcmp(argv[1], "--fixture-delay")) {
            QThread::msleep(450); return output(fixture());
        }
        if (!std::strcmp(argv[1], "--fixture-hang")) {
            QThread::sleep(30); return 1;
        }
        if (!std::strcmp(argv[1], "--fixture-fast")) return output(fixture());
        if (!std::strcmp(argv[1], "--fixture-large")) return output(QByteArray(DriveStorage::MaxReplyBytes + 8192, 'x'));
        if (!std::strcmp(argv[1], "--fixture-real")) {
            QThread::msleep(300);
            const auto live = DriveStorage::mountIds();
            return live ? output(DriveStorage::scanVolume("/", live->value("/"))) : 1;
        }
    }
    DriveProbeTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "DriveProbeTest.moc"
