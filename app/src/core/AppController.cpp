#include "AppController.h"

#include <QCoreApplication>
#include <QJsonObject>

#include <algorithm>
#include <vector>

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_camera(&m_engine, this)
    , m_webServer(&m_database, &m_engine, &m_monitor, &m_camera, this, this)
    , m_cameraStatusText(QStringLiteral("摄像头待机中"))
{
    connect(&m_monitor, &SystemMonitor::metricsUpdated, this, &AppController::telemetryChanged);
    connect(&m_webServer, &WebServer::databaseMutated, this, &AppController::refreshDashboard);

    connect(&m_camera, &CameraWorker::runningChanged, this, [this](bool running) {
        m_cameraActive = running;
        if (!running) {
            m_faceDetected = false;
            m_liveLivenessStatus = QStringLiteral("NONE");
            m_liveLivenessText = QStringLiteral("等待识别");
            m_liveMatchedName.clear();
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
    m_database.initialize();
    m_engine.initialize(QString(), 2);
    m_camera.setInferenceFpsLimit(m_inferenceFpsLimit);
    m_webServer.start();
    refreshDashboard();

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
    m_camera.stop();
    m_webServer.stop();
}

QString AppController::appVersion() const
{
    return QStringLiteral("0.1.0");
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

QString AppController::lastEnrollMessage() const
{
    return m_lastEnrollMessage;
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
    emit dataChanged();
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

bool AppController::enrollPerson(const QString &name,
                                 const QString &employeeCode,
                                 const QString &department)
{
    if (!m_database.addPerson(name, employeeCode, department)) {
        setEnrollMessage(QStringLiteral("建档失败，请检查姓名或数据库状态"));
        return false;
    }
    refreshDashboard();
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("persons_changed");
    m_webServer.broadcastJson(msg);
    setEnrollMessage(QStringLiteral("已建档 (未采集人脸): %1").arg(name.trimmed()));
    return true;
}

bool AppController::enrollPersonWithFace(const QString &name,
                                         const QString &employeeCode,
                                         const QString &department)
{
    const QString trimmedName = name.trimmed();
    if (trimmedName.isEmpty()) {
        setEnrollMessage(QStringLiteral("请先输入人员姓名"));
        return false;
    }

    cv::Mat frameBgr;
    if (!m_camera.latestFrameCopy(frameBgr)) {
        setEnrollMessage(QStringLiteral("请先启动实时摄像头并等待画面就绪"));
        return false;
    }

    const FaceEngine::AnalysisResult res = m_engine.analyzeFrame(frameBgr, false);
    if (!res.faceFound) {
        setEnrollMessage(QStringLiteral("未检测到清晰人脸，请正对摄像头"));
        return false;
    }

    if (m_engine.isLivenessReady() && !res.liveness.isReal()) {
        setEnrollMessage(QStringLiteral("检测到非活体假体攻击，已拒绝入库"));
        QVariantMap spoofLog;
        m_database.recordAccessLog(
            0,
            QStringLiteral("入库拦截(%1)").arg(trimmedName),
            res.liveness.statusCode(),
            res.liveness.bestConfidence(),
            0.0,
            QString(),
            &spoofLog);
        refreshDashboard();
        QJsonObject wsMsg;
        wsMsg[QStringLiteral("type")] = QStringLiteral("new_log");
        wsMsg[QStringLiteral("data")] = QJsonObject::fromVariantMap(spoofLog);
        m_webServer.broadcastJson(wsMsg);
        return false;
    }

    cv::Mat feature;
    if (!m_engine.extractFeature(frameBgr, res.faceRow, feature)) {
        setEnrollMessage(QStringLiteral("SFace 模型未就绪，无法提取特征"));
        return false;
    }

    QVariantMap personRecord;
    if (!m_database.addPerson(trimmedName, employeeCode, department, QStringLiteral("member"), &personRecord)) {
        setEnrollMessage(QStringLiteral("人员建档写入数据库失败"));
        return false;
    }

    const int personId = personRecord.value(QStringLiteral("id")).toInt();
    const QByteArray blob = FaceEngine::featureToBytes(feature);
    if (!m_database.saveEmbedding(personId, blob)) {
        setEnrollMessage(QStringLiteral("特征向量保存失败"));
        return false;
    }

    refreshDashboard();
    QJsonObject wsMsg;
    wsMsg[QStringLiteral("type")] = QStringLiteral("persons_changed");
    m_webServer.broadcastJson(wsMsg);
    setEnrollMessage(QStringLiteral("已建档并提取活体人脸特征: %1").arg(trimmedName));
    return true;
}

bool AppController::removePerson(int personId)
{
    if (!m_database.deletePerson(personId)) {
        return false;
    }
    refreshDashboard();
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("persons_changed");
    m_webServer.broadcastJson(msg);
    return true;
}

void AppController::onCameraAnalysisReady(bool faceFound,
                                          double normX,
                                          double normY,
                                          double normW,
                                          double normH,
                                          const QString &livenessStatus,
                                          double livenessScore,
                                          int matchedPersonId,
                                          const QString &matchedName,
                                          double similarity,
                                          double elapsedMs)
{
    m_faceDetected = faceFound;
    m_faceNormX = normX;
    m_faceNormY = normY;
    m_faceNormW = normW;
    m_faceNormH = normH;
    m_liveLivenessStatus = livenessStatus;
    m_liveLivenessScore = livenessScore;
    m_liveMatchedName = matchedName;
    m_liveSimilarity = similarity;
    m_latestInferenceMs = elapsedMs;

    if (!faceFound) {
        m_liveLivenessText = QStringLiteral("未检测到人脸");
        emit analysisUpdated();
        return;
    }

    if (livenessStatus == QStringLiteral("PAPER_SPOOF")) {
        m_liveLivenessText = QStringLiteral("假体拦截: 纸质照片");
    } else if (livenessStatus == QStringLiteral("SCREEN_SPOOF")) {
        m_liveLivenessText = QStringLiteral("假体拦截: 屏幕翻拍");
    } else if (livenessStatus == QStringLiteral("REAL")) {
        m_liveLivenessText = matchedPersonId > 0
            ? QStringLiteral("%1 · 真人验证通过").arg(matchedName)
            : QStringLiteral("活体真人 · 未入库人员");
    } else {
        m_liveLivenessText = QStringLiteral("已检测到人脸");
    }

    emit analysisUpdated();

    const QString logKey = (livenessStatus == QStringLiteral("REAL"))
        ? (matchedPersonId > 0 ? QStringLiteral("person:%1").arg(matchedPersonId) : QStringLiteral("unknown_real"))
        : QStringLiteral("spoof:%1").arg(livenessStatus);

    if (m_logCooldownTimer.elapsed() >= 3000 || m_lastLoggedKey != logKey) {
        m_logCooldownTimer.restart();
        m_lastLoggedKey = logKey;

        const QString displayName = matchedPersonId > 0
            ? matchedName
            : (livenessStatus == QStringLiteral("REAL") ? QStringLiteral("未入库访客") : QStringLiteral("假体拦截"));

        QVariantMap createdLog;
        if (m_database.recordAccessLog(
                matchedPersonId,
                displayName,
                livenessStatus,
                livenessScore,
                similarity,
                QString(),
                &createdLog)) {
            m_recentLogs = m_database.fetchRecentLogs(50);
            emit dataChanged();

            QJsonObject wsMsg;
            wsMsg[QStringLiteral("type")] = QStringLiteral("new_log");
            wsMsg[QStringLiteral("data")] = QJsonObject::fromVariantMap(createdLog);
            m_webServer.broadcastJson(wsMsg);
        }
    }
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
        item.personId = m.value(QStringLiteral("personId")).toInt();
        item.name = m.value(QStringLiteral("name")).toString();
        item.employeeCode = m.value(QStringLiteral("employeeCode")).toString();
        item.department = m.value(QStringLiteral("department")).toString();
        item.feature = feat;
        list.push_back(std::move(item));
    }
    m_engine.setDatabaseEmbeddings(std::move(list));
}

void AppController::setEnrollMessage(const QString &msg)
{
    if (m_lastEnrollMessage == msg) {
        return;
    }
    m_lastEnrollMessage = msg;
    emit enrollMessageChanged();
}
