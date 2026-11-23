#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QString>
#include <QtGlobal>

namespace TypographyValues {
inline int clampFontPixelSize(int size) { return qBound(8, size, 26); }
inline bool validAlignment(const QString &alignment)
{
    return alignment == QStringLiteral("left") || alignment == QStringLiteral("right");
}
inline bool validOpaqueRgb(const QString &color)
{
    static const QRegularExpression sixDigitHex(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    return sixDigitHex.match(color).hasMatch();
}
inline QString normalizeRgb(const QString &color)
{
    if (!validOpaqueRgb(color)) return {};
    return QColor(color).name(QColor::HexRgb);
}
}
