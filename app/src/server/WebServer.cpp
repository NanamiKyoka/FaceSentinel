#include "WebServer.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif

#include "httplib.h"

#include "core/SystemMonitor.h"
#include "engine/CameraWorker.h"
#include "engine/FaceEngine.h"
#include "storage/DatabaseManager.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QWebSocket>
#include <QWebSocketServer>

#include <algorithm>
#include <chrono>
#include <thread>

namespace {

int envPort(const char *name, int fallback)
{
    bool ok = false;
    const int val = qEnvironmentVariableIntValue(name, &ok);
    return (ok && val > 0 && val <= 65535) ? val : fallback;
}

QByteArray jsonBytes(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

QByteArray jsonBytes(const QJsonArray &arr)
{
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);
}

} // namespace

WebServer::WebServer(DatabaseManager *database,
                     FaceEngine *engine,
                     SystemMonitor *monitor,
                     CameraWorker *camera,
                     QObject *controllerObject,
                     QObject *parent)
    : QObject(parent)
    , m_database(database)
    , m_engine(engine)
    , m_monitor(monitor)
    , m_camera(camera)
    , m_controllerObject(controllerObject)
{
    m_httpPort = static_cast<quint16>(envPort("FACESENTINEL_PORT", 8000));
    m_wsPort = static_cast<quint16>(envPort("FACESENTINEL_WS_PORT", 8001));
}

WebServer::~WebServer()
{
    stop();
}

bool WebServer::start(quint16 httpPort, quint16 wsPort)
{
    if (m_running.load()) {
        return true;
    }

    m_httpPort = static_cast<quint16>(envPort("FACESENTINEL_PORT", httpPort));
    m_wsPort = static_cast<quint16>(envPort("FACESENTINEL_WS_PORT", wsPort));
    m_stopping.store(false);

    m_wsServer = new QWebSocketServer(
        QStringLiteral("FaceSentinelWS"),
        QWebSocketServer::NonSecureMode,
        this);
    if (m_wsServer->listen(QHostAddress::Any, m_wsPort)) {
        connect(m_wsServer, &QWebSocketServer::newConnection, this, &WebServer::onNewWsConnection);
    } else {
        delete m_wsServer;
        m_wsServer = nullptr;
    }

    m_http = std::make_unique<httplib::Server>();
    setupRoutes();

    if (!m_http->bind_to_port("0.0.0.0", m_httpPort)) {
        m_http.reset();
        if (m_wsServer) {
            m_wsServer->close();
            delete m_wsServer;
            m_wsServer = nullptr;
        }
        return false;
    }

    m_running.store(true);
    m_httpFinished.store(false);
    m_httpThread = std::thread([this]() {
        m_http->listen_after_bind();
        m_httpFinished.store(true);
    });

    return true;
}

void WebServer::stop()
{
    if (!m_running.exchange(false)) {
        return;
    }

    m_stopping.store(true);
    if (m_http) {
        m_http->stop();
    }

    while (!m_httpFinished.load()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    if (m_httpThread.joinable()) {
        m_httpThread.join();
    }
    m_http.reset();

    for (QWebSocket *client : std::as_const(m_wsClients)) {
        client->close();
        client->deleteLater();
    }
    m_wsClients.clear();

    if (m_wsServer) {
        m_wsServer->close();
        delete m_wsServer;
        m_wsServer = nullptr;
    }
}

bool WebServer::isRunning() const
{
    return m_running.load();
}

quint16 WebServer::httpPort() const
{
    return m_httpPort;
}

quint16 WebServer::wsPort() const
{
    return m_wsPort;
}

QString WebServer::webDirectory() const
{
    return m_webDir;
}

void WebServer::broadcastJson(const QJsonObject &payload)
{
    if (m_wsClients.isEmpty()) {
        return;
    }
    const QString text = QString::fromUtf8(jsonBytes(payload));
    for (QWebSocket *client : std::as_const(m_wsClients)) {
        if (client && client->state() == QAbstractSocket::ConnectedState) {
            client->sendTextMessage(text);
        }
    }
}

void WebServer::onNewWsConnection()
{
    while (m_wsServer && m_wsServer->hasPendingConnections()) {
        QWebSocket *client = m_wsServer->nextPendingConnection();
        connect(client, &QWebSocket::disconnected, this, &WebServer::onWsDisconnected);
        m_wsClients.append(client);
    }
}

void WebServer::onWsDisconnected()
{
    auto *client = qobject_cast<QWebSocket *>(sender());
    if (client) {
        m_wsClients.removeAll(client);
        client->deleteLater();
    }
}

QString WebServer::resolveWebDirectory() const
{
    return QString();
}

void WebServer::setupRoutes()
{
    m_http->Get("/", [](const httplib::Request &, httplib::Response &res) {
        res.status = 200;
        res.set_content(
            "<!doctype html><html><body><h3>FaceSentinel Edge Diagnostics</h3>"
            "<p>Central management has moved to FaceSentinel Hub.</p>"
            "<p>Endpoints: /api/health, /api/stats, /api/snapshot.jpg, /api/stream</p></body></html>",
            "text/html; charset=utf-8");
    });

    m_http->Get("/api/health", [this](const httplib::Request &, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QJsonObject obj;
                obj[QStringLiteral("status")] = QStringLiteral("ok");
                obj[QStringLiteral("platform")] = m_monitor->platformLabel();
                obj[QStringLiteral("db_ready")] = m_database->isOpen();
                obj[QStringLiteral("db_path")] = m_database->databasePath();
                obj[QStringLiteral("engine")] = m_engine->statusSummary();
                obj[QStringLiteral("detector_ready")] = m_engine->isDetectorReady();
                obj[QStringLiteral("recognizer_ready")] = m_engine->isRecognizerReady();
                obj[QStringLiteral("camera_active")] = m_camera ? m_camera->isRunning() : false;
                obj[QStringLiteral("embeddings_loaded")] = m_engine->loadedEmbeddingCount();
                obj[QStringLiteral("last_sync_seq")] = m_database->lastSyncSeq();
                obj[QStringLiteral("outbox_pending")] = m_database->pendingOutboxCount();
                obj[QStringLiteral("paired")] = m_controllerObject->property("paired").toBool();
                obj[QStringLiteral("hub_online")] = m_controllerObject->property("hubOnline").toBool();
                obj[QStringLiteral("mqtt_connected")] = m_controllerObject->property("mqttConnected").toBool();
                obj[QStringLiteral("device_code")] = m_controllerObject->property("deviceCode").toString();
                obj[QStringLiteral("device_direction")] = m_controllerObject->property("deviceDirection").toString();
                obj[QStringLiteral("active_direction")] = m_controllerObject->property("activeDirection").toString();
                const double temp = m_monitor->cpuTempC();
                obj[QStringLiteral("cpu_temp_c")] = temp >= 0.0 ? QJsonValue(temp) : QJsonValue(QJsonValue::Null);
                body = jsonBytes(obj);
            },
            Qt::BlockingQueuedConnection);

        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Get("/api/stats", [this](const httplib::Request &, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QJsonObject obj;
                obj[QStringLiteral("person_count")] = m_database->personCount();
                obj[QStringLiteral("today_access_count")] = m_database->todayAccessCount();
                obj[QStringLiteral("spoof_blocked_count")] = m_database->spoofBlockedCount();
                obj[QStringLiteral("outbox_pending")] = m_database->pendingOutboxCount();
                obj[QStringLiteral("last_sync_seq")] = m_database->lastSyncSeq();
                obj[QStringLiteral("device_direction")] = m_controllerObject->property("deviceDirection").toString();
                obj[QStringLiteral("active_direction")] = m_controllerObject->property("activeDirection").toString();
                obj[QStringLiteral("face_count")] = m_controllerObject->property("faceCount").toInt();
                obj[QStringLiteral("inference_mode")] = m_controllerObject->property("inferenceMode").toString();
                obj[QStringLiteral("live_liveness_status")] = m_controllerObject->property("liveLivenessStatus").toString();
                obj[QStringLiteral("live_event_type")] = m_controllerObject->property("liveEventType").toString();
                obj[QStringLiteral("live_liveness_text")] = m_controllerObject->property("liveLivenessText").toString();
                obj[QStringLiteral("live_liveness_score")] = m_controllerObject->property("liveLivenessScore").toDouble();
                obj[QStringLiteral("live_matched_name")] = m_controllerObject->property("liveMatchedName").toString();
                obj[QStringLiteral("door_unlocked")] = m_controllerObject->property("doorUnlocked").toBool();
                obj[QStringLiteral("liveness_threshold")] = m_controllerObject->property("livenessThreshold").toDouble();
                obj[QStringLiteral("match_threshold")] = m_controllerObject->property("matchThreshold").toDouble();
                obj[QStringLiteral("cooldown_sec")] = m_controllerObject->property("cooldownSec").toInt();
                obj[QStringLiteral("curfew_enabled")] = m_controllerObject->property("curfewEnabled").toBool();
                obj[QStringLiteral("curfew_start")] = m_controllerObject->property("curfewStart").toString();
                obj[QStringLiteral("curfew_end")] = m_controllerObject->property("curfewEnd").toString();
                obj[QStringLiteral("curfew_block_exit")] = m_controllerObject->property("curfewBlockExit").toBool();
                const double temp = m_monitor->cpuTempC();
                obj[QStringLiteral("cpu_temp_c")] = temp >= 0.0 ? QJsonValue(temp) : QJsonValue(QJsonValue::Null);
                body = jsonBytes(obj);
            },
            Qt::BlockingQueuedConnection);

        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Get("/api/snapshot.jpg", [this](const httplib::Request &, httplib::Response &res) {
        if (m_stopping.load() || !m_camera) {
            res.status = 503;
            return;
        }
        QByteArray jpeg;
        if (!m_camera->encodeLatestJpeg(jpeg, 88)) {
            res.status = 503;
            res.set_content("{\"detail\":\"Camera frame unavailable\"}", "application/json; charset=utf-8");
            return;
        }
        res.set_header("Cache-Control", "no-store");
        res.set_content(jpeg.constData(), jpeg.size(), "image/jpeg");
    });

    m_http->Get("/api/stream", [this](const httplib::Request &, httplib::Response &res) {
        if (m_stopping.load() || !m_camera) {
            res.status = 503;
            return;
        }
        res.set_header("Cache-Control", "no-store");
        res.set_chunked_content_provider(
            "multipart/x-mixed-replace; boundary=frame",
            [this](size_t, httplib::DataSink &sink) {
                while (!m_stopping.load() && m_camera && m_camera->isRunning()) {
                    QByteArray jpeg;
                    if (m_camera->encodeLatestJpeg(jpeg, 85)) {
                        const std::string header =
                            "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: "
                            + std::to_string(jpeg.size()) + "\r\n\r\n";
                        if (!sink.write(header.data(), header.size())
                            || !sink.write(jpeg.constData(), static_cast<size_t>(jpeg.size()))
                            || !sink.write("\r\n", 2)) {
                            return false;
                        }
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                sink.done();
                return true;
            });
    });

    m_http->Get("/api/persons", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        int limit = 100;
        if (req.has_param("limit")) {
            bool ok = false;
            const int parsed = QString::fromStdString(req.get_param_value("limit")).toInt(&ok);
            if (ok && parsed > 0) {
                limit = std::min(parsed, 500);
            }
        }
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QJsonArray arr;
                const QVariantList rows = m_database->fetchPersons(limit);
                for (const QVariant &v : rows) {
                    const QVariantMap m = v.toMap();
                    QJsonObject obj;
                    obj[QStringLiteral("person_uuid")] = m.value(QStringLiteral("personUuid")).toString();
                    obj[QStringLiteral("person_no")] = m.value(QStringLiteral("employeeCode")).toString();
                    obj[QStringLiteral("name")] = m.value(QStringLiteral("name")).toString();
                    obj[QStringLiteral("person_type")] = m.value(QStringLiteral("personType")).toString();
                    obj[QStringLiteral("embedding_count")] = m.value(QStringLiteral("embeddingCount")).toInt();
                    arr.append(obj);
                }
                body = jsonBytes(arr);
            },
            Qt::BlockingQueuedConnection);
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Get("/api/logs", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        int limit = 50;
        if (req.has_param("limit")) {
            bool ok = false;
            const int parsed = QString::fromStdString(req.get_param_value("limit")).toInt(&ok);
            if (ok && parsed > 0) {
                limit = std::min(parsed, 500);
            }
        }
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QJsonArray arr;
                const QVariantList rows = m_database->fetchRecentLogs(limit);
                for (const QVariant &v : rows) {
                    const QVariantMap m = v.toMap();
                    QJsonObject obj;
                    obj[QStringLiteral("log_uuid")] = m.value(QStringLiteral("logUuid")).toString();
                    obj[QStringLiteral("person_name")] = m.value(QStringLiteral("personName")).toString();
                    obj[QStringLiteral("direction")] = m.value(QStringLiteral("direction")).toString();
                    obj[QStringLiteral("event_type")] = m.value(QStringLiteral("eventType")).toString();
                    obj[QStringLiteral("liveness_status")] = m.value(QStringLiteral("livenessStatus")).toString();
                    obj[QStringLiteral("liveness_score")] = m.value(QStringLiteral("livenessScore")).toDouble();
                    obj[QStringLiteral("similarity_score")] = m.value(QStringLiteral("similarityScore")).toDouble();
                    obj[QStringLiteral("sync_state")] = m.value(QStringLiteral("syncState")).toInt();
                    arr.append(obj);
                }
                body = jsonBytes(arr);
            },
            Qt::BlockingQueuedConnection);
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });
}
