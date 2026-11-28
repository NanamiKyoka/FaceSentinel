#include "AppController.h"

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

    connect(&m_sync, &EdgeSyncManager::stateChanged, this, &AppController::syncStateChanged);
    connect(&m_sync, &EdgeSyncManager::directoryUpdated, this, &AppController::refreshDashboard);
    connect(&m_sync, &EdgeSyncManager::outboxFlushed, this, &AppController::refreshDashboard);
    connect(&m_sync, &EdgeSyncManager::remoteOpenDoorRequested, &m_door, &DoorController::unlockDoor);
    connect(&m_sync, &EdgeSyncManager::remoteConfigUpdateRequested, this, [this](const QJsonObject &params) {
        if (params.contains(QStringLiteral("inference_fps_limit"))) {
            setInferenceFpsLimit(params.value(QStringLiteral("inference_fps_limit")).toInt(m_inferenceFpsLimit));
        }
        if (params.contains(QStringLiteral("cpu_thread_limit"))) {
            setCpuThreadLimit(params.value(QStringLiteral("cpu_thread_limit")).toInt(cpuThreadLimit()));
        }
        if (params.contains(QStringLiteral("match_threshold"))) {
            m_camera.setMatchThreshold(params.value(QStringLiteral("match_threshold")).toDouble(0.363));
        }
        if (params.contains(QStringLiteral("door_open_timeout_sec"))) {
            m_door.setDoorOpenTimeoutSec(params.value(QStringLiteral("door_open_timeout_sec")).toInt(10));
        }
    });

    connect(&m_camera, &CameraWorker::runningChanged, this, [this](bool running) {
        m_cameraActive = running;
        if (!running) {
            m_faceDetected = false;
            m_liveLivenessStatus = QStringLiteral("NONE");
            m_liveLivenessText = QStringLiteral("等待识别");
            m_liveLivenessScore = 0.0;
            m_liveMatchedName.clear();
            m_liveSimilarity = 0.0;
            resetLivenessTracker();
            emit analysisUpdated();
        }
        emit cameraStateChanged();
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
    m_camera.setInferenceFpsLimit(m_inferenceFpsLimit);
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
    if (m_camera.isRunning()) {
        m_camera.stop();
    } else {
        m_camera.start();
    }
}

void AppController::reloadModels()
{
    m_engine.initialize(QString(), m_engine.threadLimit());
    syncEngineEmbeddings();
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
}

void AppController::remoteTestUnlock()
{
    m_door.unlockDoor(3000, QStringLiteral("本机管理员调试开锁"));
}

void AppController::onCameraAnalysisReady(bool faceFound,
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
                                          const QString &matchedPersonUuid,
                                          const QString &matchedName,
                                          qint64 matchedValidFrom,
                                          qint64 matchedValidTo,
                                          const QString &matchedScheduleJson,
                                          double similarity,
                                          double elapsedMs)
{
    Q_UNUSED(matchedPersonId);
    m_faceDetected = faceFound;
    m_faceNormX = normX;
    m_faceNormY = normY;
    m_faceNormW = normW;
    m_faceNormH = normH;
    m_latestInferenceMs = elapsedMs;

    if (!faceFound) {
        if (++m_noFaceFrames >= 3) {
            resetLivenessTracker();
        }
        m_liveLivenessStatus = QStringLiteral("NONE");
        m_liveLivenessText = QStringLiteral("未检测到人脸");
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

        if (sReal >= 0.50 && sReal > maxSpoof) {
            smoothedStatus = QStringLiteral("REAL");
            smoothedScore = sReal;
            m_spoofStreak = 0;
            m_pendingSpoofType.clear();
        } else if (maxSpoof >= 0.60 && sReal < 0.38) {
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

    QString eventType = QStringLiteral("STRANGER");
    bool allowOpen = false;
    if (hasMatched) {
        const bool withinValidity =
            (matchedValidFrom <= 0 || nowSec >= matchedValidFrom)
            && (matchedValidTo <= 0 || nowSec <= matchedValidTo);
        if (!withinValidity) {
            eventType = QStringLiteral("EXPIRED");
        } else if (!isWithinSchedule(matchedScheduleJson, nowSec)) {
            eventType = QStringLiteral("OUT_OF_SCHEDULE");
        } else {
            eventType = QStringLiteral("PASS");
            allowOpen = true;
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
    } else if (isReal) {
        if (eventType == QStringLiteral("PASS")) {
            m_liveLivenessText = QStringLiteral("%1 · 验证通过已开锁").arg(matchedName);
        } else if (eventType == QStringLiteral("EXPIRED")) {
            m_liveLivenessText = QStringLiteral("%1 · 授权已过期").arg(matchedName);
        } else if (eventType == QStringLiteral("OUT_OF_SCHEDULE")) {
            m_liveLivenessText = QStringLiteral("%1 · 非允许通行时段").arg(matchedName);
        } else {
            m_liveLivenessText = QStringLiteral("活体真人 · 未授权人员");
        }
    } else {
        m_liveLivenessText = QStringLiteral("已检测到人脸");
    }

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

    bool shouldLog = false;
    if (isConfirmedSpoof) {
        shouldLog = !m_spoofCooldownTimer.isValid() || m_spoofCooldownTimer.elapsed() >= 4000;
    } else if (hasMatched) {
        shouldLog = (m_lastLoggedKey != logKey) || (m_logCooldownTimer.elapsed() >= 4000);
    } else {
        shouldLog = m_logCooldownTimer.elapsed() >= 5000;
    }

    if (shouldLog) {
        m_logCooldownTimer.restart();
        if (isConfirmedSpoof) {
            m_spoofCooldownTimer.restart();
        }
        m_lastLoggedKey = logKey;

        if (allowOpen) {
            m_door.unlockDoor(3000, QStringLiteral("人脸放行: %1").arg(matchedName));
        }

        const QString displayName = hasMatched
            ? matchedName
            : (isReal ? QStringLiteral("未授权访客") : QStringLiteral("假体拦截"));

        QString snapshotPath;
        if (!allowOpen) {
            snapshotPath = saveSnapshotIfPossible(eventType);
        }

        QVariantMap createdLog;
        if (m_database.recordOutboxLog(
                hasMatched ? matchedPersonUuid : QString(),
                displayName,
                deviceDirection(),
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
}

bool AppController::isWithinSchedule(const QString &scheduleJson, qint64 nowSec) const
{
    if (scheduleJson.isEmpty() || scheduleJson == QStringLiteral("{}")) {
        return true;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(scheduleJson.toUtf8());
    if (!doc.isObject()) {
        return true;
    }
    const QJsonObject obj = doc.object();
    const QString startStr = obj.value(QStringLiteral("start")).toString();
    const QString endStr = obj.value(QStringLiteral("end")).toString();
    if (startStr.isEmpty() || endStr.isEmpty()) {
        return true;
    }
    const QTime startTime = QTime::fromString(startStr, QStringLiteral("HH:mm"));
    const QTime endTime = QTime::fromString(endStr, QStringLiteral("HH:mm"));
    if (!startTime.isValid() || !endTime.isValid()) {
        return true;
    }
    const QTime cur = QDateTime::fromSecsSinceEpoch(nowSec).time();
    if (startTime <= endTime) {
        return cur >= startTime && cur <= endTime;
    }
    return cur >= startTime || cur <= endTime;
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
