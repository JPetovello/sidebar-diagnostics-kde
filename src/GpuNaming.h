#pragma once
#include <QString>
namespace GpuNaming {
// pciDeviceName may contain a marketing-family list; subsystemName may identify an exact SKU.
QString friendlyName(const QString &productName, const QString &pciDeviceName,
                     const QString &subsystemName, const QString &vendorId,
                     const QString &deviceId);
} // namespace GpuNaming
