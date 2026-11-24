#include "DriveProbe.h"
#include "LocalSensors.h"
#include <QCoreApplication>
#include <QElapsedTimer>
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
int output(const QByteArray &bytes)
{
    return std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout) == size_t(bytes.size())
           && std::fflush(stdout) == 0 ? 0 : 1;
}
}

class DriveProbeTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void mountInfoEscapesAndRemount();
    void sortedSnapshotAndRemoval();
    void independentCapacityAndRemount();
    void sharedSlotsAndHealthyProgress();
    void invalidReplies();
    void delayedHelperKeepsEventLoopResponsive();
    void timeoutAndRecovery();
    void excessiveReplyIsRejected();
    void destructionDoesNotWait();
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
    s.refreshDriveInventory(inventory("11"));
    DriveStorage::MountIds live{{"/", "10"}, {"/media/backup", "11"}};
    s.applyDriveReply("/", "10", envelope({reading("/", "10")}), live);
    s.applyDriveReply("/media/backup", "11", envelope({reading("/media/backup", "11")}), live);
    QVERIFY(s.m_driveReadings.at(0).capacityValid);
    QVERIFY(s.m_driveReadings.at(1).capacityValid);
    s.applyDriveReply("/media/backup", "11", "malformed", live);
    QVERIFY(s.m_driveReadings.at(0).capacityValid);
    QVERIFY(!s.m_driveReadings.at(1).capacityValid);
    // Mount disappears while a probe is held, then a new mount takes its path.
    s.refreshDriveInventory({inventory("11").first()});
    QCOMPARE(s.m_driveReadings.size(), 1);
    s.refreshDriveInventory(inventory("99"));
    live["/media/backup"] = "99";
    s.applyDriveReply("/media/backup", "11", envelope({reading("/media/backup", "11")}), live);
    QVERIFY(!s.m_driveReadings.at(1).capacityValid);
    s.applyDriveReply("/media/backup", "99", envelope({reading("/media/backup", "99")}), live);
    QVERIFY(s.m_driveReadings.at(1).capacityValid);
    QVERIFY(s.m_driveReadings.at(0).capacityValid);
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
    LocalSensors sensors; // This test executable sleeps in production helper mode.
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
