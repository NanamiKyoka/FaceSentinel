#include "AppController.h"

#include <QCoreApplication>
#include <QJsonObject>

#include <algorithm>

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_webServer(&m_database, &m_engine, &m_monitor, this, this)
{
    connect(&m_monitor, &SystemMonitor::metricsUpdated, this, &AppController::telemetryChanged);
    connect(&m_webServer, &WebServer::databaseMutated, this, &AppController::refreshDashboard);

    if (auto *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, &AppController::shutdown);
    }

    m_monitor.start(2000);
    m_database.initialize();
    m_engine.initialize(QString(), 2);
    m_webServer.start();
    refreshDashboard();
}

AppController::~AppController()
{
    shutdown();
}

void AppController::shutdown()
{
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
    emit dataChanged();
}

void AppController::toggleCamera()
{
    m_cameraActive = !m_cameraActive;
    emit cameraStateChanged();
}

void AppController::reloadModels()
{
    m_engine.initialize(QString(), m_engine.threadLimit());
    emit stateChanged();
}

bool AppController::enrollPerson(const QString &name,
                                 const QString &employeeCode,
                                 const QString &department)
{
    if (!m_database.addPerson(name, employeeCode, department)) {
        return false;
    }
    refreshDashboard();
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("persons_changed");
    m_webServer.broadcastJson(msg);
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
