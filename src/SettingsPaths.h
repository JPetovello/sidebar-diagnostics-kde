#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QString>
#include <QtGlobal>

// A packaged application must never infer settings paths from the binary's
// installation directory. The guarded WReX development launcher explicitly
// opts into its existing XDG_CONFIG_HOME (.runtime/config) to preserve all
// previously saved local development preferences.
namespace SettingsPaths {
inline QString directory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (qEnvironmentVariable("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME") == QLatin1String("1"))
        return base;
    return QDir(base).filePath(QStringLiteral("sidebar-diagnostics-kde"));
}

inline QString filePath(const QString &name)
{
    const QString root = directory();
    QDir().mkpath(root); // QSettings reports write errors if creation fails.
    return QDir(root).filePath(name);
}
} // namespace SettingsPaths
