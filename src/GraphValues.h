#pragma once

#include <QVariantList>
#include <QString>
#include <QRegularExpression>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

// Pure, bounded graph helpers. No disk writes or external dependencies.
namespace GraphValues {
inline QString normalizeColor(const QString &value)
{
    const QString color = value.trimmed();
    static const QRegularExpression pattern(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    return pattern.match(color).hasMatch() ? color.toUpper() : QString{};
}

inline bool validGroup(const QString &id)
{
    return id == QLatin1String("cpu") || id == QLatin1String("ram")
        || id == QLatin1String("gpu") || id == QLatin1String("disk")
        || id == QLatin1String("network");
}

inline bool validHistory(int seconds)
{
    return seconds == 15 || seconds == 30 || seconds == 60
        || seconds == 300 || seconds == 900;
}

inline double clampWidth(double width)
{
    if (!std::isfinite(width)) return 1.5;
    return std::clamp(std::round(width * 2.0) / 2.0, 1.0, 5.0);
}

// Keep the full 15-minute history in memory, but only send bounded points to QML.
// Windows are delimited by monotonic timestamps, not an assumed sampling rate.
inline QVariantList windowed(const QVariantList &values, const QVariantList &times,
                             int seconds, int maximumPoints = 240)
{
    if (values.size() != times.size() || values.isEmpty() || !validHistory(seconds)
        || maximumPoints < 2) return {};
    const qint64 latest = times.constLast().toLongLong();
    const qint64 cutoff = latest - qint64(seconds) * 1000;
    int first = values.size() - 1;
    // A pause longer than 2.5 expected one-second ticks ends the previous
    // trace. Do this before downsampling, so decimation never invents a gap.
    constexpr qint64 maxGapMs = 2500;
    while (first > 0) {
        const qint64 previous = times.at(first - 1).toLongLong();
        const qint64 current = times.at(first).toLongLong();
        if (previous < cutoff || current <= previous || current - previous > maxGapMs) break;
        --first;
    }
    const int count = values.size() - first;
    QVariantList result;
    const int outputCount = std::min(count, maximumPoints);
    result.reserve(outputCount);
    for (int i = 0; i < outputCount; ++i) {
        const int position = outputCount == 1 ? 0
            : static_cast<int>((qint64(i) * (count - 1)) / (outputCount - 1));
        result.append(values.at(first + position));
    }
    return result;
}
} // namespace GraphValues
