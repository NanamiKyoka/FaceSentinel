#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include "core/SystemMonitor.h"
#include "engine/CameraWorker.h"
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
    Q_PROPERTY(QString cameraStatusText READ cameraStatusText NOTIFY cameraStateChanged)
    Q_PROPERTY(int inferenceFpsLimit READ inferenceFpsLimit WRITE setInferenceFpsLimit NOTIFY settingsChanged)
    Q_PROPERTY(int cpuThreadLimit READ cpuThreadLimit WRITE setCpuThreadLimit NOTIFY settingsChanged)
    Q_PROPERTY(bool webServerRunning READ webServerRunning NOTIFY stateChanged)
    Q_PROPERTY(QString webDashboardUrl READ webDashboardUrl NOTIFY stateChanged)

    Q_PROPERTY(bool faceDetected READ faceDetected NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormX READ faceNormX NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormY READ faceNormY NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormW READ faceNormW NOTIFY analysisUpdated)
    Q_PROPERTY(double faceNormH READ faceNormH NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveLivenessStatus READ liveLivenessStatus NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveLivenessText READ liveLivenessText NOTIFY analysisUpdated)
    Q_PROPERTY(double liveLivenessScore READ liveLivenessScore NOTIFY analysisUpdated)
    Q_PROPERTY(QString liveMatchedName READ liveMatchedName NOTIFY analysisUpdated)
    Q_PROPERTY(double liveSimilarity READ liveSimilarity NOTIFY analysisUpdated)
    Q_PROPERTY(double latestInferenceMs READ latestInferenceMs NOTIFY analysisUpdated)

    Q_PROPERTY(QString lastEnrollMessage READ lastEnrollMessage NOTIFY enrollMessageChanged)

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
    QString cameraStatusText() const;
    int inferenceFpsLimit() const;
    void setInferenceFpsLimit(int fps);
    int cpuThreadLimit() const;
    void setCpuThreadLimit(int threads);
    bool webServerRunning() const;
    QString webDashboardUrl() const;

    bool faceDetected() const;
    double faceNormX() const;
    double faceNormY() const;
    double faceNormW() const;
    double faceNormH() const;
    QString liveLivenessStatus() const;
    QString liveLivenessText() const;
    double liveLivenessScore() const;
    QString liveMatchedName() const;
    double liveSimilarity() const;
    double latestInferenceMs() const;
    QString lastEnrollMessage() const;

    QVariantList personsList() const;
    QVariantList recentLogs() const;

    Q_INVOKABLE void refreshDashboard();
    Q_INVOKABLE void toggleCamera();
    Q_INVOKABLE void reloadModels();
    Q_INVOKABLE bool enrollPerson(const QString &name,
                                  const QString &employeeCode,
                                  const QString &department);
    Q_INVOKABLE bool enrollPersonWithFace(const QString &name,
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
    void frameAvailable(const QImage &frame);
    void analysisUpdated();
    void enrollMessageChanged();

private slots:
    void onCameraAnalysisReady(bool faceFound,
                               bool qualityOk,
                               const QString &qualityHint,
                               double normX,
                               double normY,
                               double normW,
                               double normH,
                               const QString &livenessStatus,
                               double paperScore,
                               double realScore,
                               double screenScore,
                               double livenessScore,
                               int matchedPersonId,
                               const QString &matchedName,
                               double similarity,
                               double elapsedMs);

private:
    void syncEngineEmbeddings();
    void setEnrollMessage(const QString &msg);
    void resetLivenessTracker();

    SystemMonitor m_monitor;
    DatabaseManager m_database;
    FaceEngine m_engine;
    CameraWorker m_camera;
    WebServer m_webServer;

    bool m_cameraActive = false;
    QString m_cameraStatusText;
    int m_inferenceFpsLimit = 8;

    bool m_faceDetected = false;
    double m_faceNormX = 0.0;
    double m_faceNormY = 0.0;
    double m_faceNormW = 0.0;
    double m_faceNormH = 0.0;
    QString m_liveLivenessStatus = QStringLiteral("NONE");
    QString m_liveLivenessText = QStringLiteral("等待识别");
    double m_liveLivenessScore = 0.0;
    QString m_liveMatchedName;
    double m_liveSimilarity = 0.0;
    double m_latestInferenceMs = 0.0;
    QString m_lastEnrollMessage;

    QElapsedTimer m_logCooldownTimer;
    QElapsedTimer m_spoofCooldownTimer;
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
