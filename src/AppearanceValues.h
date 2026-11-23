#pragma once

#include <QString>
#include <QtGlobal>

namespace AppearanceValues {
inline int clampOpacity(int percent) { return qBound(0, percent, 100); }
inline int clampIconSize(int px) { return qBound(12, px, 36); }
inline bool isModeValid(const QString &value)
{
    return value == QStringLiteral("solid") ||
           value == QStringLiteral("translucent") ||
           value == QStringLiteral("floating");
}
}
