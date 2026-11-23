#include "GpuNaming.h"

namespace {
// Read-only system-provided names can be precise or describe an entire GPU
// family (e.g. slash-separated alternatives). Never select a specific SKU
// from a list of alternatives, and never ship SKU/device-ID lookup tables.
QString normalized(const QString &source)
{
    return source.simplified();
}

QString modelInBrackets(const QString &source)
{
    const int start = source.lastIndexOf(QLatin1Char('['));
    const int end = source.lastIndexOf(QLatin1Char(']'));
    if (start < 0 || end <= start) return {};
    const QString enclosed = source.mid(start + 1, end - start - 1).simplified();
    if (enclosed.size() < 5 || enclosed.contains(QLatin1Char('/'))) return {};
    // A bracketed numeric PCI ID is not a marketing model name.
    if (enclosed.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)
        || enclosed.startsWith(QLatin1String("Device "), Qt::CaseInsensitive)) return {};
    return enclosed;
}

bool specificName(const QString &source)
{
    const QString n = normalized(source);
    return n.size() >= 6 && !n.contains(QLatin1Char('/'))
           && !n.startsWith(QLatin1String("Device "), Qt::CaseInsensitive);
}
} // namespace

namespace GpuNaming {
QString friendlyName(const QString &productName, const QString &pciDeviceName,
                     const QString &subsystemName, const QString &vendorId,
                     const QString &deviceId)
{
    Q_UNUSED(vendorId)
    Q_UNUSED(deviceId)
    // Prefer precise board/driver descriptions; never infer a SKU from PCI
    // primary ID or from the presence of an unqualified architecture name.
    const QString subsystem = normalized(subsystemName);
    const QString product = normalized(productName);
    const QString pci = normalized(pciDeviceName);
    for (const QString &candidate : {subsystem, product, pci}) {
        const QString bracket = modelInBrackets(candidate);
        if (!bracket.isEmpty()) return bracket;
    }
    // A driver-reported product is preferred to generic PCI subsystem-vendor
    // strings. When all descriptions are generic, don't guess the exact SKU.
    if (specificName(product)) return product;
    if (specificName(subsystem)) return subsystem;
    if (specificName(pci)) return pci;
    if (!product.isEmpty()) return product;
    if (!pci.isEmpty()) return pci;
    if (!subsystem.isEmpty()) return subsystem;
    return QStringLiteral("Graphics processor (unidentified)");
}
} // namespace GpuNaming
