#include "SystemMonitor.h"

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
    QFile file(QStringLiteral("/sys/class/thermal/thermal_zone0/temp"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return -1.0;
    }

    bool ok = false;
    const QString raw = QTextStream(&file).readLine().trimmed();
    const double milliCelsius = raw.toDouble(&ok);
    if (!ok) {
        return -1.0;
    }
    return milliCelsius / 1000.0;
#else
    return -1.0;
#endif
}
