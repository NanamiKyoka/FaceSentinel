#include "AppController.h"
#include "ScheduleUtil.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <vector>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <unistd.h>
#endif

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_camera(&m_engine, this)
    , m_sync(&m_identity, &m_database, &m_engine, &m_monitor, this)
    , m_webServer(&m_database, &m_engine, &m_monitor, &m_camera, this, this)
    , m_cameraStatusText(QStringLiteral("摄像头待机中"))
{
    m_identity.initialize();

    connect(&m_monitor, &SystemMonitor::metricsUpdated, this, [this]() {
        emit telemetryChanged();
        const double temp = m_monitor.cpuTempC();
        if (temp >= 78.0 && (!m_highTempAlertTimer.isValid() || m_highTempAlertTimer.elapsed() >= 120000)) {
            m_highTempAlertTimer.restart();
            QJsonObject detail;
            detail[QStringLiteral("cpu_temp_c")] = temp;
            m_database.recordOutboxAlert(
                QStringLiteral("HIGH_TEMP"),
                QStringLiteral("CRITICAL"),
                QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                m_sync.calibratedNowSec());
            m_sync.flushOutboxNow();
        }
    });

    connect(&m_door, &DoorController::stateChanged, this, &AppController::doorStateChanged);
    connect(&m_door, &DoorController::doorTimeoutAlert, this, [this](int openSeconds) {
        QJsonObject detail;
        detail[QStringLiteral("open_seconds")] = openSeconds;
        detail[QStringLiteral("device_code")] = m_identity.credentials().deviceCode;
        m_database.recordOutboxAlert(
            QStringLiteral("DOOR_TIMEOUT"),
            QStringLiteral("WARN"),
            QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
            m_sync.calibratedNowSec());
        m_sync.flushOutboxNow();
    });

    connect(&m_sync, &EdgeSyncManager::stateChanged, this, [this]() {
        emit syncStateChanged();
        emit directionChanged();
    });
    connect(&m_sync, &EdgeSyncManager::directoryUpdated, this, &AppController::refreshDashboard);
    connect(&m_sync, &EdgeSyncManager::outboxFlushed, this, &AppController::refreshDashboard);
    connect(&m_sync, &EdgeSyncManager::remoteOpenDoorRequested, this, [this](int durationMs, const QString &reason) {
        wakeScreen();
        m_door.unlockDoor(durationMs, reason);
    });
    connect(&m_sync, &EdgeSyncManager::remoteLockDoorRequested, this, &AppController::lockDoorNow);
    connect(&m_sync, &EdgeSyncManager::remoteExitButtonRequested, this, &AppController::triggerExitButton);
    connect(&m_sync, &EdgeSyncManager::remoteSimulateDoorOpenRequested, this, &AppController::simulateDoorOpen);
    connect(&m_sync, &EdgeSyncManager::remoteSetDirectionRequested, this, &AppController::setActiveDirection);
    connect(&m_sync, &EdgeSyncManager::remoteScreenControlRequested, this, [this](bool sleep) {
        if (sleep) {
            sleepScreenNow();
        } else {
            wakeScreen();
        }
    });
    connect(&m_sync, &EdgeSyncManager::remoteConfigUpdateRequested, this, [this](const QJsonObject &params) {
        if (params.contains(QStringLiteral("direction"))) {
            const QString dir = params.value(QStringLiteral("direction")).toString().trimmed().toUpper();
            if (m_identity.setDirection(dir)) {
                emit syncStateChanged();
                emit directionChanged();
            }
        }
        if (params.contains(QStringLiteral("inference_fps_limit"))) {
            setInferenceFpsLimit(params.value(QStringLiteral("inference_fps_limit")).toInt(m_inferenceFpsLimit));
        }
        if (params.contains(QStringLiteral("cpu_thread_limit"))) {
            setCpuThreadLimit(params.value(QStringLiteral("cpu_thread_limit")).toInt(cpuThreadLimit()));
        }
        if (params.contains(QStringLiteral("liveness_threshold"))) {
            setLivenessThreshold(params.value(QStringLiteral("liveness_threshold")).toDouble(m_livenessThreshold));
        }
        if (params.contains(QStringLiteral("match_threshold"))) {
            setMatchThreshold(params.value(QStringLiteral("match_threshold")).toDouble(m_matchThreshold));
        }
        if (params.contains(QStringLiteral("cooldown_sec"))) {
            setCooldownSec(params.value(QStringLiteral("cooldown_sec")).toInt(m_cooldownSec));
        }
        if (params.contains(QStringLiteral("smart_sleep_enabled"))) {
            setSmartSleepEnabled(params.value(QStringLiteral("smart_sleep_enabled")).toBool(m_smartSleepEnabled));
        }
        if (params.contains(QStringLiteral("screen_off_delay_sec"))) {
            setScreenOffDelaySec(params.value(QStringLiteral("screen_off_delay_sec")).toInt(m_screenOffDelaySec));
        }
        if (params.contains(QStringLiteral("door_open_timeout_sec"))) {
            m_doorOpenTimeoutSec = std::clamp(params.value(QStringLiteral("door_open_timeout_sec")).toInt(m_doorOpenTimeoutSec), 3, 120);
            m_door.setDoorOpenTimeoutSec(m_doorOpenTimeoutSec);
            savePersistedSettings();
        }
        bool curfewChanged = false;
        if (params.contains(QStringLiteral("curfew_enabled"))) {
            m_curfewEnabled = params.value(QStringLiteral("curfew_enabled")).toBool(m_curfewEnabled);
            curfewChanged = true;
        }
        if (params.contains(QStringLiteral("curfew_start"))) {
            const QString s = params.value(QStringLiteral("curfew_start")).toString().trimmed();
            int tmpMin = 0;
            if (parseHHmmMinutes(s, tmpMin)) {
                m_curfewStart = s;
                curfewChanged = true;
            }
        }
        if (params.contains(QStringLiteral("curfew_end"))) {
            const QString e = params.value(QStringLiteral("curfew_end")).toString().trimmed();
            int tmpMin = 0;
            if (parseHHmmMinutes(e, tmpMin)) {
                m_curfewEnd = e;
                curfewChanged = true;
            }
        }
        if (params.contains(QStringLiteral("curfew_block_exit"))) {
            m_curfewBlockExit = params.value(QStringLiteral("curfew_block_exit")).toBool(m_curfewBlockExit);
            curfewChanged = true;
        }
        if (curfewChanged) {
            m_camera.clearCooldownHold();
            savePersistedSettings();
            emit settingsChanged();
        }
    });

    connect(&m_camera, &CameraWorker::runningChanged, this, [this](bool running) {
        m_cameraActive = running;
        if (!running) {
            setScreenOffState(false);
            m_faceDetected = false;
            m_faceCount = 0;
            m_faceBoxes.clear();
            m_liveLivenessStatus = QStringLiteral("NONE");
            m_liveEventType = QStringLiteral("NONE");
            m_liveLivenessText = QStringLiteral("等待识别");
            m_liveLivenessScore = 0.0;
            m_liveMatchedName.clear();
            m_liveSimilarity = 0.0;
            m_latestInferenceMs = 0.0;
            m_inferenceMode = QStringLiteral("IDLE");
            resetLivenessTracker();
            emit analysisUpdated();
        }
        emit cameraStateChanged();
    });
    connect(&m_camera, &CameraWorker::screenSleepChanged, this, [this](bool sleeping) {
        setScreenOffState(sleeping);
    });
    connect(&m_camera, &CameraWorker::statusChanged, this, [this](const QString &status) {
        m_cameraStatusText = status;
        emit cameraStateChanged();
    });
    connect(&m_camera, &CameraWorker::frameReady, this, &AppController::frameAvailable);
    connect(&m_camera, &CameraWorker::analysisReady, this, &AppController::onCameraAnalysisReady);

    if (auto *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, &AppController::shutdown);
    }

    m_logCooldownTimer.start();
    m_monitor.start(2000);
    m_database.initialize(m_identity.dbPath());
    m_engine.initialize(QString(), 2);
    loadPersistedSettings();
    m_webServer.start(m_identity.suggestedHttpPort(), m_identity.suggestedWsPort());
    refreshDashboard();
    m_sync.start();

    if (qEnvironmentVariableIntValue("FACESENTINEL_AUTO_CAMERA") == 1) {
        m_camera.start();
    }
}

AppController::~AppController()
{
    shutdown();
}

void AppController::shutdown()
{
    setScreenOffState(false);
    m_sync.stop();
    m_camera.stop();
    m_webServer.stop();
}

QString AppController::appVersion() const
{
    const QString ver = QCoreApplication::applicationVersion();
    return ver.isEmpty() ? QStringLiteral("0.3.0") : ver;
}

QString AppController::platformLabel() const
{
    return m_monitor.platformLabel();
}

QString AppController::boardTempText() const
{
    const double t = m_monitor.cpuTempC();
    if (t < 0.0) {
        return QStringLiteral("--.- °C");
    }
    return QStringLiteral("%1 °C").arg(t, 0, 'f', 1);
}

QString AppController::thermalStatus() const
{
    return m_monitor.thermalStatus();
}

bool AppController::dbReady() const
{
    return m_database.isOpen();
}

QString AppController::dbPath() const
{
    return m_database.databasePath();
}

int AppController::personCount() const
{
    return m_database.personCount();
}

int AppController::todayAccessCount() const
{
    return m_database.todayAccessCount();
}

int AppController::spoofBlockedCount() const
{
    return m_database.spoofBlockedCount();
}

int AppController::pendingOutboxCount() const
{
    return m_database.pendingOutboxCount();
}

bool AppController::detectorReady() const
{
    return m_engine.isDetectorReady();
}

bool AppController::livenessReady() const
{
    return m_engine.isLivenessReady();
}

bool AppController::recognizerReady() const
{
    return m_engine.isRecognizerReady();
}

QString AppController::engineSummary() const
{
    return m_engine.statusSummary();
}

QString AppController::modelsDirectory() const
{
    return m_engine.modelsDirectory().isEmpty()
        ? QStringLiteral("未找到 models 目录")
        : m_engine.modelsDirectory();
}

bool AppController::cameraActive() const
{
    return m_cameraActive;
}

QString AppController::cameraStatusText() const
{
    return m_cameraStatusText;
}

bool AppController::kioskMode() const
{
    return qEnvironmentVariableIntValue("FACESENTINEL_KIOSK") == 1;
}

bool AppController::softwareRenderer() const
{
    const QString quickBackend = qEnvironmentVariable("QT_QUICK_BACKEND").trimmed().toLower();
    const QString qpa = qEnvironmentVariable("QT_QPA_PLATFORM").trimmed().toLower();
    return quickBackend == QStringLiteral("software") || qpa.startsWith(QStringLiteral("linuxfb"));
}

bool AppController::smartSleepEnabled() const
{
    return m_smartSleepEnabled;
}

void AppController::setSmartSleepEnabled(bool enabled)
{
    if (m_smartSleepEnabled == enabled) {
        return;
    }
    m_smartSleepEnabled = enabled;
    applyCameraSleepPolicy();
    if (!enabled) {
        wakeScreen();
    }
    savePersistedSettings();
    emit settingsChanged();
}

int AppController::screenOffDelaySec() const
{
    return m_screenOffDelaySec;
}

void AppController::setScreenOffDelaySec(int sec)
{
    const int clamped = std::clamp(sec, 5, 300);
    if (m_screenOffDelaySec == clamped) {
        return;
    }
    m_screenOffDelaySec = clamped;
    applyCameraSleepPolicy();
    savePersistedSettings();
    emit settingsChanged();
}

bool AppController::screenOff() const
{
    return m_screenOff;
}

int AppController::inferenceFpsLimit() const
{
    return m_inferenceFpsLimit;
}

void AppController::setInferenceFpsLimit(int fps)
{
    const int clamped = std::clamp(fps, 1, 30);
    if (m_inferenceFpsLimit == clamped) {
        return;
    }
    m_inferenceFpsLimit = clamped;
    m_camera.setInferenceFpsLimit(clamped);
    savePersistedSettings();
    emit settingsChanged();
}

int AppController::cpuThreadLimit() const
{
    return m_engine.threadLimit();
}

void AppController::setCpuThreadLimit(int threads)
{
    const int clamped = std::clamp(threads, 1, 6);
    if (m_engine.threadLimit() == clamped) {
        return;
    }
    m_engine.setThreadLimit(clamped);
    savePersistedSettings();
    emit settingsChanged();
}

double AppController::livenessThreshold() const
{
    return m_livenessThreshold;
}

void AppController::setLivenessThreshold(double threshold)
{
    const double clamped = std::round(std::clamp(threshold, 0.20, 0.95) * 100.0) / 100.0;
    if (std::abs(m_livenessThreshold - clamped) < 1e-6) {
        return;
    }
    m_livenessThreshold = clamped;
    m_engine.setLivenessThreshold(clamped);
    m_camera.clearCooldownHold();
    savePersistedSettings();
    emit settingsChanged();
}

double AppController::matchThreshold() const
{
    return m_matchThreshold;
}

void AppController::setMatchThreshold(double threshold)
{
    const double clamped = std::round(std::clamp(threshold, 0.20, 0.85) * 1000.0) / 1000.0;
    if (std::abs(m_matchThreshold - clamped) < 1e-6) {
        return;
    }
    m_matchThreshold = clamped;
    m_camera.setMatchThreshold(clamped);
    m_camera.clearCooldownHold();
    savePersistedSettings();
    emit settingsChanged();
}

int AppController::cooldownSec() const
{
    return m_cooldownSec;
}

void AppController::setCooldownSec(int sec)
{
    const int clamped = std::clamp(sec, 1, 60);
    if (m_cooldownSec == clamped) {
        return;
    }
    m_cooldownSec = clamped;
    savePersistedSettings();
    emit settingsChanged();
}

bool AppController::curfewEnabled() const
{
    return m_curfewEnabled;
}

void AppController::setCurfewEnabled(bool enabled)
{
    if (m_curfewEnabled == enabled) {
        return;
    }
    m_curfewEnabled = enabled;
    m_camera.clearCooldownHold();
    savePersistedSettings();
    emit settingsChanged();
}

QString AppController::curfewStart() const
{
    return m_curfewStart;
}

void AppController::setCurfewStart(const QString &hhmm)
{
    const QString trimmed = hhmm.trimmed();
    int mins = 0;
    if (!parseHHmmMinutes(trimmed, mins) || m_curfewStart == trimmed) {
        return;
    }
    m_curfewStart = trimmed;
    m_camera.clearCooldownHold();
    savePersistedSettings();
    emit settingsChanged();
}

QString AppController::curfewEnd() const
{
    return m_curfewEnd;
}

void AppController::setCurfewEnd(const QString &hhmm)
{
    const QString trimmed = hhmm.trimmed();
    int mins = 0;
    if (!parseHHmmMinutes(trimmed, mins) || m_curfewEnd == trimmed) {
        return;
    }
    m_curfewEnd = trimmed;
    m_camera.clearCooldownHold();
    savePersistedSettings();
    emit settingsChanged();
}

bool AppController::curfewBlockExit() const
{
    return m_curfewBlockExit;
}

void AppController::setCurfewBlockExit(bool block)
{
    if (m_curfewBlockExit == block) {
        return;
    }
    m_curfewBlockExit = block;
    m_camera.clearCooldownHold();
    savePersistedSettings();
    emit settingsChanged();
}

bool AppController::webServerRunning() const
{
    return m_webServer.isRunning();
}

QString AppController::webDashboardUrl() const
{
    return QStringLiteral("http://127.0.0.1:%1").arg(m_webServer.httpPort());
}

bool AppController::paired() const
{
    return m_identity.isPaired();
}

bool AppController::hubOnline() const
{
    return m_sync.isHubOnline();
}

bool AppController::mqttConnected() const
{
    return m_sync.isMqttConnected();
}

QString AppController::hwUid() const
{
    return m_identity.hwUid();
}

QString AppController::instanceId() const
{
    return m_identity.instanceId();
}

QString AppController::deviceCode() const
{
    const QString code = m_identity.credentials().deviceCode;
    return code.isEmpty() ? QStringLiteral("未配对") : code;
}

QString AppController::deviceDirection() const
{
    const QString dir = m_identity.credentials().direction;
    return dir.isEmpty() ? QStringLiteral("IN") : dir;
}

QString AppController::activeDirection() const
{
    if (!m_identity.isPaired()) {
        return m_activeDirection;
    }
    const QString devDir = deviceDirection();
    if (devDir == QStringLiteral("IN") || devDir == QStringLiteral("OUT")) {
        return devDir;
    }
    return m_activeDirection;
}

void AppController::setActiveDirection(const QString &direction)
{
    const QString norm = (direction.trimmed().toUpper() == QStringLiteral("OUT"))
        ? QStringLiteral("OUT")
        : QStringLiteral("IN");
    if (m_activeDirection == norm) {
        return;
    }
    m_activeDirection = norm;
    savePersistedSettings();
    emit directionChanged();
}

bool AppController::canSwitchDirection() const
{
    return !m_identity.isPaired() || deviceDirection() == QStringLiteral("BOTH");
}

QString AppController::pairingCode() const
{
    return m_sync.pairingCode();
}

QString AppController::syncStatusText() const
{
    return m_sync.syncStatusText();
}

qint64 AppController::lastSyncSeq() const
{
    return m_database.lastSyncSeq();
}

QString AppController::hubUrl() const
{
    return m_identity.hubUrl();
}

void AppController::setHubUrl(const QString &url)
{
    if (url.trimmed() == m_identity.hubUrl()) {
        return;
    }
    m_identity.setHubUrl(url);
    m_sync.reconnectWithUpdatedConfig();
    emit syncStateChanged();
}

QString AppController::mqttBroker() const
{
    return m_identity.mqttBroker();
}

void AppController::setMqttBroker(const QString &broker)
{
    if (broker.trimmed() == m_identity.mqttBroker()) {
        return;
    }
    m_identity.setMqttBroker(broker);
    m_sync.reconnectWithUpdatedConfig();
    emit syncStateChanged();
}

bool AppController::doorUnlocked() const
{
    return m_door.isUnlocked();
}

bool AppController::doorOpen() const
{
    return m_door.isDoorOpen();
}

bool AppController::doorAlarmActive() const
{
    return m_door.isAlarmActive();
}

QString AppController::doorStatusText() const
{
    return m_door.statusText();
}

QString AppController::doorLastReason() const
{
    return m_door.lastActionReason();
}

bool AppController::hardwareGpioMode() const
{
    return m_door.isHardwareGpioMode();
}

bool AppController::faceDetected() const
{
    return m_faceDetected;
}

int AppController::faceCount() const
{
    return m_faceCount;
}

QVariantList AppController::faceBoxes() const
{
    return m_faceBoxes;
}

double AppController::faceNormX() const
{
    return m_faceNormX;
}

double AppController::faceNormY() const
{
    return m_faceNormY;
}

double AppController::faceNormW() const
{
    return m_faceNormW;
}

double AppController::faceNormH() const
{
    return m_faceNormH;
}

QString AppController::liveLivenessStatus() const
{
    return m_liveLivenessStatus;
}

QString AppController::liveEventType() const
{
    return m_liveEventType;
}

QString AppController::liveLivenessText() const
{
    return m_liveLivenessText;
}

double AppController::liveLivenessScore() const
{
    return m_liveLivenessScore;
}

QString AppController::liveMatchedName() const
{
    return m_liveMatchedName;
}

double AppController::liveSimilarity() const
{
    return m_liveSimilarity;
}

double AppController::latestInferenceMs() const
{
    return m_latestInferenceMs;
}

QString AppController::inferenceMode() const
{
    return m_inferenceMode;
}

QVariantList AppController::personsList() const
{
    return m_personsList;
}

QVariantList AppController::recentLogs() const
{
    return m_recentLogs;
}

void AppController::refreshDashboard()
{
    m_personsList = m_database.fetchPersons(100);
    m_recentLogs = m_database.fetchRecentLogs(50);
    syncEngineEmbeddings();
    m_database.pruneSyncedSnapshots(m_identity.snapshotsDirectory());
    emit dataChanged();
    emit syncStateChanged();
}

void AppController::toggleCamera()
{
    wakeScreen();
    if (m_camera.isRunning()) {
        m_camera.stop();
    } else {
        m_camera.start();
    }
}

void AppController::setCameraRunning(bool running)
{
    wakeScreen();
    if (running && !m_camera.isRunning()) {
        m_camera.start();
    } else if (!running && m_camera.isRunning()) {
        m_camera.stop();
    }
}

void AppController::setPreviewViewport(int width, int height, bool fillCrop)
{
    m_camera.setPreviewViewport(width, height, fillCrop);
}

void AppController::wakeScreen()
{
    m_camera.wakeFromSleep();
    setScreenOffState(false);
}

void AppController::sleepScreenNow()
{
    m_camera.enterSleepNow();
    setScreenOffState(true);
}

void AppController::reloadModels()
{
    m_engine.initialize(QString(), m_engine.threadLimit());
    syncEngineEmbeddings();
    m_camera.clearCooldownHold();
    emit stateChanged();
}

void AppController::syncNow()
{
    m_sync.syncNow();
}

void AppController::flushOutboxNow()
{
    m_sync.flushOutboxNow();
}

void AppController::requestPairing()
{
    m_sync.requestPairing();
}

void AppController::unpairAndReset()
{
    m_sync.unpairAndReset();
}

void AppController::simulateDoorOpen(bool open)
{
    m_door.simulateDoorSensor(open);
}

void AppController::triggerExitButton()
{
    m_door.triggerExitButton();
    if (m_exitButtonCooldownTimer.isValid() && m_exitButtonCooldownTimer.elapsed() < 2000) {
        return;
    }
    m_exitButtonCooldownTimer.restart();
    const qint64 nowSec = m_sync.calibratedNowSec();
    QVariantMap createdLog;
    if (m_database.recordOutboxLog(
            QString(),
            QStringLiteral("室内按钮出门"),
            QStringLiteral("OUT"),
            QStringLiteral("PASS"),
            QStringLiteral("EXIT_BUTTON"),
            1.0,
            0.0,
            nowSec,
            QString(),
            &createdLog)) {
        m_recentLogs = m_database.fetchRecentLogs(50);
        emit dataChanged();

        QJsonObject wsMsg;
        wsMsg[QStringLiteral("type")] = QStringLiteral("new_log");
        wsMsg[QStringLiteral("data")] = QJsonObject::fromVariantMap(createdLog);
        m_webServer.broadcastJson(wsMsg);

        if (m_sync.isHubOnline()) {
            m_sync.flushOutboxNow();
        }
    }
}

void AppController::remoteTestUnlock()
{
    wakeScreen();
    m_door.unlockDoor(3000, QStringLiteral("远程/调试开锁"));
}

void AppController::lockDoorNow()
{
    wakeScreen();
    m_door.lockDoor();
}

void AppController::onCameraAnalysisReady(bool faceFound,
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
                                          const QString &inferenceMode)
{
    Q_UNUSED(matchedPersonId);
    m_faceDetected = faceFound;
    m_faceCount = faceFound ? faceCount : 0;
    m_faceBoxes = faceFound ? normBoxes : QVariantList();
    m_faceNormX = normX;
    m_faceNormY = normY;
    m_faceNormW = normW;
    m_faceNormH = normH;
    m_latestInferenceMs = elapsedMs;
    m_inferenceMode = inferenceMode;

    if (livenessStatus == QStringLiteral("COOLDOWN_HOLD")) {
        emit analysisUpdated();
        return;
    }

    if (!faceFound) {
        if (++m_noFaceFrames >= 3) {
            resetLivenessTracker();
        }
        m_liveLivenessStatus = QStringLiteral("NONE");
        m_liveEventType = QStringLiteral("NONE");
        m_liveLivenessText = (inferenceMode == QStringLiteral("SLEEP_SCREEN"))
            ? QStringLiteral("已智能熄屏 · 停止识别")
            : ((inferenceMode == QStringLiteral("STANDBY"))
                ? QStringLiteral("待机休眠 · 等待人员靠近")
                : QStringLiteral("未检测到人脸"));
        m_liveLivenessScore = 0.0;
        m_liveMatchedName.clear();
        m_liveSimilarity = 0.0;
        emit analysisUpdated();
        return;
    }

    if (faceCount > 1) {
        resetLivenessTracker();
        m_liveLivenessStatus = QStringLiteral("MULTI_FACE");
        m_liveEventType = QStringLiteral("MULTI_FACE");
        m_liveLivenessText = qualityHint.isEmpty()
            ? QStringLiteral("检测到 %1 人同框 · 请单人通行").arg(faceCount)
            : qualityHint;
        m_liveLivenessScore = 0.0;
        m_liveMatchedName.clear();
        m_liveSimilarity = 0.0;
        emit analysisUpdated();
        return;
    }

    m_noFaceFrames = 0;
    const double cx = normX + normW * 0.5;
    const double cy = normY + normH * 0.5;
    if (m_hasLivenessEma
        && (std::abs(cx - m_lastFaceCx) > std::max(0.25, normW * 0.75)
            || std::abs(cy - m_lastFaceCy) > std::max(0.25, normH * 0.75))) {
        resetLivenessTracker();
    }
    m_lastFaceCx = cx;
    m_lastFaceCy = cy;

    if (!qualityOk) {
        m_liveLivenessStatus = QStringLiteral("QUALITY_WARN");
        m_liveEventType = QStringLiteral("QUALITY_WARN");
        m_liveLivenessText = qualityHint.isEmpty() ? QStringLiteral("请调整站位正对镜头") : qualityHint;
        m_liveLivenessScore = 0.0;
        m_liveMatchedName.clear();
        m_liveSimilarity = 0.0;
        emit analysisUpdated();
        return;
    }

    QString smoothedStatus = livenessStatus;
    double smoothedScore = livenessScore;

    if (livenessStatus != QStringLiteral("UNKNOWN")) {
        constexpr double kAlpha = 0.40;
        if (!m_hasLivenessEma) {
            m_emaPaper = paperScore;
            m_emaReal = realScore;
            m_emaScreen = screenScore;
            m_hasLivenessEma = true;
        } else {
            m_emaPaper = kAlpha * paperScore + (1.0 - kAlpha) * m_emaPaper;
            m_emaReal = kAlpha * realScore + (1.0 - kAlpha) * m_emaReal;
            m_emaScreen = kAlpha * screenScore + (1.0 - kAlpha) * m_emaScreen;
        }

        const double sum = m_emaPaper + m_emaReal + m_emaScreen;
        const double sPaper = sum > 0.0 ? (m_emaPaper / sum) : paperScore;
        const double sReal = sum > 0.0 ? (m_emaReal / sum) : realScore;
        const double sScreen = sum > 0.0 ? (m_emaScreen / sum) : screenScore;
        const double maxSpoof = std::max(sPaper, sScreen);
        const double spoofRealCeiling = std::min(0.45, m_livenessThreshold * 0.75);

        if (sReal >= m_livenessThreshold && sReal > maxSpoof) {
            smoothedStatus = QStringLiteral("REAL");
            smoothedScore = sReal;
            m_spoofStreak = 0;
            m_pendingSpoofType.clear();
        } else if (maxSpoof >= 0.60 && sReal < spoofRealCeiling) {
            const QString cand = (sPaper >= sScreen)
                ? QStringLiteral("PAPER_SPOOF")
                : QStringLiteral("SCREEN_SPOOF");
            if (cand == m_pendingSpoofType) {
                ++m_spoofStreak;
            } else {
                m_pendingSpoofType = cand;
                m_spoofStreak = 1;
            }
            if (m_spoofStreak >= 3) {
                smoothedStatus = cand;
                smoothedScore = maxSpoof;
            } else {
                smoothedStatus = QStringLiteral("UNCERTAIN");
                smoothedScore = sReal;
            }
        } else {
            smoothedStatus = QStringLiteral("UNCERTAIN");
            smoothedScore = sReal;
            m_spoofStreak = 0;
            m_pendingSpoofType.clear();
        }
    }

    m_liveLivenessStatus = smoothedStatus;
    m_liveLivenessScore = smoothedScore;

    const bool isReal = (smoothedStatus == QStringLiteral("REAL"));
    const bool hasMatched = isReal && !matchedPersonUuid.isEmpty();
    const qint64 nowSec = m_sync.calibratedNowSec();
    const QString passDirection = activeDirection();
    const QString dirLabel = (passDirection == QStringLiteral("OUT")) ? QStringLiteral("出门") : QStringLiteral("进门");

    QString eventType = QStringLiteral("STRANGER");
    bool allowOpen = false;
    int lateMinutes = -1;
    bool blockedByCurfewExit = false;
    if (hasMatched) {
        const bool withinValidity =
            (matchedValidFrom <= 0 || nowSec >= matchedValidFrom)
            && (matchedValidTo <= 0 || nowSec <= matchedValidTo);
        if (!withinValidity) {
            eventType = QStringLiteral("EXPIRED");
        } else if (!isWithinSchedule(matchedScheduleJson, nowSec)) {
            eventType = QStringLiteral("OUT_OF_SCHEDULE");
        } else {
            const int curfewLate = m_curfewEnabled
                ? calculateCurfewLateMinutes(m_curfewStart, m_curfewEnd, nowSec)
                : -1;
            const bool isStudent = matchedPersonType.isEmpty() || matchedPersonType == QStringLiteral("STUDENT");
            if (passDirection == QStringLiteral("IN") && curfewLate >= 0 && isStudent) {
                eventType = QStringLiteral("LATE_RETURN");
                lateMinutes = curfewLate;
                allowOpen = true;
            } else if (passDirection == QStringLiteral("OUT") && curfewLate >= 0 && m_curfewBlockExit && isStudent) {
                eventType = QStringLiteral("OUT_OF_SCHEDULE");
                blockedByCurfewExit = true;
                allowOpen = false;
            } else {
                eventType = QStringLiteral("PASS");
                allowOpen = true;
            }
        }
    }

    m_liveMatchedName = hasMatched ? matchedName : QString();
    m_liveSimilarity = hasMatched ? similarity : 0.0;

    if (smoothedStatus == QStringLiteral("PAPER_SPOOF")) {
        m_liveLivenessText = QStringLiteral("假体拦截: 纸质照片");
        eventType = QStringLiteral("SPOOF_BLOCKED");
    } else if (smoothedStatus == QStringLiteral("SCREEN_SPOOF")) {
        m_liveLivenessText = QStringLiteral("假体拦截: 屏幕翻拍");
        eventType = QStringLiteral("SPOOF_BLOCKED");
    } else if (smoothedStatus == QStringLiteral("UNCERTAIN")) {
        m_liveLivenessText = QStringLiteral("活体核验中...");
        eventType = QStringLiteral("UNCERTAIN");
    } else if (isReal) {
        if (eventType == QStringLiteral("LATE_RETURN")) {
            m_liveLivenessText = QStringLiteral("%1 · 晚归登记 (+%2分) 已开锁").arg(matchedName).arg(lateMinutes);
        } else if (eventType == QStringLiteral("PASS")) {
            m_liveLivenessText = QStringLiteral("%1 · %2放行已开锁").arg(matchedName, dirLabel);
        } else if (eventType == QStringLiteral("EXPIRED")) {
            m_liveLivenessText = QStringLiteral("%1 · 授权已过期").arg(matchedName);
        } else if (eventType == QStringLiteral("OUT_OF_SCHEDULE")) {
            m_liveLivenessText = blockedByCurfewExit
                ? QStringLiteral("%1 · 宵禁时段禁止外出").arg(matchedName)
                : QStringLiteral("%1 · 非允许通行时段").arg(matchedName);
        } else {
            m_liveLivenessText = QStringLiteral("活体真人 · 未授权人员");
        }
    } else {
        m_liveLivenessText = QStringLiteral("已检测到人脸");
    }
    m_liveEventType = eventType;

    emit analysisUpdated();

    const bool isConfirmedSpoof =
        (smoothedStatus == QStringLiteral("PAPER_SPOOF") || smoothedStatus == QStringLiteral("SCREEN_SPOOF"))
        && m_spoofStreak >= 3;
    if (!isReal && !isConfirmedSpoof) {
        return;
    }

    const QString logKey = isReal
        ? (hasMatched ? QStringLiteral("person:%1:%2").arg(matchedPersonUuid, eventType) : QStringLiteral("unknown_real"))
        : QStringLiteral("spoof:%1").arg(smoothedStatus);

    const qint64 cooldownMs = static_cast<qint64>(std::clamp(m_cooldownSec, 1, 60)) * 1000;
    if (hasMatched || isConfirmedSpoof) {
        m_camera.armCooldownHold(cx, cy, normW, normH, cooldownMs);
    }
    bool shouldLog = false;
    if (isConfirmedSpoof) {
        shouldLog = !m_spoofCooldownTimer.isValid() || m_spoofCooldownTimer.elapsed() >= cooldownMs;
    } else if (hasMatched) {
        shouldLog = (m_lastLoggedKey != logKey) || (m_logCooldownTimer.elapsed() >= cooldownMs);
    } else {
        shouldLog = m_logCooldownTimer.elapsed() >= std::max<qint64>(5000, cooldownMs);
    }

    if (shouldLog) {
        m_logCooldownTimer.restart();
        if (isConfirmedSpoof) {
            m_spoofCooldownTimer.restart();
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            m_recentSpoofMs.append(nowMs);
            while (!m_recentSpoofMs.isEmpty() && (nowMs - m_recentSpoofMs.first()) > 60000) {
                m_recentSpoofMs.removeFirst();
            }
            if (m_recentSpoofMs.size() >= 3 && (!m_spoofBurstAlertTimer.isValid() || m_spoofBurstAlertTimer.elapsed() >= 180000)) {
                m_spoofBurstAlertTimer.restart();
                QJsonObject detail;
                detail[QStringLiteral("spoof_count")] = static_cast<int>(m_recentSpoofMs.size());
                detail[QStringLiteral("window_sec")] = 60;
                detail[QStringLiteral("latest_type")] = smoothedStatus;
                detail[QStringLiteral("device_code")] = m_identity.credentials().deviceCode;
                m_database.recordOutboxAlert(
                    QStringLiteral("SPOOF_BURST"),
                    QStringLiteral("CRITICAL"),
                    QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                    nowSec);
                if (m_sync.isHubOnline()) {
                    m_sync.flushOutboxNow();
                }
            }
        }
        m_lastLoggedKey = logKey;

        if (allowOpen) {
            const QString unlockReason = (eventType == QStringLiteral("LATE_RETURN"))
                ? QStringLiteral("晚归放行: %1 (+%2分)").arg(matchedName).arg(lateMinutes)
                : QStringLiteral("%1放行: %2").arg(dirLabel, matchedName);
            m_door.unlockDoor(3000, unlockReason);
        }

        const QString displayName = hasMatched
            ? matchedName
            : (isReal ? QStringLiteral("未授权访客") : QStringLiteral("假体拦截"));

        QString snapshotPath;
        if (!allowOpen || eventType == QStringLiteral("LATE_RETURN")) {
            snapshotPath = saveSnapshotIfPossible(eventType);
        }

        if (eventType == QStringLiteral("LATE_RETURN")) {
            QJsonObject detail;
            detail[QStringLiteral("person_uuid")] = matchedPersonUuid;
            detail[QStringLiteral("person_name")] = matchedName;
            detail[QStringLiteral("direction")] = passDirection;
            detail[QStringLiteral("late_minutes")] = lateMinutes;
            detail[QStringLiteral("device_code")] = m_identity.credentials().deviceCode;
            m_database.recordOutboxAlert(
                QStringLiteral("LATE_RETURN"),
                QStringLiteral("WARN"),
                QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                nowSec);
        }

        QVariantMap createdLog;
        if (m_database.recordOutboxLog(
                hasMatched ? matchedPersonUuid : QString(),
                displayName,
                passDirection,
                eventType,
                smoothedStatus,
                smoothedScore,
                isReal ? similarity : 0.0,
                nowSec,
                snapshotPath,
                &createdLog)) {
            m_recentLogs = m_database.fetchRecentLogs(50);
            emit dataChanged();

            QJsonObject wsMsg;
            wsMsg[QStringLiteral("type")] = QStringLiteral("new_log");
            wsMsg[QStringLiteral("data")] = QJsonObject::fromVariantMap(createdLog);
            m_webServer.broadcastJson(wsMsg);

            if (m_sync.isHubOnline()) {
                m_sync.flushOutboxNow();
            }
        }
    }
}

void AppController::loadPersistedSettings()
{
    bool ok = false;
    if (const int fps = m_database.getStateValue(QStringLiteral("cfg_inference_fps_limit")).toInt(&ok); ok) {
        m_inferenceFpsLimit = std::clamp(fps, 1, 30);
    }
    if (const int threads = m_database.getStateValue(QStringLiteral("cfg_cpu_thread_limit")).toInt(&ok); ok) {
        m_engine.setThreadLimit(std::clamp(threads, 1, 6));
    }
    if (const double live = m_database.getStateValue(QStringLiteral("cfg_liveness_threshold")).toDouble(&ok); ok) {
        m_livenessThreshold = std::round(std::clamp(live, 0.20, 0.95) * 100.0) / 100.0;
    }
    if (const double match = m_database.getStateValue(QStringLiteral("cfg_match_threshold")).toDouble(&ok); ok) {
        m_matchThreshold = std::round(std::clamp(match, 0.20, 0.85) * 1000.0) / 1000.0;
    }
    if (const int cd = m_database.getStateValue(QStringLiteral("cfg_cooldown_sec")).toInt(&ok); ok) {
        m_cooldownSec = std::clamp(cd, 1, 60);
    }
    if (const int dto = m_database.getStateValue(QStringLiteral("cfg_door_open_timeout_sec")).toInt(&ok); ok) {
        m_doorOpenTimeoutSec = std::clamp(dto, 3, 120);
    }
    const QString savedDir = m_database.getStateValue(QStringLiteral("cfg_active_direction")).trimmed().toUpper();
    if (savedDir == QStringLiteral("IN") || savedDir == QStringLiteral("OUT")) {
        m_activeDirection = savedDir;
    }
    const QString savedCurfewEnabled = m_database.getStateValue(QStringLiteral("cfg_curfew_enabled"));
    if (!savedCurfewEnabled.isEmpty()) {
        m_curfewEnabled = (savedCurfewEnabled != QStringLiteral("0"));
    }
    const QString savedCurfewStart = m_database.getStateValue(QStringLiteral("cfg_curfew_start")).trimmed();
    int tmpMin = 0;
    if (parseHHmmMinutes(savedCurfewStart, tmpMin)) {
        m_curfewStart = savedCurfewStart;
    }
    const QString savedCurfewEnd = m_database.getStateValue(QStringLiteral("cfg_curfew_end")).trimmed();
    if (parseHHmmMinutes(savedCurfewEnd, tmpMin)) {
        m_curfewEnd = savedCurfewEnd;
    }
    const QString savedBlockExit = m_database.getStateValue(QStringLiteral("cfg_curfew_block_exit"));
    if (!savedBlockExit.isEmpty()) {
        m_curfewBlockExit = (savedBlockExit == QStringLiteral("1"));
    }
    const QString savedSmartSleep = m_database.getStateValue(QStringLiteral("cfg_smart_sleep_enabled"));
    if (!savedSmartSleep.isEmpty()) {
        m_smartSleepEnabled = (savedSmartSleep != QStringLiteral("0"));
    }
    if (const int delay = m_database.getStateValue(QStringLiteral("cfg_screen_off_delay_sec")).toInt(&ok); ok) {
        m_screenOffDelaySec = std::clamp(delay, 5, 300);
    }
    if (qEnvironmentVariableIsSet("FACESENTINEL_SCREEN_OFF_SEC")) {
        bool envOk = false;
        const int envSec = qEnvironmentVariableIntValue("FACESENTINEL_SCREEN_OFF_SEC", &envOk);
        if (envOk) {
            if (envSec <= 0) {
                m_smartSleepEnabled = false;
            } else {
                m_smartSleepEnabled = true;
                m_screenOffDelaySec = std::clamp(envSec, 5, 300);
            }
        }
    }

    m_camera.setInferenceFpsLimit(m_inferenceFpsLimit);
    m_camera.setMatchThreshold(m_matchThreshold);
    m_engine.setLivenessThreshold(m_livenessThreshold);
    m_door.setDoorOpenTimeoutSec(m_doorOpenTimeoutSec);
    applyCameraSleepPolicy();
}

void AppController::savePersistedSettings()
{
    m_database.setStateValue(QStringLiteral("cfg_inference_fps_limit"), QString::number(m_inferenceFpsLimit));
    m_database.setStateValue(QStringLiteral("cfg_cpu_thread_limit"), QString::number(m_engine.threadLimit()));
    m_database.setStateValue(QStringLiteral("cfg_liveness_threshold"), QString::number(m_livenessThreshold, 'f', 2));
    m_database.setStateValue(QStringLiteral("cfg_match_threshold"), QString::number(m_matchThreshold, 'f', 3));
    m_database.setStateValue(QStringLiteral("cfg_cooldown_sec"), QString::number(m_cooldownSec));
    m_database.setStateValue(QStringLiteral("cfg_door_open_timeout_sec"), QString::number(m_doorOpenTimeoutSec));
    m_database.setStateValue(QStringLiteral("cfg_active_direction"), m_activeDirection);
    m_database.setStateValue(QStringLiteral("cfg_curfew_enabled"), m_curfewEnabled ? QStringLiteral("1") : QStringLiteral("0"));
    m_database.setStateValue(QStringLiteral("cfg_curfew_start"), m_curfewStart);
    m_database.setStateValue(QStringLiteral("cfg_curfew_end"), m_curfewEnd);
    m_database.setStateValue(QStringLiteral("cfg_curfew_block_exit"), m_curfewBlockExit ? QStringLiteral("1") : QStringLiteral("0"));
    m_database.setStateValue(QStringLiteral("cfg_smart_sleep_enabled"), m_smartSleepEnabled ? QStringLiteral("1") : QStringLiteral("0"));
    m_database.setStateValue(QStringLiteral("cfg_screen_off_delay_sec"), QString::number(m_screenOffDelaySec));
}

void AppController::setScreenOffState(bool off)
{
    if (m_screenOff != off) {
        m_screenOff = off;
        emit screenOffChanged();
    }
#ifdef Q_OS_LINUX
    const QDir blDir(QStringLiteral("/sys/class/backlight"));
    const QStringList entries = blDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        const QByteArray path = blDir.filePath(entry + QStringLiteral("/bl_power")).toUtf8();
        const int fd = ::open(path.constData(), O_WRONLY);
        if (fd >= 0) {
            const char val = off ? '1' : '0';
            (void)::write(fd, &val, 1);
            ::close(fd);
        }
    }
#endif
}

void AppController::applyCameraSleepPolicy()
{
    m_camera.setScreenOffDelaySec(m_smartSleepEnabled ? m_screenOffDelaySec : 0);
}

void AppController::resetLivenessTracker()
{
    m_hasLivenessEma = false;
    m_emaPaper = 0.0;
    m_emaReal = 0.0;
    m_emaScreen = 0.0;
    m_lastFaceCx = 0.0;
    m_lastFaceCy = 0.0;
    m_noFaceFrames = 0;
    m_spoofStreak = 0;
    m_pendingSpoofType.clear();
}

void AppController::syncEngineEmbeddings()
{
    const QVariantList rows = m_database.fetchAllEmbeddings();
    std::vector<FaceEngine::StoredFace> list;
    list.reserve(static_cast<size_t>(rows.size()));
    for (const QVariant &v : rows) {
        const QVariantMap m = v.toMap();
        const cv::Mat feat = FaceEngine::bytesToFeature(m.value(QStringLiteral("vectorBlob")).toByteArray());
        if (feat.empty()) {
            continue;
        }
        FaceEngine::StoredFace item;
        item.personUuid = m.value(QStringLiteral("personUuid")).toString();
        item.name = m.value(QStringLiteral("name")).toString();
        item.employeeCode = m.value(QStringLiteral("personNo")).toString();
        item.personType = m.value(QStringLiteral("personType")).toString();
        item.department = m.value(QStringLiteral("roomNo")).toString();
        item.validFrom = m.value(QStringLiteral("validFrom")).toLongLong();
        item.validTo = m.value(QStringLiteral("validTo")).toLongLong();
        item.scheduleJson = m.value(QStringLiteral("scheduleJson")).toString();
        item.feature = feat;
        list.push_back(std::move(item));
    }
    m_engine.setDatabaseEmbeddings(std::move(list));
    m_camera.clearCooldownHold();
}

bool AppController::isWithinSchedule(const QString &scheduleJson, qint64 nowSec) const
{
    return isWithinDailySchedule(scheduleJson, nowSec);
}

QString AppController::saveSnapshotIfPossible(const QString &prefix)
{
    QByteArray jpeg;
    if (!m_camera.encodeLatestJpeg(jpeg, 82)) {
        return {};
    }
    const QString filename = QStringLiteral("%1_%2.jpg")
        .arg(prefix, QUuid::createUuid().toString(QUuid::WithoutBraces).left(12));
    const QString fullPath = QDir(m_identity.snapshotsDirectory()).filePath(filename);
    QFile f(fullPath);
    if (!f.open(QIODevice::WriteOnly)) {
        return {};
    }
    f.write(jpeg);
    return fullPath;
}
