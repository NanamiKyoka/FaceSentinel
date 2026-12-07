#include "SystemMonitor.h"

#include <QDir>
#include <QFile>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent)
    , m_thermalStatus(QStringLiteral("正常"))
{
    connect(&m_timer, &QTimer::timeout, this, &SystemMonitor::refresh);
    refresh();
}

double SystemMonitor::cpuTempC() const
{
    return m_cpuTempC;
}

QString SystemMonitor::thermalStatus() const
{
    return m_thermalStatus;
}

QString SystemMonitor::platformLabel() const
{
    return QStringLiteral("%1 (%2)")
        .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
}

int SystemMonitor::cpuCoreCount() const
{
    return QThread::idealThreadCount();
}

void SystemMonitor::start(int intervalMs)
{
    m_timer.start(intervalMs);
}

void SystemMonitor::refresh()
{
    m_cpuTempC = readLinuxThermalZone();

    if (m_cpuTempC < 0.0) {
        m_thermalStatus = QStringLiteral("桌面环境 / 无传感器");
    } else if (m_cpuTempC >= 75.0) {
        m_thermalStatus = QStringLiteral("温度偏高 (建议降频)");
    } else if (m_cpuTempC >= 62.0) {
        m_thermalStatus = QStringLiteral("温控运行中");
    } else {
        m_thermalStatus = QStringLiteral("凉爽正常");
    }

    emit metricsUpdated();
}

double SystemMonitor::readLinuxThermalZone() const
{
#ifdef Q_OS_LINUX
    auto readTempFile = [](const QString &path, double &outC) -> bool {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }
        bool ok = false;
        const QString raw = QTextStream(&file).readLine().trimmed();
        const double milliCelsius = raw.toDouble(&ok);
        if (!ok || milliCelsius <= 0.0) {
            return false;
        }
        outC = milliCelsius / 1000.0;
        return true;
    };

    const QDir thermalDir(QStringLiteral("/sys/class/thermal"));
    const QStringList zones = thermalDir.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    double fallbackTemp = -1.0;

    for (const QString &zone : zones) {
        double tempC = -1.0;
        if (!readTempFile(thermalDir.filePath(zone + QStringLiteral("/temp")), tempC)) {
            continue;
        }
        if (fallbackTemp < 0.0) {
            fallbackTemp = tempC;
        }
        QFile typeFile(thermalDir.filePath(zone + QStringLiteral("/type")));
        if (typeFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString zoneType = QTextStream(&typeFile).readLine().trimmed().toLower();
            if (zoneType.contains(QStringLiteral("cpu"))
                || zoneType.contains(QStringLiteral("soc"))
                || zoneType.contains(QStringLiteral("pkg"))) {
                return tempC;
            }
        }
    }
    return fallbackTemp;
#else
    return -1.0;
#endif
}
