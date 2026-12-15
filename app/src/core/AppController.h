#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <QtQmlIntegration/qqmlintegration.h>

#include "core/DeviceIdentity.h"
#include "core/SystemMonitor.h"
#include "engine/CameraWorker.h"
#include "engine/FaceEngine.h"
#include "hardware/DoorController.h"
#include "server/WebServer.h"
#include "storage/DatabaseManager.h"
#include "sync/EdgeSyncManager.h"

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
    Q_PROPERTY(int pendingOutboxCount READ pendingOutboxCount NOTIFY dataChanged)

    Q_PROPERTY(bool detectorReady READ detectorReady NOTIFY stateChanged)
    Q_PROPERTY(bool livenessReady READ livenessReady NOTIFY stateChanged)
    Q_PROPERTY(bool recognizerReady READ recognizerReady NOTIFY stateChanged)
    Q_PROPERTY(QString engineSummary READ engineSummary NOTIFY stateChanged)
    Q_PROPERTY(QString modelsDirectory READ modelsDirectory NOTIFY stateChanged)

    Q_PROPERTY(bool cameraActive READ cameraActive NOTIFY cameraStateChanged)
    Q_PROPERTY(QString cameraStatusText READ cameraStatusText NOTIFY cameraStateChanged)
    Q_PROPERTY(bool kioskMode READ kioskMode CONSTANT)
    Q_PROPERTY(bool softwareRenderer READ softwareRenderer CONSTANT)
    Q_PROPERTY(bool smartSleepEnabled READ smartSleepEnabled WRITE setSmartSleepEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int screenOffDelaySec READ screenOffDelaySec WRITE setScreenOffDelaySec NOTIFY settingsChanged)
    Q_PROPERTY(bool screenOff READ screenOff NOTIFY screenOffChanged)
    Q_PROPERTY(int inferenceFpsLimit READ inferenceFpsLimit WRITE setInferenceFpsLimit NOTIFY settingsChanged)
    Q_PROPERTY(int cpuThreadLimit READ cpuThreadLimit WRITE setCpuThreadLimit NOTIFY settingsChanged)
    Q_PROPERTY(double livenessThreshold READ livenessThreshold WRITE setLivenessThreshold NOTIFY settingsChanged)
    Q_PROPERTY(double matchThreshold READ matchThreshold WRITE setMatchThreshold NOTIFY settingsChanged)
    Q_PROPERTY(int cooldownSec READ cooldownSec WRITE setCooldownSec NOTIFY settingsChanged)
    Q_PROPERTY(bool curfewEnabled READ curfewEnabled WRITE setCurfewEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString curfewStart READ curfewStart WRITE setCurfewStart NOTIFY settingsChanged)
    Q_PROPERTY(QString curfewEnd READ curfewEnd WRITE setCurfewEnd NOTIFY settingsChanged)
    Q_PROPERTY(bool curfewBlockExit READ curfewBlockExit WRITE setCurfewBlockExit NOTIFY settingsChanged)
    Q_PROPERTY(bool webServerRunning READ webServerRunning NOTIFY stateChanged)
    Q_PROPERTY(QString webDashboardUrl READ webDashboardUrl NOTIFY stateChanged)

    Q_PROPERTY(bool paired READ paired NOTIFY syncStateChanged)
    Q_PROPERTY(bool hubOnline READ hubOnline NOTIFY syncStateChanged)
    Q_PROPERTY(bool mqttConnected READ mqttConnected NOTIFY syncStateChanged)
    Q_PROPERTY(QString hwUid READ hwUid CONSTANT)
    Q_PROPERTY(QString instanceId READ instanceId CONSTANT)
    Q_PROPERTY(QString deviceCode READ deviceCode NOTIFY syncStateChanged)
    Q_PROPERTY(QString deviceDirection READ deviceDirection NOTIFY syncStateChanged)
    Q_PROPERTY(QString activeDirection READ activeDirection WRITE setActiveDirection NOTIFY directionChanged)
    Q_PROPERTY(bool canSwitchDirection READ canSwitchDirection NOTIFY syncStateChanged)
    Q_PROPERTY(QString pairingCode READ pairingCode NOTIFY syncStateChanged)
    Q_PROPERTY(QString syncStatusText READ syncStatusText NOTIFY syncStateChanged)
    Q_PROPERTY(qint64 lastSyncSeq READ lastSyncSeq NOTIFY syncStateChanged)
    Q_PROPERTY(QString hubUrl READ hubUrl WRITE setHubUrl NOTIFY syncStateChanged)
    Q_PROPERTY(QString mqttBroker READ mqttBroker WRITE setMqttBroker NOTIFY syncStateChanged)

    Q_PROPERTY(bool doorUnlocked READ doorUnlocked NOTIFY doorStateChanged)
    Q_PROPERTY(bool doorOpen READ doorOpen NOTIFY doorStateChanged)
    Q_PROPERTY(bool doorAlarmActive READ doorAlarmActive NOTIFY doorStateChanged)
    Q_PROPERTY(QString doorStatusText READ doorStatusText NOTIFY doorStateChanged)
    Q_PROPERTY(QString doorLastReason READ doorLastReason NOTIFY doorStateChanged)
    Q_PROPERTY(bool hardwareGpioMode READ hardwareGpioMode CONSTANT)

    Q_PROPERTY(bool faceDetected READ faceDetected NOTIFY analysisUpdated)
    Q_PROPERTY(int faceCount READ faceCount NOTIFY analysisUpdated)
    Q_PROPERTY(QVariantList faceBoxes READ faceBoxes NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormX READ faceNormX NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormY READ faceNormY NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormW READ faceNormW NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormH READ faceNormH NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveLivenessStatus READ liveLivenessStatus NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveEventType READ liveEventType NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveLivenessText READ liveLivenessText NOTIFY analysisUpdated)
    Q_PROPERTY(double liveLivenessScore READ liveLivenessScore NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveMatchedName READ liveMatchedName NOTIFY analysisUpdated)
    Q_PROPERTY(double liveSimilarity READ liveSimilarity NOTIFY analysisUpdated)
    Q_PROPERTY(double latestInferenceMs READ latestInferenceMs NOTIFY analysisUpdated)
    Q_PROPERTY(QString inferenceMode READ inferenceMode NOTIFY analysisUpdated)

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
    int pendingOutboxCount() const;

    bool detectorReady() const;
    bool livenessReady() const;
    bool recognizerReady() const;
    QString engineSummary() const;
    QString modelsDirectory() const;

    bool cameraActive() const;
    QString cameraStatusText() const;
    bool kioskMode() const;
    bool softwareRenderer() const;
    bool smartSleepEnabled() const;
    void setSmartSleepEnabled(bool enabled);
    int screenOffDelaySec() const;
    void setScreenOffDelaySec(int sec);
    bool screenOff() const;
    int inferenceFpsLimit() const;
    void setInferenceFpsLimit(int fps);
    int cpuThreadLimit() const;
    void setCpuThreadLimit(int threads);
    double livenessThreshold() const;
    void setLivenessThreshold(double threshold);
    double matchThreshold() const;
    void setMatchThreshold(double threshold);
    int cooldownSec() const;
    void setCooldownSec(int sec);
    bool curfewEnabled() const;
    void setCurfewEnabled(bool enabled);
    QString curfewStart() const;
    void setCurfewStart(const QString &hhmm);
    QString curfewEnd() const;
    void setCurfewEnd(const QString &hhmm);
    bool curfewBlockExit() const;
    void setCurfewBlockExit(bool block);
    bool webServerRunning() const;
    QString webDashboardUrl() const;

    bool paired() const;
    bool hubOnline() const;
    bool mqttConnected() const;
    QString hwUid() const;
    QString instanceId() const;
    QString deviceCode() const;
    QString deviceDirection() const;
    QString activeDirection() const;
    void setActiveDirection(const QString &direction);
    bool canSwitchDirection() const;
    QString pairingCode() const;
    QString syncStatusText() const;
    qint64 lastSyncSeq() const;
    QString hubUrl() const;
    void setHubUrl(const QString &url);
    QString mqttBroker() const;
    void setMqttBroker(const QString &broker);

    bool doorUnlocked() const;
    bool doorOpen() const;
    bool doorAlarmActive() const;
    QString doorStatusText() const;
    QString doorLastReason() const;
    bool hardwareGpioMode() const;

    bool faceDetected() const;
    int faceCount() const;
    QVariantList faceBoxes() const;
    double faceNormX() const;
    double faceNormY() const;
    double faceNormW() const;
    double faceNormH() const;
    QString liveLivenessStatus() const;
    QString liveEventType() const;
    QString liveLivenessText() const;
    double liveLivenessScore() const;
    QString liveMatchedName() const;
    double liveSimilarity() const;
    double latestInferenceMs() const;
    QString inferenceMode() const;

    QVariantList personsList() const;
    QVariantList recentLogs() const;

    Q_INVOKABLE void refreshDashboard();
    Q_INVOKABLE void toggleCamera();
    Q_INVOKABLE void setCameraRunning(bool running);
    Q_INVOKABLE void setPreviewViewport(int width, int height, bool fillCrop);
    Q_INVOKABLE void wakeScreen();
    Q_INVOKABLE void sleepScreenNow();
    Q_INVOKABLE void reloadModels();
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void flushOutboxNow();
    Q_INVOKABLE void requestPairing();
    Q_INVOKABLE void unpairAndReset();
    Q_INVOKABLE void simulateDoorOpen(bool open);
    Q_INVOKABLE void triggerExitButton();
    Q_INVOKABLE void remoteTestUnlock();
    Q_INVOKABLE void lockDoorNow();

public slots:
    void shutdown();

signals:
    void telemetryChanged();
    void stateChanged();
    void dataChanged();
    void cameraStateChanged();
    void screenOffChanged();
    void settingsChanged();
    void syncStateChanged();
    void directionChanged();
    void doorStateChanged();
    void frameAvailable(const QImage &frame);
    void analysisUpdated();

private slots:
    void onCameraAnalysisReady(bool faceFound,
                               int faceCount,
                               bool qualityOk,
                               const QString &qualityHint,
                               double normX,
                               double normY,
                               double normW,
                               double normH,
                               const QVariantList &normBoxes,
                               const QString &livenessStatus,
                               double paperScore,
                               double realScore,
                               double screenScore,
                               double livenessScore,
                               int matchedPersonId,
                               const QString &matchedPersonUuid,
                               const QString &matchedName,
                               const QString &matchedPersonType,
                               qint64 matchedValidFrom,
                               qint64 matchedValidTo,
                               const QString &matchedScheduleJson,
                               double similarity,
                               double elapsedMs,
                               const QString &inferenceMode);

private:
    void loadPersistedSettings();
    void savePersistedSettings();
    void syncEngineEmbeddings();
    void resetLivenessTracker();
    void setScreenOffState(bool off);
    void applyCameraSleepPolicy();
    bool isWithinSchedule(const QString &scheduleJson, qint64 nowSec) const;
    QString saveSnapshotIfPossible(const QString &prefix);

    DeviceIdentity m_identity;
    SystemMonitor m_monitor;
    DatabaseManager m_database;
    FaceEngine m_engine;
    CameraWorker m_camera;
    DoorController m_door;
    EdgeSyncManager m_sync;
    WebServer m_webServer;

    bool m_cameraActive = false;
    QString m_cameraStatusText;
    bool m_smartSleepEnabled = true;
    int m_screenOffDelaySec = 15;
    bool m_screenOff = false;
    QString m_activeDirection = QStringLiteral("IN");
    int m_inferenceFpsLimit = 8;
    double m_livenessThreshold = 0.52;
    double m_matchThreshold = 0.363;
    int m_cooldownSec = 4;
    int m_doorOpenTimeoutSec = 10;
    bool m_curfewEnabled = true;
    QString m_curfewStart = QStringLiteral("23:00");
    QString m_curfewEnd = QStringLiteral("05:30");
    bool m_curfewBlockExit = false;

    bool m_faceDetected = false;
    int m_faceCount = 0;
    QVariantList m_faceBoxes;
    double m_faceNormX = 0.0;
    double m_faceNormY = 0.0;
    double m_faceNormW = 0.0;
    double m_faceNormH = 0.0;
    QString m_liveLivenessStatus = QStringLiteral("NONE");
    QString m_liveEventType = QStringLiteral("NONE");
    QString m_liveLivenessText = QStringLiteral("等待识别");
    double m_liveLivenessScore = 0.0;
    QString m_liveMatchedName;
    double m_liveSimilarity = 0.0;
    double m_latestInferenceMs = 0.0;
    QString m_inferenceMode = QStringLiteral("IDLE");

    QElapsedTimer m_logCooldownTimer;
    QElapsedTimer m_exitButtonCooldownTimer;
    QElapsedTimer m_spoofCooldownTimer;
    QElapsedTimer m_spoofBurstAlertTimer;
    QElapsedTimer m_highTempAlertTimer;
    QVector<qint64> m_recentSpoofMs;
    QString m_lastLoggedKey;

    bool m_hasLivenessEma = false;
    double m_emaPaper = 0.0;
    double m_emaReal = 0.0;
    double m_emaScreen = 0.0;
    double m_lastFaceCx = 0.0;
    double m_lastFaceCy = 0.0;
    int m_noFaceFrames = 0;
    int m_spoofStreak = 0;
    QString m_pendingSpoofType;

    QVariantList m_personsList;
    QVariantList m_recentLogs;
};
