#include "WebServer.h"
#include "EdgeWebPage.h"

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
#include <QCryptographicHash>
#include <QDateTime>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QMetaObject>
#include <QRandomGenerator>
#include <QUuid>
#include <QWebSocket>
#include <QWebSocketServer>

#include <opencv2/imgcodecs.hpp>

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
    const QByteArray envSecret = qgetenv("FACESENTINEL_WEB_SECRET");
    if (envSecret.size() >= 32) {
        m_authSecret = envSecret;
    } else {
        if (!envSecret.isEmpty()) {
            qWarning() << "[WebServer] FACESENTINEL_WEB_SECRET is shorter than 32 bytes; generating random runtime secret";
        }
        QByteArray raw(32, Qt::Uninitialized);
        auto *rng = QRandomGenerator::global();
        for (int i = 0; i < 8; ++i) {
            const quint32 v = rng->generate();
            memcpy(raw.data() + i * 4, &v, sizeof(v));
        }
        m_authSecret = raw.toHex();
    }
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

    if (qEnvironmentVariableIntValue("FACESENTINEL_WEB_STRICT") == 1) {
        const QString adminPass = qEnvironmentVariable("FACESENTINEL_WEB_ADMIN_PASS", QStringLiteral("facesentinel123"));
        const QString guardPass = qEnvironmentVariable("FACESENTINEL_WEB_GUARD_PASS", QStringLiteral("guard123"));
        if (adminPass == QStringLiteral("facesentinel123") || guardPass == QStringLiteral("guard123")
            || adminPass.size() < 8 || guardPass.size() < 8) {
            qWarning() << "[WebServer] FACESENTINEL_WEB_STRICT=1 requires non-default FACESENTINEL_WEB_ADMIN_PASS and FACESENTINEL_WEB_GUARD_PASS (>= 8 chars)";
            return false;
        }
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
    m_http->set_default_headers({
        {"X-Content-Type-Options", "nosniff"},
        {"X-Frame-Options", "SAMEORIGIN"},
        {"Referrer-Policy", "strict-origin-when-cross-origin"}
    });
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

QByteArray WebServer::signToken(const QString &username, const QString &role) const
{
    QJsonObject claims;
    claims[QStringLiteral("u")] = username;
    claims[QStringLiteral("r")] = role;
    claims[QStringLiteral("exp")] = QDateTime::currentSecsSinceEpoch() + 86400;
    const QByteArray payload = QJsonDocument(claims).toJson(QJsonDocument::Compact)
                                   .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const QByteArray sig = QMessageAuthenticationCode::hash(payload, m_authSecret, QCryptographicHash::Sha256)
                               .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return payload + "." + sig;
}

bool WebServer::verifyAuth(const QString &authHeader,
                           const QString &queryToken,
                           bool requireAdmin,
                           QString *outUser,
                           QString *outRole,
                           int *outStatus,
                           QString *outErr) const
{
    QString token;
    if (authHeader.startsWith(QStringLiteral("Bearer "), Qt::CaseInsensitive)) {
        token = authHeader.mid(7).trimmed();
    } else if (!queryToken.trimmed().isEmpty()) {
        token = queryToken.trimmed();
    }
    const QList<QByteArray> parts = token.toUtf8().split('.');
    if (parts.size() != 2 || parts[0].isEmpty() || parts[1].isEmpty()) {
        if (outStatus) *outStatus = 401;
        if (outErr) *outErr = QStringLiteral("未登录或凭证缺失");
        return false;
    }
    const QByteArray expectedSig = QMessageAuthenticationCode::hash(parts[0], m_authSecret, QCryptographicHash::Sha256)
                                       .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    if (parts[1] != expectedSig) {
        if (outStatus) *outStatus = 401;
        if (outErr) *outErr = QStringLiteral("登录凭证无效");
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromBase64(parts[0], QByteArray::Base64UrlEncoding));
    if (!doc.isObject()) {
        if (outStatus) *outStatus = 401;
        if (outErr) *outErr = QStringLiteral("凭证解析失败");
        return false;
    }
    const QJsonObject obj = doc.object();
    const qint64 exp = obj.value(QStringLiteral("exp")).toInteger(0);
    if (exp <= QDateTime::currentSecsSinceEpoch()) {
        if (outStatus) *outStatus = 401;
        if (outErr) *outErr = QStringLiteral("登录已过期，请重新登录");
        return false;
    }
    const QString user = obj.value(QStringLiteral("u")).toString();
    const QString role = obj.value(QStringLiteral("r")).toString();
    if (requireAdmin && role != QStringLiteral("ADMIN")) {
        if (outStatus) *outStatus = 403;
        if (outErr) *outErr = QStringLiteral("权限不足：仅管理员可执行此操作");
        return false;
    }
    if (outUser) *outUser = user;
    if (outRole) *outRole = role;
    return true;
}

void WebServer::setupRoutes()
{
    m_http->Get("/", [](const httplib::Request &, httplib::Response &res) {
        res.status = 200;
        res.set_content(edgeWebHtml(), "text/html; charset=utf-8");
    });

    m_http->Post("/api/auth/login", [this](const httplib::Request &req, httplib::Response &res) {
        const QJsonObject body = QJsonDocument::fromJson(QByteArray::fromStdString(req.body)).object();
        const QString username = body.value(QStringLiteral("username")).toString().trimmed();
        const QString password = body.value(QStringLiteral("password")).toString();
        const QString adminPass = qEnvironmentVariable("FACESENTINEL_WEB_ADMIN_PASS", QStringLiteral("facesentinel123"));
        const QString guardPass = qEnvironmentVariable("FACESENTINEL_WEB_GUARD_PASS", QStringLiteral("guard123"));

        QString role;
        if (username == QStringLiteral("admin") && password == adminPass) {
            role = QStringLiteral("ADMIN");
        } else if (username == QStringLiteral("guard") && password == guardPass) {
            role = QStringLiteral("GUARD");
        } else {
            res.status = 401;
            res.set_content("{\"detail\":\"账号或密码错误\"}", "application/json; charset=utf-8");
            return;
        }

        QJsonObject out;
        out[QStringLiteral("token")] = QString::fromUtf8(signToken(username, role));
        out[QStringLiteral("username")] = username;
        out[QStringLiteral("role")] = role;
        res.set_content(jsonBytes(out).constData(), jsonBytes(out).size(), "application/json; charset=utf-8");
    });

    m_http->Get("/api/auth/me", [this](const httplib::Request &req, httplib::Response &res) {
        QString user, role, err;
        int status = 401;
        const QString auth = QString::fromStdString(req.get_header_value("Authorization"));
        const QString qtok = req.has_param("token") ? QString::fromStdString(req.get_param_value("token")) : QString();
        if (!verifyAuth(auth, qtok, false, &user, &role, &status, &err)) {
            res.status = status;
            QJsonObject e;
            e[QStringLiteral("detail")] = err;
            const QByteArray b = jsonBytes(e);
            res.set_content(b.constData(), b.size(), "application/json; charset=utf-8");
            return;
        }
        QJsonObject out;
        out[QStringLiteral("username")] = user;
        out[QStringLiteral("role")] = role;
        const QByteArray b = jsonBytes(out);
        res.set_content(b.constData(), b.size(), "application/json; charset=utf-8");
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
                obj[QStringLiteral("can_switch_direction")] = m_controllerObject->property("canSwitchDirection").toBool();
                obj[QStringLiteral("camera_active")] = m_camera ? m_camera->isRunning() : false;
                obj[QStringLiteral("screen_off")] = m_controllerObject->property("screenOff").toBool();
                obj[QStringLiteral("smart_sleep_enabled")] = m_controllerObject->property("smartSleepEnabled").toBool();
                obj[QStringLiteral("screen_off_delay_sec")] = m_controllerObject->property("screenOffDelaySec").toInt();
                obj[QStringLiteral("face_count")] = m_controllerObject->property("faceCount").toInt();
                obj[QStringLiteral("inference_mode")] = m_controllerObject->property("inferenceMode").toString();
                obj[QStringLiteral("live_liveness_status")] = m_controllerObject->property("liveLivenessStatus").toString();
                obj[QStringLiteral("live_event_type")] = m_controllerObject->property("liveEventType").toString();
                obj[QStringLiteral("live_liveness_text")] = m_controllerObject->property("liveLivenessText").toString();
                obj[QStringLiteral("live_liveness_score")] = m_controllerObject->property("liveLivenessScore").toDouble();
                obj[QStringLiteral("live_matched_name")] = m_controllerObject->property("liveMatchedName").toString();
                obj[QStringLiteral("live_similarity")] = m_controllerObject->property("liveSimilarity").toDouble();
                obj[QStringLiteral("door_unlocked")] = m_controllerObject->property("doorUnlocked").toBool();
                obj[QStringLiteral("door_open")] = m_controllerObject->property("doorOpen").toBool();
                obj[QStringLiteral("door_alarm_active")] = m_controllerObject->property("doorAlarmActive").toBool();
                obj[QStringLiteral("door_status_text")] = m_controllerObject->property("doorStatusText").toString();
                obj[QStringLiteral("liveness_threshold")] = m_controllerObject->property("livenessThreshold").toDouble();
                obj[QStringLiteral("match_threshold")] = m_controllerObject->property("matchThreshold").toDouble();
                obj[QStringLiteral("cooldown_sec")] = m_controllerObject->property("cooldownSec").toInt();
                obj[QStringLiteral("inference_fps_limit")] = m_controllerObject->property("inferenceFpsLimit").toInt();
                obj[QStringLiteral("cpu_thread_limit")] = m_controllerObject->property("cpuThreadLimit").toInt();
                obj[QStringLiteral("paired")] = m_controllerObject->property("paired").toBool();
                obj[QStringLiteral("hub_online")] = m_controllerObject->property("hubOnline").toBool();
                obj[QStringLiteral("device_code")] = m_controllerObject->property("deviceCode").toString();
                obj[QStringLiteral("pairing_code")] = m_controllerObject->property("pairingCode").toString();
                obj[QStringLiteral("sync_status_text")] = m_controllerObject->property("syncStatusText").toString();
                obj[QStringLiteral("hub_url")] = m_controllerObject->property("hubUrl").toString();
                obj[QStringLiteral("mqtt_broker")] = m_controllerObject->property("mqttBroker").toString();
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

    auto handleControl = [this](const httplib::Request &req, httplib::Response &res, bool requireAdmin, auto &&fn) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        QString user, role, err;
        int status = 401;
        const QString auth = QString::fromStdString(req.get_header_value("Authorization"));
        if (!verifyAuth(auth, QString(), requireAdmin, &user, &role, &status, &err)) {
            res.status = status;
            QJsonObject e;
            e[QStringLiteral("detail")] = err;
            const QByteArray b = jsonBytes(e);
            res.set_content(b.constData(), b.size(), "application/json; charset=utf-8");
            return;
        }
        const QJsonObject payload = QJsonDocument::fromJson(QByteArray::fromStdString(req.body)).object();
        QByteArray outBytes;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QJsonObject reply = fn(payload, user, role);
                outBytes = jsonBytes(reply);
            },
            Qt::BlockingQueuedConnection);
        res.set_content(outBytes.constData(), outBytes.size(), "application/json; charset=utf-8");
    };

    m_http->Post("/api/control/unlock", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, false, [this](const QJsonObject &, const QString &user, const QString &) {
            QMetaObject::invokeMethod(m_controllerObject, "remoteTestUnlock", Qt::DirectConnection);
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = QStringLiteral("门禁已临时开锁 (%1)").arg(user);
            return o;
        });
    });

    m_http->Post("/api/control/lock", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, false, [this](const QJsonObject &, const QString &user, const QString &) {
            QMetaObject::invokeMethod(m_controllerObject, "lockDoorNow", Qt::DirectConnection);
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = QStringLiteral("门禁已立即上锁 (%1)").arg(user);
            return o;
        });
    });

    m_http->Post("/api/control/exit-button", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, false, [this](const QJsonObject &, const QString &, const QString &) {
            QMetaObject::invokeMethod(m_controllerObject, "triggerExitButton", Qt::DirectConnection);
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = QStringLiteral("已触发室内出门按钮");
            return o;
        });
    });

    m_http->Post("/api/control/direction", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, false, [this](const QJsonObject &p, const QString &, const QString &) {
            const QString dir = p.value(QStringLiteral("direction")).toString(QStringLiteral("IN")).trimmed().toUpper();
            QMetaObject::invokeMethod(m_controllerObject, "wakeScreen", Qt::DirectConnection);
            m_controllerObject->setProperty("activeDirection", dir == QStringLiteral("OUT") ? QStringLiteral("OUT") : QStringLiteral("IN"));
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = QStringLiteral("通道方向已切换为 %1").arg(m_controllerObject->property("activeDirection").toString());
            return o;
        });
    });

    m_http->Post("/api/control/screen", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, false, [this](const QJsonObject &p, const QString &, const QString &) {
            const bool sleep = p.value(QStringLiteral("sleep")).toBool(false);
            QMetaObject::invokeMethod(m_controllerObject, sleep ? "sleepScreenNow" : "wakeScreen", Qt::DirectConnection);
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = sleep ? QStringLiteral("屏幕已熄屏待机") : QStringLiteral("屏幕已唤醒");
            return o;
        });
    });

    m_http->Post("/api/control/door-sensor", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, true, [this](const QJsonObject &p, const QString &, const QString &) {
            const bool open = p.value(QStringLiteral("open")).toBool(true);
            QMetaObject::invokeMethod(m_controllerObject, "simulateDoorOpen", Qt::DirectConnection, Q_ARG(bool, open));
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = open ? QStringLiteral("已模拟门磁打开") : QStringLiteral("已模拟门磁闭合");
            return o;
        });
    });

    m_http->Post("/api/control/camera", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, true, [this](const QJsonObject &p, const QString &, const QString &) {
            const bool running = p.value(QStringLiteral("running")).toBool(true);
            QMetaObject::invokeMethod(m_controllerObject, "setCameraRunning", Qt::DirectConnection, Q_ARG(bool, running));
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = running ? QStringLiteral("摄像头已启动") : QStringLiteral("摄像头已暂停");
            return o;
        });
    });

    m_http->Post("/api/control/reload-models", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, true, [this](const QJsonObject &, const QString &, const QString &) {
            QMetaObject::invokeMethod(m_controllerObject, "reloadModels", Qt::DirectConnection);
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = QStringLiteral("ONNX 模型已重载");
            return o;
        });
    });

    m_http->Post("/api/control/config", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, true, [this](const QJsonObject &p, const QString &, const QString &) {
            if (p.contains(QStringLiteral("liveness_threshold"))) {
                m_controllerObject->setProperty("livenessThreshold", p.value(QStringLiteral("liveness_threshold")).toDouble());
            }
            if (p.contains(QStringLiteral("match_threshold"))) {
                m_controllerObject->setProperty("matchThreshold", p.value(QStringLiteral("match_threshold")).toDouble());
            }
            if (p.contains(QStringLiteral("cooldown_sec"))) {
                m_controllerObject->setProperty("cooldownSec", p.value(QStringLiteral("cooldown_sec")).toInt());
            }
            if (p.contains(QStringLiteral("inference_fps_limit"))) {
                m_controllerObject->setProperty("inferenceFpsLimit", p.value(QStringLiteral("inference_fps_limit")).toInt());
            }
            if (p.contains(QStringLiteral("cpu_thread_limit"))) {
                m_controllerObject->setProperty("cpuThreadLimit", p.value(QStringLiteral("cpu_thread_limit")).toInt());
            }
            if (p.contains(QStringLiteral("smart_sleep_enabled"))) {
                m_controllerObject->setProperty("smartSleepEnabled", p.value(QStringLiteral("smart_sleep_enabled")).toBool());
            }
            if (p.contains(QStringLiteral("screen_off_delay_sec"))) {
                m_controllerObject->setProperty("screenOffDelaySec", p.value(QStringLiteral("screen_off_delay_sec")).toInt());
            }
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = QStringLiteral("算法与熄屏参数已保存");
            return o;
        });
    });

    m_http->Post("/api/control/hub", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, true, [this](const QJsonObject &p, const QString &, const QString &) {
            const QString action = p.value(QStringLiteral("action")).toString();
            QString msg = QStringLiteral("已执行");
            if (action == QStringLiteral("save")) {
                if (p.contains(QStringLiteral("hub_url"))) {
                    m_controllerObject->setProperty("hubUrl", p.value(QStringLiteral("hub_url")).toString());
                }
                if (p.contains(QStringLiteral("mqtt_broker"))) {
                    m_controllerObject->setProperty("mqttBroker", p.value(QStringLiteral("mqtt_broker")).toString());
                }
                msg = QStringLiteral("中心地址已保存并重连");
            } else if (action == QStringLiteral("pair")) {
                QMetaObject::invokeMethod(m_controllerObject, "requestPairing", Qt::DirectConnection);
                msg = QStringLiteral("已重新申请配对码");
            } else if (action == QStringLiteral("sync")) {
                QMetaObject::invokeMethod(m_controllerObject, "syncNow", Qt::DirectConnection);
                msg = QStringLiteral("已触发增量同步");
            } else if (action == QStringLiteral("flush")) {
                QMetaObject::invokeMethod(m_controllerObject, "flushOutboxNow", Qt::DirectConnection);
                msg = QStringLiteral("已触发日志补传");
            } else if (action == QStringLiteral("unpair")) {
                QMetaObject::invokeMethod(m_controllerObject, "unpairAndReset", Qt::DirectConnection);
                msg = QStringLiteral("已解绑并清空本地底库");
            }
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("message")] = msg;
            return o;
        });
    });

    m_http->Post("/api/persons/enroll", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        QString user, role, err;
        int status = 401;
        if (!verifyAuth(QString::fromStdString(req.get_header_value("Authorization")), QString(), true, &user, &role, &status, &err)) {
            res.status = status;
            QJsonObject e;
            e[QStringLiteral("detail")] = err;
            const QByteArray b = jsonBytes(e);
            res.set_content(b.constData(), b.size(), "application/json; charset=utf-8");
            return;
        }

        const QJsonObject p = QJsonDocument::fromJson(QByteArray::fromStdString(req.body)).object();
        const QString personNo = p.value(QStringLiteral("person_no")).toString().trimmed();
        const QString name = p.value(QStringLiteral("name")).toString().trimmed();
        const QString personType = p.value(QStringLiteral("person_type")).toString(QStringLiteral("STUDENT"));
        const QString roomNo = p.value(QStringLiteral("department")).toString().trimmed();
        const bool useCamera = p.value(QStringLiteral("use_camera")).toBool(false);

        if (name.isEmpty()) {
            res.status = 400;
            res.set_content("{\"detail\":\"姓名不能为空\"}", "application/json; charset=utf-8");
            return;
        }

        cv::Mat bgr;
        if (useCamera) {
            if (!m_camera || !m_camera->latestFrameCopy(bgr) || bgr.empty()) {
                res.status = 400;
                res.set_content("{\"detail\":\"当前摄像头无可用画面，请先启动摄像头\"}", "application/json; charset=utf-8");
                return;
            }
        } else {
            QString b64 = p.value(QStringLiteral("image_base64")).toString().trimmed();
            const qsizetype commaIdx = b64.indexOf(QLatin1Char(','));
            if (commaIdx >= 0) {
                b64 = b64.mid(commaIdx + 1);
            }
            const QByteArray imgBytes = QByteArray::fromBase64(b64.toUtf8());
            if (imgBytes.isEmpty()) {
                res.status = 400;
                res.set_content("{\"detail\":\"请上传人脸照片或选择抓拍摄像头\"}", "application/json; charset=utf-8");
                return;
            }
            std::vector<uchar> buf(imgBytes.begin(), imgBytes.end());
            bgr = cv::imdecode(buf, cv::IMREAD_COLOR);
            if (bgr.empty()) {
                res.status = 400;
                res.set_content("{\"detail\":\"照片解码失败，请使用 JPG/PNG 图片\"}", "application/json; charset=utf-8");
                return;
            }
        }

        if (!m_engine || !m_engine->isDetectorReady() || !m_engine->isRecognizerReady()) {
            res.status = 503;
            res.set_content("{\"detail\":\"视觉引擎尚未就绪\"}", "application/json; charset=utf-8");
            return;
        }

        std::vector<FaceEngine::DetectedFace> detected;
        if (!m_engine->detectAllFaces(bgr, detected) || detected.empty()) {
            res.status = 400;
            res.set_content("{\"detail\":\"未检测到清晰人脸，请正对镜头后重试\"}", "application/json; charset=utf-8");
            return;
        }
        if (detected.size() > 1) {
            res.status = 400;
            res.set_content("{\"detail\":\"画面中存在多张人脸，请保持单人出镜\"}", "application/json; charset=utf-8");
            return;
        }

        cv::Mat feat;
        if (!m_engine->extractFeature(bgr, detected[0].faceRow, feat)) {
            res.status = 500;
            res.set_content("{\"detail\":\"人脸特征提取失败\"}", "application/json; charset=utf-8");
            return;
        }
        const QByteArray vectorBlob = FaceEngine::featureToBytes(feat);

        bool saved = false;
        QString personUuid;
        QString dbErr;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                saved = m_database->upsertLocalPersonWithFeature(personNo, name, personType, roomNo, vectorBlob, &personUuid);
                if (saved) {
                    QMetaObject::invokeMethod(m_controllerObject, "refreshDashboard", Qt::DirectConnection);
                } else {
                    dbErr = m_database->lastError();
                }
            },
            Qt::BlockingQueuedConnection);

        if (!saved) {
            res.status = 500;
            QJsonObject e;
            e[QStringLiteral("detail")] = dbErr.isEmpty() ? QStringLiteral("写入本地底库失败") : dbErr;
            const QByteArray b = jsonBytes(e);
            res.set_content(b.constData(), b.size(), "application/json; charset=utf-8");
            return;
        }

        QJsonObject out;
        out[QStringLiteral("ok")] = true;
        out[QStringLiteral("person_uuid")] = personUuid;
        out[QStringLiteral("message")] = QStringLiteral("已录入 %1 至本地底库并立即生效").arg(name);
        const QByteArray b = jsonBytes(out);
        res.set_content(b.constData(), b.size(), "application/json; charset=utf-8");
    });

    m_http->Post("/api/persons/delete", [this, handleControl](const httplib::Request &req, httplib::Response &res) {
        handleControl(req, res, true, [this](const QJsonObject &p, const QString &, const QString &) {
            const QString uuid = p.value(QStringLiteral("person_uuid")).toString().trimmed();
            const bool deleted = m_database->deleteLocalPerson(uuid);
            if (deleted) {
                QMetaObject::invokeMethod(m_controllerObject, "refreshDashboard", Qt::DirectConnection);
            }
            QJsonObject o;
            o[QStringLiteral("ok")] = deleted;
            o[QStringLiteral("message")] = deleted ? QStringLiteral("已从本地底库删除") : QStringLiteral("未找到该人员");
            return o;
        });
    });
}
