#include "DriveProbe.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStorageInfo>
#include <QCoreApplication>
#include <QThread>
#include <QTimer>
#include <sys/file.h>
#include <algorithm>
#include <cmath>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <memory>
#include <new>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

extern char **environ;

namespace {
QString mountPath(const QByteArray &encoded, bool clean = true)
{
    // Linux mountinfo escapes whitespace and literal backslashes as octal.
    QByteArray result;
    for (qsizetype i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '\\' && i + 3 < encoded.size()) {
            const auto seq = encoded.mid(i + 1, 3);
            if (seq == "040" || seq == "011" || seq == "012" || seq == "134") {
                result.append(char(seq.toInt(nullptr, 8)));
                i += 3;
                continue;
            }
        }
        result.append(encoded[i]);
    }
    const QString decoded = QFile::decodeName(result);
    return clean ? QDir::cleanPath(decoded) : decoded;
}

std::optional<QByteArray> readMountInfo()
{
    QFile file(QStringLiteral("/proc/self/mountinfo"));
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    constexpr qsizetype limit = qsizetype{4} * 1024 * 1024;
    QByteArray bytes;
    while (true) {
        const auto chunk = file.read(qint64{64} * 1024);
        if (file.error() != QFileDevice::NoError) return std::nullopt;
        if (chunk.isEmpty()) break;
        if (bytes.size() + chunk.size() > limit) return std::nullopt;
        bytes.append(chunk);
    }
    return bytes;
}

QJsonObject encodeReading(const DriveStorage::Reading &r)
{
    return {{"mount", r.mount}, {"mountId", r.mountId}, {"name", r.name},
            {"device", r.device}, {"filesystem", r.filesystem}, {"block", r.block},
            {"listed", r.listed}, {"capacityValid", r.capacityValid},
            {"usage", r.usage}, {"used", r.used}, {"available", r.available}};
}
}

namespace DriveStorage {
MountIds parseMountIds(const QByteArray &mountInfo)
{
    MountIds result;
    for (const auto &line : mountInfo.split('\n')) {
        const auto parts = line.split(' ');
        if (parts.size() < 7 || !parts.contains("-")) continue;
        bool ok = false;
        const auto id = parts[0].toULongLong(&ok);
        if (!ok || id == 0) continue;
        const auto path = mountPath(parts[4]);
        if (path.startsWith('/')) result.insert(path, QString::number(id));
    }
    return result;
}

std::optional<MountIds> mountIds()
{
    const auto bytes = readMountInfo();
    if (!bytes) return std::nullopt;
    auto result = parseMountIds(*bytes);
    if (!result.contains(QStringLiteral("/"))) return std::nullopt;
    return result;
}

void discardChangedMounts(Snapshot &snapshot, const MountIds &current)
{
    snapshot.removeIf([&current](const Reading &r) {
        return r.mountId.isEmpty() || current.value(r.mount) != r.mountId;
    });
}

Snapshot parseMountInventory(const QByteArray &mountInfo)
{
    static const QSet<QString> virtualTypes = {
        "proc", "sysfs", "devtmpfs", "tmpfs", "devpts", "cgroup", "cgroup2",
        "overlay", "squashfs", "mqueue", "securityfs", "debugfs", "tracefs",
        "configfs", "fusectl", "ramfs", "autofs", "pstore", "bpf", "hugetlbfs",
        "rpc_pipefs", "binfmt_misc", "nsfs", "efivarfs", "fuse.portal", "fuse.gvfsd-fuse"
    };
    // Resolve stacked mounts using the same identity policy as parseMountIds.
    const auto ids = parseMountIds(mountInfo);
    QHash<QString, Reading> byMount;
    for (const auto &line : mountInfo.split('\n')) {
        const auto parts = line.split(' ');
        const auto separator = parts.indexOf("-");
        if (separator < 6 || separator + 3 >= parts.size()) continue;
        const auto mount = mountPath(parts[4]);
        const auto id = QString::fromLatin1(parts[0]);
        if (ids.value(mount) != id || id.isEmpty()) continue;
        const QString fs = QString::fromLatin1(parts[separator + 1]);
        const bool root = mount == QLatin1String("/");
        if (!root && virtualTypes.contains(fs.toLower())) continue;
        const auto blockParts = parts[2].split(':');
        bool majorOk = false, minorOk = false;
        if (blockParts.size() != 2) continue;
        const auto majorNumber = blockParts[0].toUInt(&majorOk);
        const auto minorNumber = blockParts[1].toUInt(&minorOk);
        if (!majorOk || !minorOk) continue;
        Reading r;
        r.mount = mount; r.mountId = id; r.filesystem = fs;
        r.device = mountPath(parts[separator + 2], false);
        r.block = QStringLiteral("%1:%2").arg(majorNumber).arg(minorNumber);
        r.listed = !virtualTypes.contains(fs.toLower());
        r.name = root ? QStringLiteral("Root filesystem (/)") :
            QStringLiteral("%1 (%2)").arg(r.device, mount);
        byMount.insert(mount, r);
    }
    Snapshot result = byMount.values();
    std::sort(result.begin(), result.end(), [](const Reading &a, const Reading &b) {
        if (a.mount == b.mount) return false;
        if (a.mount == QLatin1String("/")) return true;
        if (b.mount == QLatin1String("/")) return false;
        const int ci = QString::compare(a.mount, b.mount, Qt::CaseInsensitive);
        return ci == 0 ? a.mount < b.mount : ci < 0;
    });
    return result;
}

std::optional<Snapshot> mountInventory()
{
    const auto bytes = readMountInfo();
    if (!bytes) return std::nullopt;
    auto result = parseMountInventory(*bytes);
    if (result.isEmpty() || result.first().mount != QLatin1String("/")) return std::nullopt;
    return result;
}

QByteArray encode(const Snapshot &readings)
{
    // Transport is one independently bounded volume, not a fleet-wide result.
    if (readings.size() != 1) return {};
    const auto bytes = QJsonDocument(QJsonObject{{"version", ProtocolVersion},
        {"volumes", QJsonArray{encodeReading(readings.first())}}}).toJson(QJsonDocument::Compact);
    return bytes.size() <= MaxReplyBytes ? bytes : QByteArray{};
}

QByteArray scanVolume(const QString &mount, const QString &mountId)
{
    const auto before = mountInventory();
    if (!before) return {};
    const auto match = std::find_if(before->cbegin(), before->cend(), [&](const Reading &r) {
        return r.mount == mount && r.mountId == mountId;
    });
    if (match == before->cend()) return {};
    Reading r = *match;
    // Every potentially blocking pathname operation is limited to this child.
    struct statvfs v = {};
    if (::statvfs(QFile::encodeName(mount).constData(), &v) == 0 && v.f_blocks > 0
        && v.f_bfree <= v.f_blocks && v.f_bavail <= v.f_blocks && v.f_frsize > 0) {
        const double total = static_cast<double>(v.f_blocks);
        const double free = static_cast<double>(v.f_bavail);
        const double toGiB = static_cast<double>(v.f_frsize) / 1073741824.0;
        r.capacityValid = true;
        r.usage = qBound(0.0, (1.0 - free / total) * 100.0, 100.0);
        r.used = (total - static_cast<double>(v.f_bfree)) * toGiB;
        r.available = free * toGiB;
        if (mount != QLatin1String("/")) {
            const QStorageInfo storage(mount); // Never enumerate all mountedVolumes().
            const QString label = storage.displayName().trimmed();
            if (storage.rootPath() == mount && !label.isEmpty() && label != mount)
                r.name = QStringLiteral("%1 (%2)").arg(label, mount);
        }
    }
    const auto after = mountIds();
    if (!after || after->value(mount) != mountId) return {};
    return encode({r});
}

// Fixed slots shared across cooperating processes of the same uid. Never unlink
// lock files (unlink/recreate would permit two owners of the same slot).
static QByteArray workerDirectory()
{
#ifdef SIDEBAR_DRIVE_TEST_LOCK_DIRECTORY
    // Keep the regression executable's real flock slots local to its build.
    const auto root = QFile::encodeName(QCoreApplication::applicationDirPath());
#else
    const QByteArray root("/tmp");
#endif
    return root + "/sidebar-diagnostics-drive-probes-" + QByteArray::number(::getuid());
}

bool validInheritedWorkerSlot(int fd)
{
    struct stat info = {};
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != ::getuid()
        || (info.st_mode & 0777) != 0600 || info.st_nlink != 1) return false;
    const QByteArray procPath = QByteArray("/proc/self/fd/") + QByteArray::number(fd);
    char target[512];
    const auto length = ::readlink(procPath.constData(), target, sizeof(target));
    if (length <= 0 || length >= ssize_t(sizeof(target))) return false;
    const QByteArray actual(target, length);
    for (int i = 0; i < MaxWorkers; ++i) {
        if (actual == workerDirectory() + "/" + QByteArray::number(i) + ".lock")
            return ::flock(fd, LOCK_EX | LOCK_NB) == 0;
    }
    return false;
}

int acquireWorkerSlot()
{
    const auto uid = ::getuid();
    const QByteArray path = workerDirectory();
    if (::mkdir(path.constData(), 0700) != 0 && errno != EEXIST) return -1;
    const int dir = ::open(path.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) return -1;
    struct stat info = {};
    if (::fstat(dir, &info) != 0 || info.st_uid != uid || (info.st_mode & 0777) != 0700) {
        ::close(dir); return -1;
    }
    int result = -1;
    for (int i = 0; i < MaxWorkers; ++i) {
        const QByteArray name = QByteArray::number(i) + ".lock";
        const int fd = ::openat(dir, name.constData(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
        if (fd < 0) continue;
        struct stat slot = {};
        if (::fstat(fd, &slot) == 0 && S_ISREG(slot.st_mode) && slot.st_uid == uid
            && (slot.st_mode & 0777) == 0600 && slot.st_nlink == 1 && ::flock(fd, LOCK_EX | LOCK_NB) == 0) {
            result = fd; break;
        }
        ::close(fd);
    }
    ::close(dir);
    return result;
}

std::optional<Snapshot> decode(const QByteArray &bytes)
{
    if (bytes.isEmpty() || bytes.size() > MaxReplyBytes) return std::nullopt;
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) return std::nullopt;
    const auto envelope = doc.object();
    if (envelope.value("version") != QJsonValue(ProtocolVersion) || !envelope.value("volumes").isArray()) return std::nullopt;
    const auto array = envelope.value("volumes").toArray();
    if (array.size() != 1) return std::nullopt;
    Snapshot result;
    QSet<QString> seen;
    for (const auto &value : array) {
        if (!value.isObject()) return std::nullopt;
        const auto o = value.toObject();
        for (const auto *key : {"mount", "mountId", "name", "device", "filesystem", "block"})
            if (!o.value(QLatin1String(key)).isString()) return std::nullopt;
        Reading r;
        r.mount = o.value("mount").toString();
        r.mountId = o.value("mountId").toString();
        r.name = o.value("name").toString();
        r.device = o.value("device").toString();
        r.filesystem = o.value("filesystem").toString();
        r.block = o.value("block").toString();
        bool idOk = false;
        const auto id = r.mountId.toULongLong(&idOk);
        if (!r.mount.startsWith('/') || seen.contains(r.mount) || !idOk || id == 0
            || !o.value("listed").isBool() || !o.value("capacityValid").isBool()) return std::nullopt;
        if (!r.block.isEmpty()) {
            const auto parts = r.block.split(':');
            bool majorOk = false, minorOk = false;
            if (parts.size() != 2) return std::nullopt;
            parts[0].toUInt(&majorOk); parts[1].toUInt(&minorOk);
            if (!majorOk || !minorOk || r.block.contains('/') || r.block.contains(' ')) return std::nullopt;
        }
        r.listed = o.value("listed").toBool();
        r.capacityValid = o.value("capacityValid").toBool();
        r.usage = o.value("usage").toDouble(-1);
        r.used = o.value("used").toDouble(-1);
        r.available = o.value("available").toDouble(-1);
        if (!std::isfinite(r.usage) || r.usage < 0 || r.usage > 100
            || !std::isfinite(r.used) || r.used < 0
            || !std::isfinite(r.available) || r.available < 0) return std::nullopt;
        seen.insert(r.mount);
        result.append(r);
    }
    std::sort(result.begin(), result.end(), [](const Reading &a, const Reading &b) {
        if (a.mount == b.mount) return false;
        if (a.mount == QLatin1String("/")) return true;
        if (b.mount == QLatin1String("/")) return false;
        const int ci = QString::compare(a.mount, b.mount, Qt::CaseInsensitive);
        return ci == 0 ? a.mount < b.mount : ci < 0;
    });
    return result;
}
}

class DriveProbe::WorkerTimer final : public QTimer
{
public:
    explicit WorkerTimer(QObject *parent) : QTimer(parent)
    {
        connect(this, &QTimer::timeout, this, [this] {
            if (probe) {
                probe->poll();
            } else if (detachedPid >= 0) {
                const auto done = detachedPid == 0 ? 0 : ::waitpid(detachedPid, nullptr, WNOHANG);
                if (done == detachedPid || (done < 0 && errno == ECHILD)) {
                    stop();
                    deleteLater();
                }
            }
        });
    }

    DriveProbe *probe = nullptr;
    pid_t detachedPid = -1; // -1 during setup, 0 if already reaped on detachment.
};

DriveProbe::DriveProbe(QString program, QStringList arguments, int timeoutMs, QObject *parent)
    : QObject(parent), m_program(std::move(program)), m_arguments(std::move(arguments)),
      m_timeoutMs(timeoutMs)
{
}

DriveProbe::~DriveProbe()
{
    closePipe();
    if (m_pid > 0) {
        m_signal(m_pid, SIGKILL);
        // Never wait for a blocked kernel filesystem operation during shutdown.
        const pid_t pid = m_pid;
        const pid_t result = ::waitpid(pid, nullptr, WNOHANG);
        // The running application-owned timer can reap this child without
        // allocating or blocking here. At process exit the kernel adopts survivors.
        if (m_timer) {
            m_timer->probe = nullptr;
            m_timer->detachedPid = (result == 0 || (result < 0 && errno == EINTR)) ? pid : 0;
        }
    }
}

void DriveProbe::closePipe()
{
    if (m_fd >= 0) { ::close(m_fd); m_fd = -1; }
}

bool DriveProbe::start()
{
    if (busy()) return false;
    m_reply.clear();
    m_aborted = false;
    m_timedOut = false;
    int lock = DriveStorage::acquireWorkerSlot();
    if (lock >= 0 && lock <= STDERR_FILENO) {
        const int moved = ::fcntl(lock, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        ::close(lock); lock = moved;
    }
    if (lock < 0) return false; // shared worker limit, retry on a later tick
    struct LockCloser { int fd; ~LockCloser() { ::close(fd); } } closer{lock};
    auto *app = QCoreApplication::instance();
    if (!app || QCoreApplication::closingDown() || QThread::currentThread() != app->thread()
        || thread() != app->thread()) {
        Q_EMIT failed();
        return false;
    }
    std::unique_ptr<WorkerTimer> timer;
    QPointer<WorkerTimer> guardedTimer;
    std::vector<QByteArray> strings;
    std::vector<char *> argv;
    try {
        // Prepare polling and detached reaping before any child or pipe exists.
        timer.reset(m_createTimer ? m_createTimer(app) : new WorkerTimer(app));
        guardedTimer = timer.get();
        timer->start(100);
        strings.push_back(QFile::encodeName(m_program));
        for (const auto &arg : m_arguments) strings.push_back(arg.toLocal8Bit());
        for (auto &str : strings) argv.push_back(str.data());
        argv.push_back(nullptr);
    } catch (const std::bad_alloc &) {
        Q_EMIT failed();
        return false;
    }
    if (!timer->isActive()) {
        Q_EMIT failed();
        return false;
    }
    int pipes[2];
    if (::pipe2(pipes, O_CLOEXEC) != 0) { Q_EMIT failed(); return false; }
    // Ensure file actions work even if launched with closed standard fds.
    for (int &fd : pipes) {
        if (fd > STDERR_FILENO) continue;
        const int moved = ::fcntl(fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (moved < 0) {
            ::close(pipes[0]); ::close(pipes[1]); Q_EMIT failed(); return false;
        }
        ::close(fd); fd = moved;
    }
    if (::fcntl(pipes[0], F_SETFL, O_NONBLOCK) < 0) {
        ::close(pipes[0]); ::close(pipes[1]); Q_EMIT failed(); return false;
    }
    posix_spawn_file_actions_t actions;
    int rc = ::posix_spawn_file_actions_init(&actions);
    if (rc != 0) { ::close(pipes[0]); ::close(pipes[1]); Q_EMIT failed(); return false; }
    rc = ::posix_spawn_file_actions_adddup2(&actions, pipes[1], STDOUT_FILENO);
    if (!rc) rc = ::posix_spawn_file_actions_addclose(&actions, pipes[0]);
    if (!rc) rc = ::posix_spawn_file_actions_addclose(&actions, pipes[1]);
    if (!rc) rc = ::posix_spawn_file_actions_adddup2(&actions, lock, DriveStorage::WorkerLockFd);
    pid_t child = -1;
    if (!rc) rc = ::posix_spawn(&child, strings[0].constData(), &actions, nullptr, argv.data(), environ);
    ::posix_spawn_file_actions_destroy(&actions);
    ::close(pipes[1]);
    if (rc != 0) { ::close(pipes[0]); Q_EMIT failed(); return false; }
    m_pid = child;
    m_fd = pipes[0];
    m_elapsed.start();
    m_timer = guardedTimer;
    timer.release();
    m_timer->probe = this;
    return true;
}

void DriveProbe::abortScan()
{
    if (m_aborted) return;
    m_aborted = true;
    closePipe();
    m_reply.clear();
    if (m_pid > 0) m_signal(m_pid, SIGKILL);
    m_timer->start(1000); // A D-state child may take arbitrarily long to exit.
}

void DriveProbe::poll()
{
    const bool wasAborted = m_aborted;
    if (m_fd >= 0) {
        char buffer[8192];
        while (true) {
            const auto count = ::read(m_fd, buffer, sizeof(buffer));
            if (count > 0) {
                if (m_reply.size() + count > DriveStorage::MaxReplyBytes) { abortScan(); break; }
                m_reply.append(buffer, count);
            } else if (count == 0) { closePipe(); break; }
            else if (errno == EINTR) continue;
            else if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            else { abortScan(); break; }
        }
    }
    int status = 0;
    const pid_t reaped = ::waitpid(m_pid, &status, WNOHANG);
    if (reaped == 0 || (reaped < 0 && errno == EINTR)) {
        if (m_elapsed.elapsed() >= m_timeoutMs) {
            m_timedOut = true;
            abortScan();
        }
        if (!wasAborted && m_aborted) Q_EMIT failed();
        return;
    }
    // If the child exited between read and waitpid, drain the remaining bytes
    // before delivering; no writer remains in our single-process protocol.
    const bool success = reaped == m_pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    m_pid = -1;
    bool drainFailed = false;
    if (!m_aborted && m_fd >= 0) {
        char buffer[8192];
        while (true) {
            const auto count = ::read(m_fd, buffer, sizeof(buffer));
            if (count > 0 && m_reply.size() + count <= DriveStorage::MaxReplyBytes) m_reply.append(buffer, count);
            else if (count < 0 && errno == EINTR) continue;
            else if (count == 0) break;
            else { drainFailed = true; break; }
        }
    }
    closePipe();
    m_timer->stop();
    m_timer->probe = nullptr;
    m_timer->deleteLater();
    m_timer.clear();
    if (m_aborted) {
        if (!wasAborted) Q_EMIT failed();
        return;
    }
    if (!drainFailed && success && m_elapsed.elapsed() < m_timeoutMs && !m_reply.isEmpty())
        Q_EMIT completed(m_reply);
    else
        Q_EMIT failed();
}
