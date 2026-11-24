#pragma once

#include <QObject>

// Opens only the two documented project links. No automatic network activity.
class ExternalLinks final : public QObject
{
    Q_OBJECT
public:
    explicit ExternalLinks(QObject *parent = nullptr);
    Q_INVOKABLE bool openOriginalProject();
    Q_INVOKABLE bool openReleases();

private:
    static bool launch(const QString &url);
};
