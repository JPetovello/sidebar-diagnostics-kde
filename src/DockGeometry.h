#pragma once

#include <QtGlobal>
#include <QMargins>

namespace DockGeometry {
constexpr int minimumWidth = 220;
constexpr int maximumWidth = 600;
constexpr int maximumBottomPanelClearance = 160;
constexpr int defaultBottomPanelClearance = 56;
// The controller supplies the current index of the previously selected live
// output, or -1 when it has disappeared. The saved index is startup-only.
inline int screenIndexForUpdate(int count, int trackedIndex, int primaryIndex,
                                int savedIndex, bool initial)
{
    if (count <= 0) return -1;
    const auto valid = [count](int i) { return i >= 0 && i < count; };
    if (initial && valid(savedIndex)) return savedIndex;
    if (!initial && valid(trackedIndex)) return trackedIndex;
    return valid(primaryIndex) ? primaryIndex : 0;
}
inline int clampWidth(int proposed) { return qBound(minimumWidth, proposed, maximumWidth); }
inline int exclusiveZone(bool enabled, int proposed) { return enabled ? clampWidth(proposed) : 0; }
inline int clampBottomPanelClearance(int pixels) { return qBound(0, pixels, maximumBottomPanelClearance); }
inline QMargins bottomPanelMargins(int pixels)
{
    // Qt ordering is left, top, right, bottom. Never apply clearance to the side edge.
    return QMargins(0, 0, 0, clampBottomPanelClearance(pixels));
}
}
