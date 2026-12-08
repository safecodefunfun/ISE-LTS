#include "BundledTools.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace BundledTools {

QString rootDir()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/tools");
}

QString firstExisting(const QStringList &candidates)
{
    for (const auto &c : candidates)
        if (!c.isEmpty() && QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    return QString();
}

QString silinxIn(const QString &root) { return root + QStringLiteral("/node/silinx-fpga.cmd"); }
QString iverilogIn(const QString &root) { return root + QStringLiteral("/iverilog/bin/iverilog.exe"); }
QString ghdlIn(const QString &root) { return root + QStringLiteral("/ghdl/bin/ghdl.exe"); }
QString adeptDirIn(const QString &root) { return root + QStringLiteral("/adept"); }

static QString validConfigured(const QString &configured)
{
    return (!configured.isEmpty() && QFileInfo::exists(configured)) ? configured : QString();
}

QString resolveSilinx(const QString &configured, const QString &root)
{
    const QString cfg = validConfigured(configured);
    if (!cfg.isEmpty())
        return cfg;
    const QString bundled = firstExisting({silinxIn(root)});
    if (!bundled.isEmpty())
        return bundled;
    return QStandardPaths::findExecutable(QStringLiteral("silinx-fpga"));
}

QString resolveIverilog(const QString &configured, const QString &root)
{
    const QString cfg = validConfigured(configured);
    if (!cfg.isEmpty())
        return cfg;
    const QString bundled = firstExisting({iverilogIn(root)});
    if (!bundled.isEmpty())
        return bundled;
    const QString found = QStandardPaths::findExecutable(QStringLiteral("iverilog"));
    if (!found.isEmpty())
        return found;
    return firstExisting({QDir::homePath() + QStringLiteral("/tools/iverilog/pkg/mingw64/bin/iverilog.exe")});
}

QString resolveGhdl(const QString &configured, const QString &root)
{
    const QString cfg = validConfigured(configured);
    if (!cfg.isEmpty())
        return cfg;
    const QString bundled = firstExisting({ghdlIn(root)});
    if (!bundled.isEmpty())
        return bundled;
    const QString found = QStandardPaths::findExecutable(QStringLiteral("ghdl"));
    if (!found.isEmpty())
        return found;
    return firstExisting({QDir::homePath() + QStringLiteral("/tools/ghdl/bin/ghdl.exe")});
}

QString resolveLoader(const QString &configured)
{
    const QString cfg = validConfigured(configured);
    if (!cfg.isEmpty())
        return cfg;
    const QString found = QStandardPaths::findExecutable(QStringLiteral("djtgcfg"));
    if (!found.isEmpty())
        return found;
    const QString adept = QStringLiteral("C:/Program Files (x86)/Digilent/AdeptUtilities/djtgcfg.exe");
    if (QFileInfo::exists(adept))
        return QDir::toNativeSeparators(adept);
    return QStandardPaths::findExecutable(QStringLiteral("openFPGALoader"));
}

}