#include "AutostartController.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
constexpr auto Id = "io.github.jpetovello.SidebarDiagnostics.desktop";
constexpr auto ExternalReplacement = "external-replacement";
enum class FilesystemRace { None, MakeStagingGroupWritable, ReplaceBeforeCapture, CreateBeforePublish };
thread_local FilesystemRace filesystemRace = FilesystemRace::None;
thread_local const struct stat *foreignDirectory = nullptr;

const QByteArray Compatible =
    "[Desktop Entry]\n"
    "Type=Application\n"
    "Name=Sidebar Diagnostics for KDE Plasma\n"
    "GenericName=Hardware Monitor\n"
    "Comment=KDE Plasma system-monitoring sidebar\n"
    "Exec=sidebar-diagnostics-kde --layer-shell\n"
    "Icon=io.github.jpetovello.SidebarDiagnostics\n"
    "Terminal=false\n"
    "StartupNotify=true\n"
    "Categories=System;Monitor;\n";

QString entry(const QString &base)
{
    return base + QStringLiteral("/autostart/") + QLatin1String(Id);
}

bool writeFixture(const QString &path, const QByteArray &data)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

QByteArray readFixture(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray packagedFixture()
{
    return readFixture(QStringLiteral(":/sidebar/packaging/") + QLatin1String(Id));
}

bool writeUserLauncher(const QString &base, const QByteArray &data)
{
    const QString path = entry(base);
    return writeFixture(path, data)
        && ::chmod(QFile::encodeName(base).constData(), 0700) == 0
        && ::chmod(QFile::encodeName(QFileInfo(path).absolutePath()).constData(), 0700) == 0
        && ::chmod(QFile::encodeName(path).constData(), 0600) == 0;
}
} // namespace

// Interpose only in this test executable to inject changes at the syscall
// boundaries. Ordinary calls still use the real Linux filesystem operations.
extern "C" int fstat(int fd, struct stat *info) noexcept
{
    const int result = ::fstatat(fd, "", info, AT_EMPTY_PATH);
    if (result == 0 && foreignDirectory && info->st_dev == foreignDirectory->st_dev
        && info->st_ino == foreignDirectory->st_ino) {
        info->st_uid = ::geteuid() == 0 ? 1 : 0;
    }
    return result;
}

extern "C" int mkdirat(int fd, const char *name, mode_t mode) noexcept
{
    const int result = static_cast<int>(::syscall(SYS_mkdirat, fd, name, mode));
    if (result == 0 && filesystemRace == FilesystemRace::MakeStagingGroupWritable
        && std::strncmp(name, ".sidebar-autostart-", sizeof(".sidebar-autostart-") - 1) == 0) {
        return ::fchmodat(fd, name, 0770, 0);
    }
    return result;
}

extern "C" int renameat2(int from, const char *oldName, int to, const char *newName, unsigned int flags) noexcept
{
    if (filesystemRace == FilesystemRace::ReplaceBeforeCapture && std::strcmp(oldName, Id) == 0) {
        if (::renameat(from, ExternalReplacement, from, Id) != 0)
            return -1;
    }
    if (filesystemRace == FilesystemRace::CreateBeforePublish && std::strcmp(newName, Id) == 0) {
        if (::renameat(to, ExternalReplacement, to, Id) != 0)
            return -1;
    }
    return static_cast<int>(::syscall(SYS_renameat2, from, oldName, to, newName, flags));
}

class AutostartControllerTest final : public QObject {
    Q_OBJECT

private slots:
    void init();
    void freshAndRepeatedChanges();
    void configurationDirectoryModes_data();
    void configurationDirectoryModes();
    void compatibleKdeLauncher();
    void protectedKdeLauncher();
    void systemLauncherWithManagedMetadata();
    void conditions_data();
    void conditions();
    void precedenceAndSystemMask();
    void managedReplacement();
    void customizedAndConflictingEntries();
    void unsafeTypes();
    void filesystemFailure();
    void incorrectDirectoryOwner_data();
    void incorrectDirectoryOwner();
    void unsafeStagingDirectory();
    void concurrentLauncherReplacement_data();
    void concurrentLauncherReplacement();
    void externalChanges();
    void settingsNavigation();

private:
    QTemporaryDir temporary;
    QString user;
    QString system;
    QString fallback;
};

void AutostartControllerTest::init()
{
    QVERIFY(temporary.isValid());
    QTemporaryDir caseDirectory(temporary.filePath(QStringLiteral("case-XXXXXX")));
    QVERIFY(caseDirectory.isValid());
    caseDirectory.setAutoRemove(false); // Parent QTemporaryDir owns the fixtures.
    user = caseDirectory.filePath(QStringLiteral("user"));
    system = caseDirectory.filePath(QStringLiteral("system"));
    fallback = caseDirectory.filePath(QStringLiteral("fallback"));
    qputenv("HOME", QFile::encodeName(caseDirectory.path()));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(user));
    qputenv("XDG_CONFIG_DIRS", QFile::encodeName(system + QLatin1Char(':') + fallback));
    qputenv("PATH", QFile::encodeName(caseDirectory.filePath(QStringLiteral("bin"))));
}

void AutostartControllerTest::freshAndRepeatedChanges()
{
    AutostartController controller;
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());
    controller.setEnabled(false);
    QVERIFY(!QFileInfo::exists(entry(user)));

    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    const auto installed = readFixture(entry(user));
    QVERIFY(installed.contains("\nExec=sidebar-diagnostics-kde --layer-shell\n"));
    QVERIFY(!installed.contains("reserve-space"));
    const QString unrelated = QFileInfo(entry(user)).dir().filePath(QStringLiteral("unrelated.desktop"));
    QVERIFY(writeFixture(unrelated, "my other launcher"));
    struct stat before {};
    QCOMPARE(::stat(QFile::encodeName(entry(user)).constData(), &before), 0);
    controller.setEnabled(true);
    struct stat after {};
    QCOMPARE(::stat(QFile::encodeName(entry(user)).constData(), &after), 0);
    QCOMPARE(after.st_ino, before.st_ino);
    QCOMPARE(readFixture(entry(user)), installed);

    AutostartController reconstructed;
    reconstructed.refresh();
    QCOMPARE(reconstructed.state(), AutostartController::Enabled);
    reconstructed.setEnabled(false);
    QCOMPARE(reconstructed.state(), AutostartController::Disabled);
    QVERIFY(reconstructed.error().isEmpty());
    reconstructed.setEnabled(false);
    QVERIFY(reconstructed.error().isEmpty());
    QVERIFY(!QFileInfo::exists(entry(user)));
    QCOMPARE(readFixture(unrelated), QByteArray("my other launcher"));
    QCOMPARE(QFileInfo(entry(user)).dir().entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
             QStringList{QStringLiteral("unrelated.desktop")});
}

void AutostartControllerTest::configurationDirectoryModes_data()
{
    QTest::addColumn<int>("configMode");
    QTest::addColumn<int>("autostartMode");
    QTest::newRow("kubuntu-vm") << 0775 << 0775;
    QTest::newRow("subaruwrx") << 0700 << 0775;
    QTest::newRow("strict-private") << 0700 << 0700;
    QTest::newRow("standard") << 0755 << 0755;
    QTest::newRow("group-writable") << 0770 << 0770;
}

void AutostartControllerTest::configurationDirectoryModes()
{
    QFETCH(int, configMode);
    QFETCH(int, autostartMode);
    const QString home = QFile::decodeName(qgetenv("HOME"));
    user = home + QStringLiteral("/.config");
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(user));
    const QString launcher = entry(user);
    const QString autostart = QFileInfo(launcher).absolutePath();
    QVERIFY(QDir().mkpath(autostart));
    QCOMPARE(::chmod(QFile::encodeName(home).constData(), 0750), 0);
    QCOMPARE(::chmod(QFile::encodeName(user).constData(), configMode), 0);
    QCOMPARE(::chmod(QFile::encodeName(autostart).constData(), autostartMode), 0);

    AutostartController controller;
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    struct stat info {};
    QCOMPARE(::stat(QFile::encodeName(launcher).constData(), &info), 0);
    QCOMPARE(info.st_mode & 0777, mode_t(0600));

    AutostartController reopened;
    reopened.refresh();
    QCOMPARE(reopened.state(), AutostartController::Enabled);
    QVERIFY(reopened.error().isEmpty());
    reopened.setEnabled(false);
    QCOMPARE(reopened.state(), AutostartController::Disabled);
    QVERIFY(reopened.error().isEmpty());
    QVERIFY(!QFileInfo::exists(launcher));
    QCOMPARE(::stat(QFile::encodeName(user).constData(), &info), 0);
    QCOMPARE(info.st_mode & 0777, mode_t(configMode));
    QCOMPARE(::stat(QFile::encodeName(autostart).constData(), &info), 0);
    QCOMPARE(info.st_mode & 0777, mode_t(autostartMode));
}

void AutostartControllerTest::compatibleKdeLauncher()
{
    const auto packaged = packagedFixture();
    QVERIFY(!packaged.isEmpty());
    QVERIFY(writeUserLauncher(user, packaged));
    AutostartController controller;
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    controller.setEnabled(true);
    QVERIFY(controller.error().isEmpty());
    QCOMPARE(readFixture(entry(user)), packaged);
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(!QFileInfo::exists(entry(user)));

    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(readFixture(entry(user)).contains("\nExec=sidebar-diagnostics-kde --layer-shell\n"));
}

void AutostartControllerTest::protectedKdeLauncher()
{
    const auto packaged = packagedFixture();
    QVERIFY(!packaged.isEmpty());
    AutostartController controller;
    const auto verifyPreserved = [&](const QByteArray &contents) {
        controller.setEnabled(false);
        QCOMPARE(controller.state(), AutostartController::Enabled);
        QVERIFY(controller.error().contains(entry(user)));
        QCOMPARE(readFixture(entry(user)), contents);
    };

    auto renamed = packaged;
    renamed.replace("Name=Sidebar Diagnostics for KDE Plasma", "Name=My Sidebar");
    QVERIFY(renamed != packaged);
    QVERIFY(writeUserLauncher(user, renamed));
    verifyPreserved(renamed);

    const auto markerOnly = packaged + "X-SidebarDiagnostics-Managed=true\n";
    QVERIFY(writeUserLauncher(user, markerOnly));
    verifyPreserved(markerOnly);

    const auto path = QFile::encodeName(entry(user));
    QVERIFY(writeUserLauncher(user, packaged));
    QCOMPARE(::chmod(path.constData(), 0660), 0);
    verifyPreserved(packaged);

    QCOMPARE(::chmod(path.constData(), 0600), 0);
    const QString alias = user + QStringLiteral("/launcher-hardlink");
    QCOMPARE(::link(path.constData(), QFile::encodeName(alias).constData()), 0);
    verifyPreserved(packaged);
    QCOMPARE(readFixture(alias), packaged);
}

void AutostartControllerTest::systemLauncherWithManagedMetadata()
{
    AutostartController controller;
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    const auto generated = readFixture(entry(user));
    QVERIFY(generated.contains("\nX-SidebarDiagnostics-Managed=true\n"));
    QVERIFY(QFile::remove(entry(user)));
    QVERIFY(writeFixture(entry(system), generated));

    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(readFixture(entry(user)).contains("\nHidden=true\n"));
    QCOMPARE(readFixture(entry(system)), generated);

    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(!QFileInfo::exists(entry(user)));
    QCOMPARE(readFixture(entry(system)), generated);
}

void AutostartControllerTest::conditions_data()
{
    QTest::addColumn<QByteArray>("contents");
    QTest::addColumn<int>("expected");
    QTest::newRow("hidden") << QByteArray("[Desktop Entry]\nHidden=true\n") << int(AutostartController::Disabled);
    QTest::newRow("hidden-with-command") << Compatible + "Hidden=true\n" << int(AutostartController::Disabled);
    QTest::newRow("only-other-desktop") << Compatible + "OnlyShowIn=GNOME;\n" << int(AutostartController::Disabled);
    QTest::newRow("only-kde") << Compatible + "OnlyShowIn=GNOME;KDE;\n" << int(AutostartController::Enabled);
    QTest::newRow("escaped-list-delimiter") << Compatible + "OnlyShowIn = GNOME\\;KDE;\n"
                                           << int(AutostartController::Disabled);
    QTest::newRow("not-kde") << Compatible + "NotShowIn=KDE;\n" << int(AutostartController::Disabled);
    QTest::newRow("not-gnome") << Compatible + "NotShowIn=GNOME;\n" << int(AutostartController::Enabled);
    QTest::newRow("no-display") << Compatible + "NoDisplay=true\n" << int(AutostartController::Enabled);
    QTest::newRow("try-exec-absent") << Compatible + "TryExec=missing-sidebar-test\n" << int(AutostartController::Disabled);
    QTest::newRow("try-exec-present") << Compatible + "TryExec=sidebar-fixture\n" << int(AutostartController::Enabled);
    QTest::newRow("kde-conditional") << Compatible + "X-KDE-autostart-condition=test:General:Run:false\n"
                                    << int(AutostartController::Unknown);
    QTest::newRow("systemd-skip") << Compatible + "X-systemd-skip=true\n" << int(AutostartController::Unknown);
    QTest::newRow("dbus") << Compatible + "DBusActivatable=true\n" << int(AutostartController::Unknown);
    QTest::newRow("duplicate") << Compatible + "Exec=other\n" << int(AutostartController::Unknown);
    QTest::newRow("malformed-boolean") << Compatible + "Hidden=maybe\n" << int(AutostartController::Unknown);
    QTest::newRow("malformed-encoding") << Compatible + "Comment[es]=\xff\n" << int(AutostartController::Unknown);
    QTest::newRow("missing-group") << QByteArray("Hidden=true\n") << int(AutostartController::Unknown);
    QTest::newRow("missing-command") << QByteArray("[Desktop Entry]\nType=Application\nName=Sidebar\n")
                                    << int(AutostartController::Unknown);
}

void AutostartControllerTest::conditions()
{
    QFETCH(QByteArray, contents);
    QFETCH(int, expected);
    const QString executable = QFile::decodeName(qgetenv("PATH")) + QStringLiteral("/sidebar-fixture");
    QVERIFY(writeFixture(executable, "fixture contents"));
    QVERIFY(QFile::setPermissions(executable, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QVERIFY(writeFixture(entry(user), contents));
    QVERIFY(writeFixture(entry(system), Compatible));
    AutostartController controller;
    controller.refresh();
    QCOMPARE(int(controller.state()), expected);
    if (controller.state() != AutostartController::Enabled) {
        controller.setEnabled(true);
        QCOMPARE(int(controller.state()), expected);
        QVERIFY(!controller.error().isEmpty());
    }
    QCOMPARE(readFixture(entry(user)), contents);
}

void AutostartControllerTest::precedenceAndSystemMask()
{
    QVERIFY(writeFixture(entry(fallback), Compatible));
    const QByteArray hidden = "[Desktop Entry]\nHidden=true\n";
    QVERIFY(writeFixture(entry(system), hidden));
    AutostartController controller;
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());

    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    QCOMPARE(readFixture(entry(system)), hidden);
    controller.setEnabled(false);
    QVERIFY(!QFileInfo::exists(entry(user)));

    QVERIFY(QFile::remove(entry(system)));
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Enabled);
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    const auto mask = readFixture(entry(user));
    QVERIFY(mask.contains("\nHidden=true\n"));
    QCOMPARE(readFixture(entry(fallback)), Compatible);
    controller.setEnabled(false);
    QCOMPARE(readFixture(entry(user)), mask);
    QVERIFY(controller.error().isEmpty());
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(!QFileInfo::exists(entry(user)));
    QCOMPARE(readFixture(entry(fallback)), Compatible);
}

void AutostartControllerTest::managedReplacement()
{
    AutostartController controller;
    controller.setEnabled(true);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(writeFixture(entry(system), Compatible));
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(readFixture(entry(user)).contains("\nHidden=true\n"));

    QVERIFY(QFile::remove(entry(system)));
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    QVERIFY(readFixture(entry(user)).contains("\nExec=sidebar-diagnostics-kde --layer-shell\n"));
}

void AutostartControllerTest::customizedAndConflictingEntries()
{
    AutostartController controller;
    controller.setEnabled(true);
    const auto customized = readFixture(entry(user)) + "Path=/custom/workdir\n";
    QVERIFY(writeFixture(entry(user), customized));
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(!controller.error().isEmpty());
    QCOMPARE(readFixture(entry(user)), customized);

    QVERIFY(QFile::remove(entry(user)));
    const auto customizedSystem = Compatible + "Path=/custom/workdir\n";
    QVERIFY(writeFixture(entry(system), customizedSystem));
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().contains(entry(system)));
    QVERIFY(!QFileInfo::exists(entry(user)));
    QCOMPARE(readFixture(entry(system)), customizedSystem);

    QByteArray unrelated = Compatible;
    unrelated.replace("sidebar-diagnostics-kde --layer-shell", "some-other-program");
    QVERIFY(writeFixture(entry(system), unrelated));
    for (bool enable : {false, true}) {
        controller.setEnabled(enable);
        QCOMPARE(controller.state(), AutostartController::Unknown);
        QVERIFY(controller.error().contains(entry(system)));
        QVERIFY(!QFileInfo::exists(entry(user)));
        QCOMPARE(readFixture(entry(system)), unrelated);
    }
}

void AutostartControllerTest::unsafeTypes()
{
    const QString target = user + QStringLiteral("/elsewhere");
    QVERIFY(writeFixture(target, Compatible));
    const auto path = QFile::encodeName(entry(user));
    QVERIFY(QDir().mkpath(QFileInfo(entry(user)).absolutePath()));
    QCOMPARE(::chmod(QFile::encodeName(user).constData(), 0700), 0);
    QCOMPARE(::chmod(QFile::encodeName(QFileInfo(entry(user)).absolutePath()).constData(), 0700), 0);
    QVERIFY(QFile::link(target, entry(user)));
    AutostartController controller;
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Unknown);
    QVERIFY(!controller.error().isEmpty());
    QVERIFY(QFileInfo(entry(user)).isSymLink());
    QCOMPARE(readFixture(target), Compatible);
    QVERIFY(QFile::remove(entry(user)));

    QCOMPARE(::mkfifo(path.constData(), 0600), 0);
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Unknown);
    QVERIFY(!controller.error().isEmpty());
    struct stat info {};
    QCOMPARE(::lstat(path.constData(), &info), 0);
    QVERIFY(S_ISFIFO(info.st_mode));
    QVERIFY(QFile::remove(entry(user)));

    QVERIFY(QDir().mkdir(entry(user)));
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Unknown);
    QVERIFY(QFileInfo(entry(user)).isDir());
    QVERIFY(QDir().rmdir(entry(user)));

    controller.setEnabled(true);
    const auto alias = QFile::encodeName(target + QStringLiteral(".hardlink"));
    QCOMPARE(::link(path.constData(), alias.constData()), 0);
    controller.setEnabled(false);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(!controller.error().isEmpty());
    QCOMPARE(readFixture(entry(user)), readFixture(QFile::decodeName(alias)));

    qputenv("XDG_CONFIG_HOME", QFile::encodeName(user + QStringLiteral("/alias")));
    QVERIFY(QFile::link(user, user + QStringLiteral("/alias")));
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Unknown);
    QVERIFY(!controller.error().isEmpty());
}

void AutostartControllerTest::filesystemFailure()
{
    AutostartController controller;
    const QString directory = QFileInfo(entry(user)).absolutePath();
    QVERIFY(QDir().mkpath(directory));
    QCOMPARE(::chmod(QFile::encodeName(user).constData(), 0700), 0);
    const auto nativeDir = QFile::encodeName(directory);
    QCOMPARE(::chmod(nativeDir.constData(), 0777), 0);
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().contains(directory));
    QVERIFY(!QFileInfo::exists(entry(user)));

    QCOMPARE(::chmod(nativeDir.constData(), 0700), 0);
    QCOMPARE(::chmod(QFile::encodeName(user).constData(), 0777), 0);
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().contains(user + QLatin1Char(' ')));
    QVERIFY(controller.error().contains(QStringLiteral("world-writable")));
    QVERIFY(!QFileInfo::exists(entry(user)));

    QCOMPARE(::chmod(QFile::encodeName(user).constData(), 0700), 0);
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().isEmpty());
    const int fd = ::open(nativeDir.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    QVERIFY(fd >= 0);
    const int locked = ::flock(fd, LOCK_EX | LOCK_NB);
    if (locked == 0)
        controller.setEnabled(false);
    ::close(fd);
    QCOMPARE(locked, 0);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().contains(QStringLiteral("lock")));
    QVERIFY(QFileInfo::exists(entry(user)));

    qputenv("XDG_CONFIG_HOME", QFile::encodeName(system));
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().contains(QStringLiteral("separate")));
    QVERIFY(!QFileInfo::exists(entry(system)));
}

void AutostartControllerTest::incorrectDirectoryOwner_data()
{
    QTest::addColumn<bool>("configHasDifferentOwner");
    QTest::newRow("config") << true;
    QTest::newRow("autostart") << false;
}

void AutostartControllerTest::incorrectDirectoryOwner()
{
    QFETCH(bool, configHasDifferentOwner);
    const QString autostart = QFileInfo(entry(user)).absolutePath();
    QVERIFY(QDir().mkpath(autostart));
    const QString foreignPath = configHasDifferentOwner ? user : autostart;
    struct stat directory {};
    QCOMPARE(::stat(QFile::encodeName(foreignPath).constData(), &directory), 0);

    const QScopedValueRollback<const struct stat *> owner(foreignDirectory, &directory);
    AutostartController controller;
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QCOMPARE(controller.error(),
             QStringLiteral("The autostart configuration directory %1 must be owned by the current user.").arg(foreignPath));
    QVERIFY(!QFileInfo::exists(entry(user)));
}

void AutostartControllerTest::unsafeStagingDirectory()
{
    const QDir autostart(QFileInfo(entry(user)).absolutePath());
    QVERIFY(QDir().mkpath(autostart.absolutePath()));
    QCOMPARE(::chmod(QFile::encodeName(autostart.absolutePath()).constData(), 0770), 0);

    AutostartController controller;
    const QScopedValueRollback race(filesystemRace, FilesystemRace::MakeStagingGroupWritable);
    controller.setEnabled(true);
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().contains(QStringLiteral("Cannot safely open the temporary directory")));
    QVERIFY(!QFileInfo::exists(entry(user)));
    const auto stages = autostart.entryList({QStringLiteral(".sidebar-autostart-*")}, QDir::Dirs | QDir::Hidden);
    QCOMPARE(stages.size(), 1);
    const QDir staging(autostart.filePath(stages.first()));
    QCOMPARE(staging.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 0);
}

void AutostartControllerTest::concurrentLauncherReplacement_data()
{
    QTest::addColumn<bool>("replaceExisting");
    QTest::newRow("before-capture") << true;
    QTest::newRow("before-publish") << false;
}

void AutostartControllerTest::concurrentLauncherReplacement()
{
    QFETCH(bool, replaceExisting);
    const QString launcher = entry(user);
    const QDir autostart = QFileInfo(launcher).dir();
    AutostartController controller;
    if (replaceExisting) {
        controller.setEnabled(true);
        QCOMPARE(controller.state(), AutostartController::Enabled);
        QVERIFY(controller.error().isEmpty());
    }
    // An exact copy at a different inode must also survive capture and rollback.
    const QByteArray external = replaceExisting ? readFixture(launcher) : Compatible + "Path=/custom/workdir\n";
    const QString replacement = autostart.filePath(QLatin1String(ExternalReplacement));
    QVERIFY(!external.isEmpty());
    QVERIFY(writeFixture(replacement, external));
    struct stat replacementInfo {};
    QCOMPARE(::stat(QFile::encodeName(replacement).constData(), &replacementInfo), 0);
    QCOMPARE(::chmod(QFile::encodeName(autostart.absolutePath()).constData(), 0770), 0);

    const QScopedValueRollback race(filesystemRace, replaceExisting
        ? FilesystemRace::ReplaceBeforeCapture : FilesystemRace::CreateBeforePublish);
    controller.setEnabled(!replaceExisting);
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(controller.error().contains(launcher));
    if (replaceExisting)
        QVERIFY(controller.error().contains(QStringLiteral("changed during the request")));
    QCOMPARE(readFixture(launcher), external);
    struct stat finalInfo {};
    QCOMPARE(::stat(QFile::encodeName(launcher).constData(), &finalInfo), 0);
    QCOMPARE(finalInfo.st_ino, replacementInfo.st_ino);
    QCOMPARE(autostart.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
             QStringList{QLatin1String(Id)});
}

void AutostartControllerTest::externalChanges()
{
    AutostartController controller;
    QSignalSpy changes(&controller, &AutostartController::changed);
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(writeFixture(entry(user), Compatible));
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Enabled);
    QVERIFY(writeFixture(entry(user), "invalid"));
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Unknown);
    QVERIFY(!controller.error().isEmpty());
    QVERIFY(QFile::remove(entry(user)));
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Disabled);
    QVERIFY(controller.error().isEmpty());
    QCOMPARE(changes.count(), 4);

    qputenv("XDG_CONFIG_HOME", "relative-path");
    const QString defaultHome = QDir::home().filePath(QStringLiteral(".config"));
    QVERIFY(writeFixture(entry(defaultHome), Compatible));
    controller.refresh();
    QCOMPARE(controller.state(), AutostartController::Enabled);
}

void AutostartControllerTest::settingsNavigation()
{
    // Source-level coverage for the existing TabBar/StackLayout pairing.
    const auto qml = QString::fromUtf8(readFixture(QStringLiteral(":/autostart-test/MonitorSettingsWindow.qml")));
    QVERIFY(!qml.isEmpty());
    QStringList tabs;
    const QRegularExpression tab(QStringLiteral("ReadableTabButton\\s*\\{\\s*text:\\s*\"([^\"]+)\""));
    for (const auto &match : tab.globalMatch(qml))
        tabs.append(match.captured(1));
    QCOMPARE(tabs, (QStringList{"About", "CPU", "RAM", "GPU", "Drives", "Network", "Graphs", "Docking", "Appearance"}));

    QStringList pages;
    const QRegularExpression page(QStringLiteral(R"(ScrollView\s*\{\s*id:\s*(\w+Scroll))"));
    for (const auto &match : page.globalMatch(qml))
        pages.append(match.captured(1));
    QCOMPARE(pages, (QStringList{"aboutScroll", "cpuScroll", "ramScroll", "gpuScroll", "diskScroll",
                                 "networkScroll", "graphsScroll", "dockingScroll", "appearanceScroll"}));
    QVERIFY(qml.contains(QStringLiteral("currentIndex: settingsTabs.currentIndex")));
    const qsizetype firstPage = qml.indexOf(QStringLiteral("id: aboutScroll"));
    const QString about = qml.mid(firstPage, qml.indexOf(QStringLiteral("id: cpuScroll")) - firstPage);
    QVERIFY(about.indexOf(QStringLiteral("Start automatically at login"))
            > about.indexOf(QStringLiteral("PRIVACY AND CONFIGURATION")));
    QVERIFY(about.contains(QStringLiteral("Automatically launch Sidebar Diagnostics when you sign in to KDE Plasma.")));
    QVERIFY(about.contains(QStringLiteral("Check for Updates")));
    QVERIFY(about.contains(QStringLiteral("GitHub Releases")));
    QVERIFY(about.contains(QStringLiteral("ArcadeRenegade")));
    QVERIFY(qml.contains(QStringLiteral("if (visible) {\n            autostart.refresh()")));
}

QTEST_GUILESS_MAIN(AutostartControllerTest)
#include "AutostartControllerTest.moc"
