#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include "core/SystemMonitor.h"
#include "engine/FaceEngine.h"
#include "server/WebServer.h"
#include "storage/DatabaseManager.h"

class AppController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString platformLabel READ platformLabel CONSTANT)
    Q_PROPERTY(QString boardTempText READ boardTempText NOTIFY telemetryChanged)
    Q_PROPERTY(QString thermalStatus READ thermalStatus NOTIFY telemetryChanged)

    Q_PROPERTY(bool dbReady READ dbReady NOTIFY stateChanged)
    Q_PROPERTY(QString dbPath READ dbPath NOTIFY stateChanged)
    Q_PROPERTY(int personCount READ personCount NOTIFY dataChanged)
    Q_PROPERTY(int todayAccessCount READ todayAccessCount NOTIFY dataChanged)
    Q_PROPERTY(int spoofBlockedCount READ spoofBlockedCount NOTIFY dataChanged)

    Q_PROPERTY(bool detectorReady READ detectorReady NOTIFY stateChanged)
    Q_PROPERTY(bool livenessReady READ livenessReady NOTIFY stateChanged)
    Q_PROPERTY(bool recognizerReady READ recognizerReady NOTIFY stateChanged)
    Q_PROPERTY(QString engineSummary READ engineSummary NOTIFY stateChanged)
    Q_PROPERTY(QString modelsDirectory READ modelsDirectory NOTIFY stateChanged)

    Q_PROPERTY(bool cameraActive READ cameraActive NOTIFY cameraStateChanged)
    Q_PROPERTY(int inferenceFpsLimit READ inferenceFpsLimit WRITE setInferenceFpsLimit NOTIFY settingsChanged)
    Q_PROPERTY(int cpuThreadLimit READ cpuThreadLimit WRITE setCpuThreadLimit NOTIFY settingsChanged)
    Q_PROPERTY(bool webServerRunning READ webServerRunning NOTIFY stateChanged)
    Q_PROPERTY(QString webDashboardUrl READ webDashboardUrl NOTIFY stateChanged)

    Q_PROPERTY(QVariantList personsList READ personsList NOTIFY dataChanged)
    Q_PROPERTY(QVariantList recentLogs READ recentLogs NOTIFY dataChanged)

public:
    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    QString appVersion() const;
    QString platformLabel() const;
    QString boardTempText() const;
    QString thermalStatus() const;

    bool dbReady() const;
    QString dbPath() const;
    int personCount() const;
    int todayAccessCount() const;
    int spoofBlockedCount() const;

    bool detectorReady() const;
    bool livenessReady() const;
    bool recognizerReady() const;
    QString engineSummary() const;
    QString modelsDirectory() const;

    bool cameraActive() const;
    int inferenceFpsLimit() const;
    void setInferenceFpsLimit(int fps);
    int cpuThreadLimit() const;
    void setCpuThreadLimit(int threads);
    bool webServerRunning() const;
    QString webDashboardUrl() const;

    QVariantList personsList() const;
    QVariantList recentLogs() const;

    Q_INVOKABLE void refreshDashboard();
    Q_INVOKABLE void toggleCamera();
    Q_INVOKABLE void reloadModels();
    Q_INVOKABLE bool enrollPerson(const QString &name,
                                  const QString &employeeCode,
                                  const QString &department);
    Q_INVOKABLE bool removePerson(int personId);

public slots:
    void shutdown();

signals:
    void telemetryChanged();
    void stateChanged();
    void dataChanged();
    void cameraStateChanged();
    void settingsChanged();

private:
    SystemMonitor m_monitor;
    DatabaseManager m_database;
    FaceEngine m_engine;
    WebServer m_webServer;

    bool m_cameraActive = false;
    int m_inferenceFpsLimit = 10;
    QVariantList m_personsList;
    QVariantList m_recentLogs;
};
