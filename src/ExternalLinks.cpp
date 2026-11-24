#include "ExternalLinks.h"

#include <QDesktopServices>
#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUrl>

ExternalLinks::ExternalLinks(QObject *parent) : QObject(parent) {}

bool ExternalLinks::openOriginalProject()
{
    return launch(QStringLiteral("https://github.com/ArcadeRenegade/SidebarDiagnostics"));
}

bool ExternalLinks::openReleases()
{
    return launch(QStringLiteral("https://github.com/JPetovello/sidebar-diagnostics-kde/releases"));
}

bool ExternalLinks::launch(const QString &url)
{
    // The guarded development runner isolates XDG directories. Restore normal
    // browser associations in the detached child only; installed applications
    // do not use this override or depend on a WReX-specific source path.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (environment.value(QStringLiteral("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME")) == QLatin1String("1")) {
        environment.insert(QStringLiteral("XDG_CONFIG_HOME"),
                           QDir::homePath() + QStringLiteral("/.config"));
        environment.insert(QStringLiteral("XDG_DATA_HOME"),
                           QDir::homePath() + QStringLiteral("/.local/share"));
        environment.remove(QStringLiteral("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME"));
    }

    // Prefer desktop's existing xdg-open handler (normally Firefox on WReX).
    QProcess opener;
    opener.setProgram(QStringLiteral("xdg-open"));
    opener.setArguments({url});
    opener.setProcessEnvironment(environment);
    if (opener.startDetached())
        return true;

    // Fallback: let Qt ask the desktop for the default web browser.
    return QDesktopServices::openUrl(QUrl(url));
}
