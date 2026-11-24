#pragma once

#include <QString>
#include <QtGlobal>
#include <cmath>
#include <algorithm>

// Sensor rate calculations remain KiB/s internally; UI rates are decimal MB/s.
// Convert once, only when formatting a reading for display.
namespace RateUnits {
inline QString formatKiBPerSecond(double kibPerSecond)
{
    if (!std::isfinite(kibPerSecond) || kibPerSecond < 0) return QStringLiteral("Unavailable");
    const double bytesPerSecond = kibPerSecond * 1024.0;
    if (bytesPerSecond >= 100000.0)
        return QStringLiteral("%1 MB/s").arg(bytesPerSecond / 1000000.0, 0, 'f', 2);
    if (bytesPerSecond >= 1000.0)
        return QStringLiteral("%1 KB/s").arg(bytesPerSecond / 1000.0, 0, 'f', 1);
    return QStringLiteral("%1 B/s").arg(bytesPerSecond, 0, 'f', 0);
}
// Shared zero-based scale for the two network activity bars on one adapter.
// Values are internal KiB/s, and the scale expands in powers of two as
// throughput increases. A 16 KiB/s floor keeps small background transfers
// visible rather than calibrating bars against the link's maximum speed.
inline double activityScaleKiBPerSecond(double recentPeakKiBPerSecond)
{
    double scale = 16.0;
    if (!std::isfinite(recentPeakKiBPerSecond) || recentPeakKiBPerSecond <= 0)
        return scale;
    // Avoid overflow on corrupt source data.
    const double target = std::min(recentPeakKiBPerSecond * 1.2, 1.0e15);
    while (scale < target) scale *= 2.0;
    return scale;
}

inline double toMBPerSecond(double kibPerSecond)
{
    return kibPerSecond * 1024.0 / 1000000.0;
}
} // namespace RateUnits
