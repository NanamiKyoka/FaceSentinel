#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

class SystemMonitor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double cpuTempC READ cpuTempC NOTIFY metricsUpdated)
    Q_PROPERTY(QString thermalStatus READ thermalStatus NOTIFY metricsUpdated)
    Q_PROPERTY(QString platformLabel READ platformLabel CONSTANT)
    Q_PROPERTY(int cpuCoreCount READ cpuCoreCount CONSTANT)

public:
    explicit SystemMonitor(QObject *parent = nullptr);

    double cpuTempC() const;
    QString thermalStatus() const;
    QString platformLabel() const;
    int cpuCoreCount() const;

    void start(int intervalMs = 2000);
    Q_INVOKABLE void refresh();

signals:
    void metricsUpdated();

private:
    double readLinuxThermalZone() const;

    QTimer m_timer;
    double m_cpuTempC = -1.0;
    QString m_thermalStatus;
};
