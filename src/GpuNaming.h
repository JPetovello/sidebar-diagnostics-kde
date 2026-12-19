#pragma once
#include <QString>
#include <QByteArray>
namespace GpuNaming {
struct PciNames { QString device; QString subsystem; };
// Parse the distribution's PCI ID database, without spawning lspci.
PciNames pciNames(const QByteArray &database, const QString &vendorId,
                  const QString &deviceId, const QString &subVendorId,
                  const QString &subDeviceId);

// The PCI device name may contain a marketing-family list. The subsystem may identify an exact SKU.
QString friendlyName(const QString &productName, const PciNames &names);
} // namespace GpuNaming
