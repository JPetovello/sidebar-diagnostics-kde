#include "GpuNaming.h"
#include <QRegularExpression>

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
PciNames pciNames(const QByteArray &database, const QString &vendorId,
                  const QString &deviceId, const QString &subVendorId,
                  const QString &subDeviceId)
{
    const auto id = [](QString text) {
        text = text.trimmed().toLower();
        if (text.startsWith(QLatin1String("0x"))) text.remove(0, 2);
        static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{4}$"));
        return hex.match(text).hasMatch() ? text.toLatin1() : QByteArray{};
    };
    const QByteArray vendor = id(vendorId), device = id(deviceId);
    const QByteArray subVendor = id(subVendorId), subDevice = id(subDeviceId);
    if (vendor.isEmpty() || device.isEmpty()) return {};
    PciNames result;
    bool inVendor = false, inDevice = false;
    for (const auto &line : database.split('\n')) {
        if (line.isEmpty() || line.startsWith('#')) continue;
        if (line.startsWith("\t\t")) {
            if (!inDevice || subVendor.isEmpty() || subDevice.isEmpty()) continue;
            const auto parts = line.simplified().split(' ');
            if (parts.size() >= 3 && parts[0].toLower() == subVendor
                && parts[1].toLower() == subDevice) {
                // PCI ID fields are separated from names by whitespace.
                const auto text = line.simplified();
                result.subsystem = QString::fromUtf8(text.mid(10)).trimmed();
                break;
            }
        } else if (line.startsWith('\t')) {
            if (inDevice) break;
            inDevice = inVendor && line.size() >= 6
                && line.mid(1, 4).toLower() == device && (line[5] == ' ' || line[5] == '\t');
            if (inDevice) result.device = QString::fromUtf8(line.mid(5)).trimmed();
        } else {
            if (inVendor) break;
            inVendor = line.size() >= 5 && line.left(4).toLower() == vendor
                && (line[4] == ' ' || line[4] == '\t');
            inDevice = false;
        }
    }
    return result;
}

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
