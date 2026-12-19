#include "AutostartController.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUuid>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace {
using Controller = AutostartController;
constexpr char DesktopId[] = "io.github.jpetovello.SidebarDiagnostics.desktop";
constexpr int MaxEntrySize = 64 * 1024;
const QByteArray Launcher =
    "[Desktop Entry]\n"
    "Type=Application\n"
    "Name=Sidebar Diagnostics for KDE Plasma\n"
    "Icon=io.github.jpetovello.SidebarDiagnostics\n"
    "Exec=sidebar-diagnostics-kde --layer-shell\n"
    "Terminal=false\n"
    "OnlyShowIn=KDE;\n"
    "X-SidebarDiagnostics-Managed=true\n";
const QByteArray Mask = "[Desktop Entry]\nHidden=true\nX-SidebarDiagnostics-Managed=true\n";

const QByteArray &packagedLauncher()
{
    static const QByteArray contents = [] {
        QFile file(QStringLiteral(":/sidebar/packaging/") + QLatin1String(DesktopId));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }();
    return contents;
}

class Fd {
public:
    Fd() = default;
    explicit Fd(int fd) : m_fd(fd) {}
    ~Fd() { if (m_fd >= 0) ::close(m_fd); }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    Fd(Fd &&other) noexcept : m_fd(std::exchange(other.m_fd, -1)) {}
    Fd &operator=(Fd &&other) noexcept
    {
        std::swap(m_fd, other.m_fd);
        return *this;
    }
    int get() const { return m_fd; }
    explicit operator bool() const { return m_fd >= 0; }

private:
    int m_fd = -1;
};

QString accessError(const QString &path, int error)
{
    return QStringLiteral("Cannot safely access %1 (%2). Check the path and permissions.")
        .arg(path, QString::fromLocal8Bit(std::strerror(error)));
}

QString userDirectoryError(int fd, const QString &path)
{
    struct stat info {};
    if (::fstat(fd, &info) != 0)
        return accessError(path, errno);
    if (info.st_uid != ::geteuid())
        return QStringLiteral("The autostart configuration directory %1 must be owned by the current user.").arg(path);
    // Existing XDG configuration directories use the user's filesystem access controls.
    if (info.st_mode & S_IWOTH)
        return QStringLiteral("The autostart configuration directory %1 must not be world-writable.").arg(path);
    return {};
}

bool privateStagingDirectory(int fd)
{
    struct stat info {};
    return ::fstat(fd, &info) == 0 && info.st_uid == ::geteuid()
        && !(info.st_mode & (S_IWGRP | S_IWOTH));
}

struct Directory {
    Fd fd;
    QString error;
};

// Walk each component from an open directory, rejecting symlinks throughout.
Directory openAutostart(const QString &base, bool create)
{
    const QString path = base + QStringLiteral("/autostart");
    auto components = base.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (create && components.contains(QStringLiteral("..")))
        return {{}, QStringLiteral("Use an XDG_CONFIG_HOME path without parent directory components.")};
    components.append(QStringLiteral("autostart"));
    constexpr int pathFlags = O_NOFOLLOW | O_DIRECTORY | O_CLOEXEC;
    Fd current(::open("/", O_PATH | pathFlags));
    if (!current)
        return {{}, accessError(path, errno)};

    for (qsizetype index = 0; index < components.size(); ++index) {
        const bool last = index == components.size() - 1;
        const int flags = pathFlags | (last ? O_RDONLY : O_PATH);
        if (last && create) {
            const QString error = userDirectoryError(current.get(), base);
            if (!error.isEmpty())
                return {{}, error};
        }
        const QByteArray name = QFile::encodeName(components.at(index));
        Fd next(::openat(current.get(), name.constData(), flags));
        if (!next && errno == ENOENT && create) {
            if (::mkdirat(current.get(), name.constData(), 0700) != 0 && errno != EEXIST)
                return {{}, accessError(path, errno)};
            next = Fd(::openat(current.get(), name.constData(), flags));
            if (!next)
                return {{}, accessError(path, errno)};
        }
        if (!next) {
            if (errno == ENOENT)
                return {};
            return {{}, accessError(path, errno)};
        }
        current = std::move(next);
    }
    if (create) {
        const QString error = userDirectoryError(current.get(), path);
        if (!error.isEmpty())
            return {{}, error};
    }
    return {std::move(current), {}};
}

struct Entry {
    bool present = false;
    bool replaceable = false;
    bool standard = false;
    Controller::State state = Controller::Disabled;
    QString path;
    QString issue;
    QByteArray contents;
    struct stat info {};
};

using Fields = QHash<QString, QString>;

bool parseEntry(const QByteArray &contents, Fields &fields, bool &extraGroups)
{
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString decoded = decoder(contents);
    if (decoder.hasError() || decoded.contains(QChar::Null))
        return false;
    static const QRegularExpression keyPattern(QStringLiteral(
        R"(^([A-Za-z0-9-]+(?:\[[A-Za-z0-9_.@-]+\])?)[ \t]*=(.*)$)"));
    QSet<QString> groups;
    QSet<QString> keys;
    QString group;
    for (QString line : decoded.split(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            group = line.sliced(1, line.size() - 2);
            if (group.isEmpty() || group.contains(QLatin1Char('[')) || group.contains(QLatin1Char(']'))
                || groups.contains(group)
                || (groups.isEmpty() && group != QLatin1String("Desktop Entry")))
                return false;
            groups.insert(group);
            keys.clear();
            continue;
        }
        const auto match = keyPattern.match(line);
        if (group.isEmpty() || !match.hasMatch() || keys.contains(match.captured(1)))
            return false;
        const QString key = match.captured(1);
        keys.insert(key);
        if (group == QLatin1String("Desktop Entry"))
            fields.insert(key, match.captured(2).trimmed());
    }
    extraGroups = groups.size() > 1;
    return groups.contains(QStringLiteral("Desktop Entry"));
}

// Desktop entry escapes apply before Exec parsing. A list additionally allows
// an escaped semicolon as part of a single item.
bool decodeValue(QStringView value, bool list, QStringList &items)
{
    QString item;
    for (qsizetype index = 0; index < value.size(); ++index) {
        const QChar character = value.at(index);
        if (list && character == QLatin1Char(';')) {
            items.append(item);
            item.clear();
        } else if (character != QLatin1Char('\\')) {
            item += character;
        } else {
            if (++index == value.size())
                return false;
            switch (value.at(index).unicode()) {
            case 's': item += QLatin1Char(' '); break;
            case 'n': item += QLatin1Char('\n'); break;
            case 't': item += QLatin1Char('\t'); break;
            case 'r': item += QLatin1Char('\r'); break;
            case '\\': item += QLatin1Char('\\'); break;
            case ';':
                if (!list)
                    return false;
                item += QLatin1Char(';');
                break;
            default: return false;
            }
        }
    }
    items.append(item);
    return true;
}

void classify(Entry &entry)
{
    const auto conflict = [&entry](const QString &reason) {
        entry.state = Controller::Unknown;
        entry.issue = QStringLiteral("%1 Inspect %2 in KDE System Settings or a text editor.")
                          .arg(reason, entry.path);
    };
    Fields fields;
    bool extraGroups = false;
    if (!parseEntry(entry.contents, fields, extraGroups)) {
        conflict(QStringLiteral("The autostart entry is malformed."));
        return;
    }
    for (const auto key : {"Hidden", "DBusActivatable", "X-systemd-skip", "Terminal", "StartupNotify", "NoDisplay"}) {
        const auto value = fields.constFind(QLatin1String(key));
        if (value != fields.cend() && *value != QLatin1String("true") && *value != QLatin1String("false")) {
            conflict(QStringLiteral("The autostart entry has an invalid %1 value.").arg(QLatin1String(key)));
            return;
        }
    }
    const bool hidden = fields.value(QStringLiteral("Hidden")) == QLatin1String("true");
    if (hidden && !extraGroups && (fields.size() == 1 || entry.contents == Mask)) {
        entry.standard = true;
        return;
    }
    const QString type = fields.value(QStringLiteral("Type"));
    const QString exec = fields.value(QStringLiteral("Exec"));
    QStringList command;
    const bool decodedCommand = decodeValue(exec, false, command);
    const bool dbus = fields.value(QStringLiteral("DBusActivatable")) == QLatin1String("true");
    const bool hasName = !fields.value(QStringLiteral("Name")).trimmed().isEmpty();
    if (!hidden && (type.isEmpty() || !hasName || !decodedCommand
        || (type == QLatin1String("Application") && exec.isEmpty() && !dbus)
        || (fields.contains(QStringLiteral("OnlyShowIn")) && fields.contains(QStringLiteral("NotShowIn"))))) {
        conflict(QStringLiteral("The autostart entry is malformed."));
        return;
    }

    static const QRegularExpression commandPattern(
        QStringLiteral(R"(^(?:sidebar-diagnostics-kde|"sidebar-diagnostics-kde")[ \t]+--layer-shell$)"));
    const bool standardCommand = decodedCommand && type == QLatin1String("Application")
        && commandPattern.match(command.first()).hasMatch();
    static const QSet<QString> standardMetadata = {
        QStringLiteral("Type"), QStringLiteral("Name"), QStringLiteral("GenericName"),
        QStringLiteral("Comment"), QStringLiteral("Exec"), QStringLiteral("Icon"),
        QStringLiteral("Terminal"), QStringLiteral("StartupNotify"), QStringLiteral("Categories"),
        QStringLiteral("Hidden"), QStringLiteral("OnlyShowIn"), QStringLiteral("NotShowIn"),
        QStringLiteral("NoDisplay"), QStringLiteral("TryExec"),
        QStringLiteral("X-SidebarDiagnostics-Managed")
    };
    entry.standard = standardCommand && hasName && !extraGroups
        && fields.value(QStringLiteral("Terminal")) != QLatin1String("true");
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        if (!standardMetadata.contains(it.key())
            && !it.key().startsWith(QStringLiteral("Name["))
            && !it.key().startsWith(QStringLiteral("GenericName["))
            && !it.key().startsWith(QStringLiteral("Comment["))) {
            entry.standard = false;
            break;
        }
    }
    if (hidden)
        return;

    // KDE is the target desktop. NoDisplay affects menus, independently of
    // autostart. Excluded entries still shadow entries of the same filename.
    QStringList only;
    QStringList excluded;
    if (!decodeValue(fields.value(QStringLiteral("OnlyShowIn")), true, only)
        || !decodeValue(fields.value(QStringLiteral("NotShowIn")), true, excluded)) {
        conflict(QStringLiteral("The autostart entry has a malformed desktop list."));
        return;
    }
    if ((fields.contains(QStringLiteral("OnlyShowIn")) && !only.contains(QStringLiteral("KDE")))
        || excluded.contains(QStringLiteral("KDE")))
        return;
    if (fields.contains(QStringLiteral("TryExec"))) {
        QStringList resolved;
        if (!decodeValue(fields.value(QStringLiteral("TryExec")), false, resolved) || resolved.first().isEmpty()
            || (!resolved.first().startsWith(QLatin1Char('/')) && resolved.first().contains(QLatin1Char('/')))) {
            conflict(QStringLiteral("The autostart entry has a malformed TryExec value."));
            return;
        }
        if (QStandardPaths::findExecutable(resolved.first()).isEmpty())
            return;
    }
    if (fields.contains(QStringLiteral("X-KDE-autostart-condition"))
        || fields.value(QStringLiteral("X-systemd-skip")) == QLatin1String("true") || dbus) {
        conflict(QStringLiteral("This autostart entry uses a session-specific activation rule."));
        return;
    }

    if (!standardCommand) {
        conflict(QStringLiteral("This desktop identifier is used by a different autostart command."));
        return;
    }

    entry.state = Controller::Enabled;
}

Entry readEntry(int directory, const char *name, const QString &path)
{
    Entry entry;
    entry.path = path;
    // O_PATH pins the object without opening devices or blocking on FIFOs.
    // The proc fd path opens that same object after the regular-file check.
    Fd pinned(::openat(directory, name, O_PATH | O_NOFOLLOW | O_CLOEXEC));
    if (!pinned && errno == ENOENT)
        return entry;

    entry.present = true;
    const auto unsafe = [&entry](const QString &reason) {
        entry.state = Controller::Unknown;
        entry.issue = reason;
        return entry;
    };
    if (!pinned || ::fstat(pinned.get(), &entry.info) != 0)
        return unsafe(accessError(path, errno));
    if (!S_ISREG(entry.info.st_mode) || entry.info.st_size > MaxEntrySize)
        return unsafe(QStringLiteral("Inspect %1. Autostart requires a small regular file.").arg(path));

    QFile input(QStringLiteral("/proc/self/fd/%1").arg(pinned.get()));
    if (!input.open(QIODevice::ReadOnly))
        return unsafe(QStringLiteral("Cannot read %1. Check its permissions.").arg(path));
    entry.contents = input.read(MaxEntrySize + 1);
    if (input.error() != QFileDevice::NoError || entry.contents.size() > MaxEntrySize)
        return unsafe(QStringLiteral("Cannot read a complete desktop entry from %1.").arg(path));
    struct stat after {};
    if (::fstat(pinned.get(), &after) != 0
        || after.st_size != entry.contents.size()
        || after.st_mtim.tv_sec != entry.info.st_mtim.tv_sec || after.st_mtim.tv_nsec != entry.info.st_mtim.tv_nsec
        || after.st_ctim.tv_sec != entry.info.st_ctim.tv_sec || after.st_ctim.tv_nsec != entry.info.st_ctim.tv_nsec)
        return unsafe(QStringLiteral("%1 changed while reading it. Reopen Settings and try again.").arg(path));

    classify(entry);
    // Recognize KDE's exact copy of the packaged entry. The metadata allowlist
    // and management marker do not establish permission to replace a file.
    const bool exactTemplate = entry.contents == Launcher || entry.contents == Mask
        || (entry.state == Controller::Enabled && entry.standard && entry.contents == packagedLauncher());
    entry.replaceable = exactTemplate && entry.info.st_uid == ::geteuid() && entry.info.st_nlink == 1
        && !(entry.info.st_mode & (S_IWGRP | S_IWOTH));
    return entry;
}

QString location(const QString &base)
{
    return base + QStringLiteral("/autostart/") + QLatin1String(DesktopId);
}

Entry readLocation(const QString &base)
{
    const auto directory = openAutostart(base, false);
    if (!directory.error.isEmpty()) {
        Entry entry;
        entry.present = true;
        entry.state = Controller::Unknown;
        entry.path = location(base);
        entry.issue = directory.error;
        return entry;
    }
    if (!directory.fd)
        return {};
    return readEntry(directory.fd.get(), DesktopId, location(base));
}

struct ConfigPaths {
    QString user;
    QStringList system;
    bool overlapsSystem = false;
};

ConfigPaths paths()
{
    ConfigPaths result;
    result.user = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!result.user.startsWith(QLatin1Char('/')))
        result.user = QDir::home().filePath(QStringLiteral(".config"));
    const QString cleanUser = QDir::cleanPath(result.user);
    result.overlapsSystem = cleanUser == QLatin1String("/etc/xdg");
    const QString configured = qEnvironmentVariable("XDG_CONFIG_DIRS");
    const auto directories = (configured.isEmpty() ? QStringLiteral("/etc/xdg") : configured)
                                 .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const auto &base : directories) {
        if (!base.startsWith(QLatin1Char('/')))
            continue;
        if (QDir::cleanPath(base) == cleanUser)
            result.overlapsSystem = true;
        else
            result.system.append(base);
    }
    return result;
}

Entry systemEntry(const ConfigPaths &config)
{
    for (const auto &base : config.system) {
        Entry entry = readLocation(base);
        if (entry.present)
            return entry;
    }
    return {};
}

Entry effectiveEntry(const ConfigPaths &config)
{
    Entry user = readLocation(config.user);
    return user.present ? user : systemEntry(config);
}

QString conflictWith(const Entry &entry)
{
    if (!entry.issue.isEmpty())
        return entry.issue;
    return QStringLiteral("This autostart entry is managed outside Sidebar Diagnostics. "
                          "Change it in KDE System Settings or review %1.").arg(entry.path);
}

struct Change {
    bool needed = false;
    QByteArray replacement;
    QString error;
};

Change planChange(const ConfigPaths &config, const Entry &user, bool enable)
{
    const auto matches = [enable](const Entry &entry) {
        return entry.state == (enable ? Controller::Enabled : Controller::Disabled);
    };
    if (user.present && matches(user))
        return {};
    if (user.present && !user.replaceable)
        return {.error = conflictWith(user)};

    const Entry system = systemEntry(config);
    if (!user.present && matches(system))
        return {};
    if (system.state == Controller::Unknown
        || (system.present && !system.standard && (enable || system.state == Controller::Enabled)))
        return {.error = conflictWith(system)};

    if (matches(system))
        return {.needed = true};
    return {.needed = true, .replacement = enable ? Launcher : Mask};
}

bool writeAll(int fd, const QByteArray &contents)
{
    qsizetype offset = 0;
    while (offset < contents.size()) {
        const ssize_t count = ::write(fd, contents.constData() + offset, contents.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return false;
        offset += count;
    }
    return ::fsync(fd) == 0;
}

QString applyChange(int fd, const QString &path, const Entry &previous, const Change &change)
{
    const QByteArray stagingName = ".sidebar-autostart-" + QUuid::createUuid().toByteArray(QUuid::Id128);
    if (::mkdirat(fd, stagingName.constData(), 0700) != 0)
        return accessError(path, errno);
    Fd staging(::openat(fd, stagingName.constData(), O_RDONLY | O_NOFOLLOW | O_DIRECTORY | O_CLOEXEC));
    const QString stagingPath = QFileInfo(path).dir().filePath(QFile::decodeName(stagingName));
    if (!staging)
        return accessError(stagingPath, errno);
    if (!privateStagingDirectory(staging.get()))
        return QStringLiteral("Cannot safely open the temporary directory %1.").arg(stagingPath);

    const auto perform = [&]() -> QString {
        Fd output;
        if (!change.replacement.isEmpty()) {
            output = Fd(::openat(staging.get(), "new", O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
            if (!output || !writeAll(output.get(), change.replacement))
                return QStringLiteral("Cannot write the autostart entry at %1. Check permissions and free space.").arg(path);
        }

        const auto restore = [&](const QString &reason) {
            if (::renameat2(staging.get(), "previous", fd, DesktopId, RENAME_NOREPLACE) == 0)
                return reason;
            return reason + QStringLiteral(" A preserved entry needs manual recovery from %1/previous.")
                                .arg(stagingPath);
        };
        if (previous.present) {
            // Capture without overwriting another name. Verify the captured
            // object before deleting it, even if an editor raced our read.
            if (::renameat2(fd, DesktopId, staging.get(), "previous", RENAME_NOREPLACE) != 0)
                return accessError(path, errno);
            const Entry captured = readEntry(staging.get(), "previous", path);
            if (!captured.replaceable || captured.contents != previous.contents
                || captured.info.st_dev != previous.info.st_dev
                || captured.info.st_ino != previous.info.st_ino) {
                return restore(QStringLiteral("The autostart entry changed during the request. Review %1 and try again.")
                                   .arg(path));
            }
        }

        // Publishing a complete file cannot replace an entry added by an
        // external editor in the meantime.
        if (output && ::renameat2(staging.get(), "new", fd, DesktopId, RENAME_NOREPLACE) != 0) {
            const QString reason = accessError(path, errno);
            return previous.present ? restore(reason) : reason;
        }
        if (previous.present && ::unlinkat(staging.get(), "previous", 0) != 0)
            return QStringLiteral("The previous launcher needs cleanup in %1/previous.").arg(stagingPath);
        return {};
    };
    const QString error = perform();
    ::unlinkat(staging.get(), "new", 0);
    ::unlinkat(fd, stagingName.constData(), AT_REMOVEDIR);
    return error;
}
} // namespace

void AutostartController::publish(State state, const QString &error)
{
    if (m_state == state && m_error == error)
        return;
    m_state = state;
    m_error = error;
    emit changed();
}

void AutostartController::refresh()
{
    const Entry entry = effectiveEntry(paths());
    publish(entry.state, entry.issue);
}

void AutostartController::setEnabled(bool enabled)
{
    const auto config = paths();
    const auto request = [&]() -> QString {
        const auto initial = planChange(config, readLocation(config.user), enabled);
        if (!initial.needed)
            return initial.error;
        if (config.overlapsSystem)
            return QStringLiteral("Set XDG_CONFIG_HOME to a separate user configuration directory.");
        const auto directory = openAutostart(config.user, true);
        if (!directory.fd)
            return directory.error;
        if (::flock(directory.fd.get(), LOCK_EX | LOCK_NB) != 0)
            return QStringLiteral("Cannot lock the autostart directory. Close other settings editors and try again.");
        const Entry user = readEntry(directory.fd.get(), DesktopId, location(config.user));
        const Change change = planChange(config, user, enabled);
        if (!change.needed)
            return change.error;
        return applyChange(directory.fd.get(), location(config.user), user, change);
    };

    QString error = request();
    const Entry actual = effectiveEntry(paths());
    if (error.isEmpty()) {
        error = actual.issue;
        if (error.isEmpty() && actual.state != (enabled ? Enabled : Disabled))
            error = QStringLiteral("The autostart configuration changed during the request. Reopen Settings and try again.");
    }
    publish(actual.state, error);
}
