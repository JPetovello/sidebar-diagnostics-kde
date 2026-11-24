#pragma once
#include <QString>
#include <QByteArray>
namespace GpuNaming {
struct PciNames { QString device; QString subsystem; };
// Parse the distribution's PCI ID database, without spawning lspci.
PciNames pciNames(const QByteArray &database, const QString &vendorId,
                  const QString &deviceId, const QString &subVendorId,
                  const QString &subDeviceId);

// pciDeviceName may contain a marketing-family list; subsystemName may identify an exact SKU.
QString friendlyName(const QString &productName, const QString &pciDeviceName,
                     const QString &subsystemName, const QString &vendorId,
                     const QString &deviceId);
} // namespace GpuNaming
