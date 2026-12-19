#include "LocalSensors.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

// Exercise the same sampling and invalidation paths used by the live model.
// No event-loop waits, real device changes, network requests or mount operations.
class SensorStateTest : public QObject {
    Q_OBJECT
    static QVariant role(const LocalSensors &s, const QString &id, int r) {
        return s.m_ids.contains(id) ? s.data(s.index(s.m_ids.value(id)), r) : QVariant{};
    }
    static bool available(const LocalSensors &s, const QString &id) {
        return role(s, id, LocalSensors::AvailableRole).toBool();
    }
    static qsizetype history(const LocalSensors &s, const QString &id) {
        return role(s, id, LocalSensors::HistoryRole).toList().size();
    }
    static void begin(LocalSensors &s) { s.m_sampledIds.clear(); }
    static void end(LocalSensors &s) { s.invalidateMissingReadings(); }
    static bool write(const QString &path, const QByteArray &bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
    }
private slots:
    void cpuFailureAndReset() {
        LocalSensors s; s.m_timer.stop();
        auto tick = [&](const QByteArray &b) { begin(s); s.sampleCpuCounters(b); end(s); };
        tick("cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        QVERIFY(!available(s,"cpu.load"));
        tick("cpu 150 0 0 150\ncpu0 150 0 0 150\n");
        QVERIFY(available(s,"cpu.load")); QVERIFY(available(s,"cpu.core.0"));
        QCOMPARE(role(s,"cpu.load",LocalSensors::CurrentValueRole).toDouble(),50.0);
        tick("invalid\n");
        QVERIFY(!available(s,"cpu.load")); QVERIFY(!available(s,"cpu.core.0"));
        QCOMPARE(history(s,"cpu.load"),0);
        tick("cpu 300 0 0 300\ncpu0 300 0 0 300\n"); QVERIFY(!available(s,"cpu.load"));
        tick("cpu 350 0 0 350\ncpu0 350 0 0 350\n"); QVERIFY(available(s,"cpu.load"));
        tick("cpu 1 0 0 1\ncpu0 1 0 0 1\n"); QVERIFY(!available(s,"cpu.load"));
        tick("cpu 51 0 0 51\ncpu0 51 0 0 51\n"); QVERIFY(available(s,"cpu.load"));
        QCOMPARE(history(s,"cpu.load"),1);
        // Idle delta exceeds total delta (e.g. a corrected counter).
        tick("cpu 1 0 0 120\ncpu0 1 0 0 120\n"); QVERIFY(!available(s,"cpu.load"));
    }
    void memoryFailureAndRecovery() {
        LocalSensors s; s.m_timer.stop();
        auto tick = [&](const QByteArray &b) { begin(s); s.sampleMemory(b); end(s); };
        tick("MemTotal: 1000 kB\nMemAvailable: 500 kB\nCached: 100 kB\nSwapTotal: 200 kB\nSwapFree: 100 kB\n");
        QVERIFY(available(s,"memory.load")); QVERIFY(available(s,"memory.cached")); QVERIFY(available(s,"memory.swap"));
        tick("MemTotal: 1000 kB\n"); QVERIFY(!available(s,"memory.load")); QCOMPARE(history(s,"memory.load"),0);
        tick("MemTotal: 1000 kB\nMemAvailable: 250 kB\n");
        QVERIFY(available(s,"memory.load")); QCOMPARE(role(s,"memory.load",LocalSensors::CurrentValueRole).toDouble(),75.0);
        QVERIFY(!available(s,"memory.cached")); QVERIFY(!available(s,"memory.swap"));
    }
    void memoryUnitsAndPreciseSwapDelta() {
        LocalSensors s; s.m_timer.stop();
        begin(s);
        s.sampleMemory("MemTotal: 8388608 kB\nMemAvailable: 2621440 kB\nCached: 1310720 kB\n"
                       "SwapTotal: 9007199254740993 kB\nSwapFree: 9007199254740992 kB\n");
        end(s);
        QCOMPARE(role(s, "memory.load", LocalSensors::DisplayRole).toString(),
                 QStringLiteral("5.5 GiB / 8.0 GiB (68.8%)"));
        QCOMPARE(role(s, "memory.available", LocalSensors::CurrentValueRole).toDouble(), 2.5);
        QCOMPARE(role(s, "memory.cached", LocalSensors::CurrentValueRole).toDouble(), 1.25);
        QCOMPARE(role(s, "memory.swap", LocalSensors::CurrentValueRole).toDouble(), 1.0 / (1024 * 1024));
    }
    void networkAddressAndReplacement() {
        LocalSensors s; s.m_timer.stop();
        auto tick = [&](quint64 rx, int index, const QString &address, qint64 now) {
            begin(s); s.sampleNetwork({{"eth.test",rx,rx}},{{"eth.test",address}},{{"eth.test",index}},now); end(s);
        };
        tick(1024,7,"192.0.2.1",1000); QVERIFY(!available(s,"network.eth.test.rx"));
        tick(2048,7,"192.0.2.1",2000); QVERIFY(available(s,"network.eth.test.rx"));
        QCOMPARE(history(s,"network.eth.test.ipv4"),0);
        tick(3072,7,{},3000); QVERIFY(!available(s,"network.eth.test.ipv4")); QVERIFY(available(s,"network.eth.test.rx"));
        tick(4096,7,"192.0.2.2",4000); QVERIFY(available(s,"network.eth.test.ipv4"));
        tick(8192,8,{},5000); QVERIFY(!available(s,"network.eth.test.rx")); QCOMPARE(history(s,"network.eth.test.rx"),0);
        tick(9216,8,"192.0.2.3",6000); QCOMPARE(role(s,"network.eth.test.rx",LocalSensors::CurrentValueRole).toDouble(),1.0);
        tick(1,8,{},7000); QVERIFY(!available(s,"network.eth.test.rx"));
        begin(s); s.sampleNetwork({}, {}, {}, 8000); end(s);
        QVERIFY(!s.m_ids.contains("network.eth.test.rx")); QVERIFY(s.m_previousNetwork.isEmpty());
        tick(10000,8,{},9000); QVERIFY(!available(s,"network.eth.test.rx"));
    }
    void diskCounterFailureAndReplacement() {
        LocalSensors s; s.m_timer.stop();
        DriveStorage::Reading reading;
        reading.mount = "/";
        reading.name = "Root filesystem";
        auto tick = [&](const QString &dev, ProcParsing::DiskCounters c, qint64 now) {
            reading.block = dev;
            begin(s); s.sampleVolumeIo(reading,"disk.",c,now); end(s);
        };
        tick("8:1",{100,100,true},1000); QVERIFY(!available(s,"disk.read"));
        tick("8:1",{102,104,true},2000); QCOMPARE(role(s,"disk.read",LocalSensors::CurrentValueRole).toDouble(),1.0);
        tick("8:1",{},3000); QVERIFY(!available(s,"disk.read")); QCOMPARE(history(s,"disk.read"),0);
        tick("8:1",{200,200,true},4000); QVERIFY(!available(s,"disk.read"));
        tick("8:1",{204,204,true},5000); QVERIFY(available(s,"disk.read"));
        tick("8:2",{500,500,true},6000); QVERIFY(!available(s,"disk.read"));
        tick("8:2",{504,504,true},7000); QCOMPARE(history(s,"disk.read"),1);
        tick("8:2",{1,1,true},8000); QVERIFY(!available(s,"disk.read"));
    }
    void preciseRateDeltasAndRowRemoval() {
        LocalSensors s; s.m_timer.stop();
        constexpr quint64 baseline = quint64{1} << 54;
        const QHash<QString, int> ids{{"eth.test", 7}, {"eth.keep", 8}};
        s.sampleNetwork({{"eth.test", baseline, baseline}, {"eth.keep", 1024, 2048}},
                        {{"eth.test", "192.0.2.1"}}, ids, 1000);
        s.sampleNetwork({{"eth.test", baseline + 1, baseline + 3},
                         {"eth.keep", 1024, 2048}}, {}, ids, 1250);
        QCOMPARE(role(s, "network.eth.test.rx", LocalSensors::CurrentValueRole).toDouble(), 1.0 / 256);
        QCOMPARE(role(s, "network.eth.test.tx", LocalSensors::CurrentValueRole).toDouble(), 3.0 / 256);

        DriveStorage::Reading reading;
        reading.mount = "/media/test";
        reading.name = "Test volume";
        reading.block = "8:1";
        s.sampleVolumeIo(reading, "disk.volume.fixture.", {baseline, baseline, true}, 1000);
        s.sampleVolumeIo(reading, "disk.volume.fixture.", {baseline + 1, baseline + 3, true}, 1250);
        QCOMPARE(role(s, "disk.volume.fixture.read", LocalSensors::CurrentValueRole).toDouble(), 2.0);
        QCOMPARE(role(s, "disk.volume.fixture.write", LocalSensors::CurrentValueRole).toDouble(), 6.0);
        QCOMPARE(role(s, "disk.volume.fixture.read", LocalSensors::DriveMountRole).toString(), reading.mount);
        QCOMPARE(role(s, "disk.volume.fixture.read", LocalSensors::DriveLabelRole).toString(), reading.name);

        const int rowsBeforeRemoval = s.rowCount();
        s.pruneMissingNetworkSensors({"eth.keep"});
        QVERIFY(!s.m_ids.contains("network.eth.test.rx"));
        QCOMPARE(role(s, "network.eth.keep.rx", LocalSensors::SensorIdRole).toString(),
                 QStringLiteral("network.eth.keep.rx"));
        QCOMPARE(role(s, "disk.volume.fixture.read", LocalSensors::CurrentValueRole).toDouble(), 2.0);
        s.pruneMissingVolumeSensors({});
        QVERIFY(!s.m_ids.contains("disk.volume.fixture.read"));
        QCOMPARE(s.rowCount(), rowsBeforeRemoval - 5);
        QCOMPARE(s.rowCount(s.index(0, 0)), 0);
    }
    void independentGpuTemperature() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString dev = temp.filePath("card0/device/");
        QVERIFY(QDir().mkpath(dev + "hwmon/hwmon0"));
        QVERIFY(write(dev+"vendor","0x1002\n")); QVERIFY(write(dev+"device","0x7550\n"));
        QVERIFY(write(dev+"product_name","Fixture GPU\n"));
        QVERIFY(write(dev+"hwmon/hwmon0/temp1_input","42000\n"));
        LocalSensors s; s.m_timer.stop();
        begin(s); s.sampleGpu(temp.path()); end(s);
        QVERIFY(available(s,"gpu.temperature")); QVERIFY(!available(s,"gpu.load"));
        QVERIFY(write(dev+"gpu_busy_percent","25\n"));
        begin(s); s.sampleGpu(temp.path()); end(s);
        QVERIFY(available(s,"gpu.temperature")); QVERIFY(available(s,"gpu.load"));
    }
    void fanPowerVoltageOnlyGpu() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString dev = temp.filePath("card0/device/");
        const QString h = dev + "hwmon/hwmon0/";
        QVERIFY(QDir().mkpath(h));
        QVERIFY(write(dev+"vendor","0x1002\n")); QVERIFY(write(dev+"device","0x7550\n"));
        QVERIFY(write(dev+"product_name","Fixture GPU\n"));
        const auto check = [&](const QString &file, const QByteArray &value, const QString &sensor) {
            QVERIFY(write(h+file,value));
            LocalSensors s; s.m_timer.stop();
            begin(s); s.sampleGpu(temp.path()); end(s);
            QVERIFY(available(s,sensor)); QVERIFY(!available(s,"gpu.load"));
            QVERIFY(QFile::remove(h+file));
        };
        check("fan1_input", "1200\n", "gpu.fan");
        check("power1_average", "30000000\n", "gpu.power");
        check("in0_input", "900\n", "gpu.voltage");
    }
    void gpuSelectionSurvivesTransientFailure() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString a = temp.filePath("card0/device/");
        const QString b = temp.filePath("card1/device/");
        QVERIFY(QDir().mkpath(a+"hwmon/hwmon0")); QVERIFY(QDir().mkpath(b));
        QVERIFY(write(a+"vendor","0x1002\n")); QVERIFY(write(a+"device","0x7550\n"));
        QVERIFY(write(b+"vendor","0x8086\n")); QVERIFY(write(b+"device","0x56a5\n"));
        QVERIFY(write(a+"product_name","Fixture GPU One\n"));
        QVERIFY(write(b+"product_name","Fixture GPU Two\n"));
        QVERIFY(write(a+"gpu_busy_percent","25\n")); QVERIFY(write(b+"gpu_busy_percent","75\n"));
        QVERIFY(write(a+"hwmon/hwmon0/temp1_input","42000\n"));
        LocalSensors s; s.m_timer.stop();
        auto tick = [&]() { begin(s); s.sampleGpu(temp.path()); end(s); };
        tick(); const auto first=s.gpuHardwareId(); QVERIFY(!first.isEmpty());
        QVERIFY(write(a+"gpu_busy_percent","NaN\n"));
        tick(); QCOMPARE(s.gpuHardwareId(),first); QVERIFY(!available(s,"gpu.load"));
        QVERIFY(available(s,"gpu.temperature")); QCOMPARE(history(s,"gpu.temperature"),2);
        QVERIFY(QFile::remove(a+"vendor"));
        tick(); QCOMPARE(s.gpuHardwareId(),first); QCOMPARE(history(s,"gpu.temperature"),3);
        QVERIFY(write(a+"vendor","0x1002\n")); QVERIFY(write(a+"gpu_busy_percent","30\n"));
        tick(); QCOMPARE(s.gpuHardwareId(),first); QCOMPARE(history(s,"gpu.load"),1);
        QVERIFY(QDir(temp.filePath("card0")).removeRecursively());
        tick(); QVERIFY(s.gpuHardwareId()!=first); QVERIFY(available(s,"gpu.load"));
        QCOMPARE(role(s,"gpu.load",LocalSensors::CurrentValueRole).toDouble(),75.0);
    }
    void gpuFailureAndReplacement() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString dev = temp.filePath("card0/device") + QLatin1Char('/'); QVERIFY(QDir().mkpath(dev));
        QVERIFY(write(dev+"vendor","0x1002\n")); QVERIFY(write(dev+"device","0x7550\n"));
        QVERIFY(write(dev+"product_name","Fixture GPU One\n")); QVERIFY(write(dev+"gpu_busy_percent","25\n"));
        LocalSensors s; s.m_timer.stop();
        auto tick = [&]() { begin(s); s.sampleGpu(temp.path()); end(s); };
        tick(); QVERIFY(available(s,"gpu.load")); const auto original=s.gpuHardwareId(); QVERIFY(!original.isEmpty());
        tick(); QCOMPARE(history(s,"gpu.load"),2);
        QVERIFY(write(dev+"gpu_busy_percent","NaN\n")); tick(); QVERIFY(!available(s,"gpu.load")); QCOMPARE(s.gpuHardwareId(),original);
        QVERIFY(write(dev+"gpu_busy_percent","30\n")); tick(); QCOMPARE(history(s,"gpu.load"),1);
        QVERIFY(write(dev+"device","0x1234\n")); QVERIFY(write(dev+"gpu_busy_percent","invalid\n")); tick(); QVERIFY(s.gpuHardwareId().isEmpty());
        QVERIFY(write(dev+"gpu_busy_percent","40\n")); tick(); QVERIFY(available(s,"gpu.load")); QVERIFY(s.gpuHardwareId()!=original); QCOMPARE(history(s,"gpu.load"),1);
        QVERIFY(QDir(temp.filePath("card0")).removeRecursively()); tick(); QVERIFY(!available(s,"gpu.load")); QVERIFY(s.gpuHardwareId().isEmpty());
    }
};
QTEST_GUILESS_MAIN(SensorStateTest)
#include "SensorStateTest.moc"
