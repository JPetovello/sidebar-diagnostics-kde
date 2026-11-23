#include "DockGeometry.h"
#include <QtTest>

class DockGeometryTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void widthIsBounded()
    {
        QCOMPARE(DockGeometry::clampWidth(0), 220);
        QCOMPARE(DockGeometry::clampWidth(340), 340);
        QCOMPARE(DockGeometry::clampWidth(1500), 600);
    }
    void panelClearanceIsBounded()
    {
        QCOMPARE(DockGeometry::clampBottomPanelClearance(-10), 0);
        QCOMPARE(DockGeometry::clampBottomPanelClearance(0), 0);
        QCOMPARE(DockGeometry::clampBottomPanelClearance(56), 56);
        QCOMPARE(DockGeometry::clampBottomPanelClearance(160), 160);
        QCOMPARE(DockGeometry::clampBottomPanelClearance(2000), 160);
        QCOMPARE(DockGeometry::defaultBottomPanelClearance, 56);
    }
    void bottomClearanceAffectsBottomOnly()
    {
        const QMargins defaultMargins = DockGeometry::bottomPanelMargins(56);
        QCOMPARE(defaultMargins.left(), 0);
        QCOMPARE(defaultMargins.top(), 0);
        QCOMPARE(defaultMargins.right(), 0);
        QCOMPARE(defaultMargins.bottom(), 56);
        QCOMPARE(DockGeometry::bottomPanelMargins(-1).bottom(), 0);
        QCOMPARE(DockGeometry::bottomPanelMargins(1000).bottom(), 160);
    }
    void reserveTracksActualWidth()
    {
        QCOMPARE(DockGeometry::exclusiveZone(false, 340), 0);
        QCOMPARE(DockGeometry::exclusiveZone(true, 340), 340);
        QCOMPARE(DockGeometry::exclusiveZone(true, 2000), 600);
    }
};
QTEST_APPLESS_MAIN(DockGeometryTest)
#include "DockGeometryTest.moc"
