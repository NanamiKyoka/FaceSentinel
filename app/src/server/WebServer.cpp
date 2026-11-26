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
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QWebSocket>
#include <QWebSocketServer>

#include <opencv2/imgcodecs.hpp>

#include <chrono>
#include <thread>
#include <vector>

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
    m_webDir = resolveWebDirectory();
    m_stopping.store(false);

    m_wsServer = new QWebSocketServer(
        QStringLiteral("FaceSentinelWS"),
        QWebSocketServer::NonSecureMode,
        this);
    if (m_wsServer->listen(QHostAddress::Any, m_wsPort)) {
        connect(m_wsServer, &QWebSocketServer::newConnection, this, &WebServer::onNewWsConnection);
        qInfo() << "WebSocket server listening on port" << m_wsPort;
    } else {
        qWarning() << "WebSocket server failed to listen on port" << m_wsPort << m_wsServer->errorString();
        delete m_wsServer;
        m_wsServer = nullptr;
    }

    m_http = std::make_unique<httplib::Server>();
    setupRoutes();

    if (!m_http->bind_to_port("0.0.0.0", m_httpPort)) {
        qWarning() << "HTTP server failed to bind port" << m_httpPort;
        m_http.reset();
        if (m_wsServer) {
            m_wsServer->close();
            delete m_wsServer;
            m_wsServer = nullptr;
        }
        return false;
    }
    qInfo() << "HTTP server listening on port" << m_httpPort << "webDir=" << m_webDir;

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

    // Drain queued BlockingQueuedConnection calls from HTTP workers before joining.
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
        if (client->state() == QAbstractSocket::ConnectedState) {
            client->sendTextMessage(text);
        }
    }
}

void WebServer::onNewWsConnection()
{
    if (!m_wsServer) {
        return;
    }
    while (m_wsServer->hasPendingConnections()) {
        QWebSocket *socket = m_wsServer->nextPendingConnection();
        connect(socket, &QWebSocket::disconnected, this, &WebServer::onWsDisconnected);
        m_wsClients.append(socket);
    }
}

void WebServer::onWsDisconnected()
{
    auto *socket = qobject_cast<QWebSocket *>(sender());
    if (!socket) {
        return;
    }
    m_wsClients.removeAll(socket);
    socket->deleteLater();
}

QString WebServer::resolveWebDirectory() const
{
    QStringList candidates;
    const QString envDir = qEnvironmentVariable("FACESENTINEL_WEB_DIR");
    if (!envDir.isEmpty()) {
        candidates << envDir;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << QDir(appDir).filePath(QStringLiteral("web/dist"))
               << QDir(appDir).filePath(QStringLiteral("web"))
               << QDir(appDir).filePath(QStringLiteral("../web/dist"))
               << QDir(appDir).filePath(QStringLiteral("../web"))
               << QDir(appDir).filePath(QStringLiteral("../../web/dist"))
               << QDir(appDir).filePath(QStringLiteral("../../web"))
               << QDir::current().filePath(QStringLiteral("web/dist"))
               << QDir::current().filePath(QStringLiteral("web"));

    for (const QString &candidate : candidates) {
        const QFileInfo indexFi(QDir(candidate).filePath(QStringLiteral("index.html")));
        if (indexFi.exists() && indexFi.isFile()) {
            return QDir(candidate).absolutePath();
        }
    }
    return QString();
}

void WebServer::setupRoutes()
{
    if (!m_webDir.isEmpty()) {
        m_http->set_mount_point("/", m_webDir.toStdString());
    } else {
        m_http->Get("/", [](const httplib::Request &, httplib::Response &res) {
            res.status = 200;
            res.set_content(
                "<!doctype html><html><body><h1>FaceSentinel C++ Server</h1>"
                "<p>Web assets directory not found.</p></body></html>",
                "text/html; charset=utf-8");
        });
    }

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
                obj[QStringLiteral("db_path")] = m_database->databasePath();
                obj[QStringLiteral("engine")] = m_engine->statusSummary();
                obj[QStringLiteral("camera_active")] = m_camera ? m_camera->isRunning() : false;
                obj[QStringLiteral("embeddings_loaded")] = m_engine->loadedEmbeddingCount();
                obj[QStringLiteral("ws_port")] = static_cast<int>(m_wsPort);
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
                    obj[QStringLiteral("id")] = m.value(QStringLiteral("id")).toInt();
                    obj[QStringLiteral("uuid")] = m.value(QStringLiteral("uuid")).toString();
                    obj[QStringLiteral("name")] = m.value(QStringLiteral("name")).toString();
                    obj[QStringLiteral("employee_code")] = m.value(QStringLiteral("employeeCode")).toString();
                    obj[QStringLiteral("department")] = m.value(QStringLiteral("department")).toString();
                    obj[QStringLiteral("role")] = m.value(QStringLiteral("role")).toString();
                    obj[QStringLiteral("created_at")] = m.value(QStringLiteral("createdAt")).toString();
                    obj[QStringLiteral("embedding_count")] = m.value(QStringLiteral("embeddingCount")).toInt();
                    arr.append(obj);
                }
                body = jsonBytes(arr);
            },
            Qt::BlockingQueuedConnection);

        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Post("/api/persons", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(req.body));
        if (!doc.isObject()) {
            res.status = 400;
            res.set_content("{\"detail\":\"Invalid JSON body\"}", "application/json; charset=utf-8");
            return;
        }

        const QJsonObject input = doc.object();
        const QString name = input.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty()) {
            res.status = 400;
            res.set_content("{\"detail\":\"Name is required\"}", "application/json; charset=utf-8");
            return;
        }
        const QString code = input.value(QStringLiteral("employee_code")).toString().trimmed();
        const QString dept = input.value(QStringLiteral("department")).toString().trimmed();
        const QString role = input.value(QStringLiteral("role")).toString(QStringLiteral("member")).trimmed();

        bool created = false;
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QVariantMap record;
                created = m_database->addPerson(name, code, dept, role, &record);
                if (created) {
                    body = jsonBytes(QJsonObject::fromVariantMap(record));
                    emit databaseMutated();
                    QJsonObject wsMsg;
                    wsMsg[QStringLiteral("type")] = QStringLiteral("persons_changed");
                    broadcastJson(wsMsg);
                }
            },
            Qt::BlockingQueuedConnection);

        if (!created) {
            res.status = 500;
            res.set_content("{\"detail\":\"Failed to create person\"}", "application/json; charset=utf-8");
            return;
        }
        res.status = 201;
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Post("/api/persons/enroll_photo", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        if (!req.has_file("photo") || !req.has_file("name")) {
            res.status = 400;
            res.set_content("{\"detail\":\"Missing name or photo file\"}", "application/json; charset=utf-8");
            return;
        }

        const QString name = QString::fromStdString(req.get_file_value("name").content).trimmed();
        if (name.isEmpty()) {
            res.status = 400;
            res.set_content("{\"detail\":\"Name is required\"}", "application/json; charset=utf-8");
            return;
        }
        const QString code = req.has_file("employee_code")
            ? QString::fromStdString(req.get_file_value("employee_code").content).trimmed()
            : QStringLiteral("");
        const QString dept = req.has_file("department")
            ? QString::fromStdString(req.get_file_value("department").content).trimmed()
            : QStringLiteral("");

        const auto photo = req.get_file_value("photo");
        std::vector<uchar> rawBytes(photo.content.begin(), photo.content.end());
        cv::Mat img = cv::imdecode(rawBytes, cv::IMREAD_COLOR);
        if (img.empty()) {
            res.status = 400;
            res.set_content("{\"detail\":\"Invalid image file\"}", "application/json; charset=utf-8");
            return;
        }

        cv::Mat faceRow;
        cv::Rect box;
        float score = 0.0f;
        if (!m_engine->detectLargestFace(img, faceRow, box, score)) {
            res.status = 400;
            res.set_content("{\"detail\":\"No face detected in photo\"}", "application/json; charset=utf-8");
            return;
        }

        cv::Mat feature;
        if (!m_engine->extractFeature(img, faceRow, feature)) {
            res.status = 500;
            res.set_content("{\"detail\":\"SFace recognizer not ready\"}", "application/json; charset=utf-8");
            return;
        }
        const QByteArray blob = FaceEngine::featureToBytes(feature);

        bool created = false;
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QVariantMap record;
                if (m_database->addPerson(name, code, dept, QStringLiteral("member"), &record)) {
                    const int pid = record.value(QStringLiteral("id")).toInt();
                    if (m_database->saveEmbedding(pid, blob)) {
                        record[QStringLiteral("embedding_count")] = 1;
                        body = jsonBytes(QJsonObject::fromVariantMap(record));
                        created = true;
                        emit databaseMutated();
                        QJsonObject wsMsg;
                        wsMsg[QStringLiteral("type")] = QStringLiteral("persons_changed");
                        broadcastJson(wsMsg);
                    }
                }
            },
            Qt::BlockingQueuedConnection);

        if (!created) {
            res.status = 500;
            res.set_content("{\"detail\":\"Failed to save enrolled person\"}", "application/json; charset=utf-8");
            return;
        }
        res.status = 201;
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Delete(R"(/api/persons/(\d+))", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        const int personId = QString::fromStdString(req.matches[1]).toInt();
        bool found = false;

        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                m_database->deletePerson(personId, &found);
                if (found) {
                    emit databaseMutated();
                    QJsonObject wsMsg;
                    wsMsg[QStringLiteral("type")] = QStringLiteral("persons_changed");
                    broadcastJson(wsMsg);
                }
            },
            Qt::BlockingQueuedConnection);

        if (!found) {
            res.status = 404;
            res.set_content("{\"detail\":\"Person not found\"}", "application/json; charset=utf-8");
            return;
        }
        QJsonObject okObj;
        okObj[QStringLiteral("deleted")] = personId;
        const QByteArray body = jsonBytes(okObj);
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
                    obj[QStringLiteral("id")] = m.value(QStringLiteral("id")).toInt();
                    const int pid = m.value(QStringLiteral("personId")).toInt();
                    obj[QStringLiteral("person_id")] = pid > 0 ? QJsonValue(pid) : QJsonValue(QJsonValue::Null);
                    obj[QStringLiteral("person_name")] = m.value(QStringLiteral("personName")).toString();
                    obj[QStringLiteral("liveness_status")] = m.value(QStringLiteral("livenessStatus")).toString();
                    obj[QStringLiteral("liveness_score")] = m.value(QStringLiteral("livenessScore")).toDouble();
                    obj[QStringLiteral("similarity_score")] = m.value(QStringLiteral("similarityScore")).toDouble();
                    obj[QStringLiteral("created_at")] = m.value(QStringLiteral("createdAt")).toString();
                    arr.append(obj);
                }
                body = jsonBytes(arr);
            },
            Qt::BlockingQueuedConnection);

        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });

    m_http->Post("/api/logs", [this](const httplib::Request &req, httplib::Response &res) {
        if (m_stopping.load()) {
            res.status = 503;
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(req.body));
        if (!doc.isObject()) {
            res.status = 400;
            res.set_content("{\"detail\":\"Invalid JSON body\"}", "application/json; charset=utf-8");
            return;
        }

        const QJsonObject input = doc.object();
        const int personId = input.value(QStringLiteral("person_id")).toInt(0);
        const QString personName = input.value(QStringLiteral("person_name")).toString(QStringLiteral("未知人员"));
        const QString livenessStatus = input.value(QStringLiteral("liveness_status")).toString(QStringLiteral("REAL"));
        const double livenessScore = input.value(QStringLiteral("liveness_score")).toDouble(0.0);
        const double similarityScore = input.value(QStringLiteral("similarity_score")).toDouble(0.0);

        bool created = false;
        QByteArray body;
        QMetaObject::invokeMethod(
            m_controllerObject,
            [&]() {
                QVariantMap record;
                created = m_database->recordAccessLog(
                    personId,
                    personName,
                    livenessStatus,
                    livenessScore,
                    similarityScore,
                    QString(),
                    &record);
                if (created) {
                    const QJsonObject obj = QJsonObject::fromVariantMap(record);
                    body = jsonBytes(obj);
                    emit databaseMutated();
                    QJsonObject wsMsg;
                    wsMsg[QStringLiteral("type")] = QStringLiteral("new_log");
                    wsMsg[QStringLiteral("data")] = obj;
                    broadcastJson(wsMsg);
                }
            },
            Qt::BlockingQueuedConnection);

        if (!created) {
            res.status = 500;
            res.set_content("{\"detail\":\"Failed to record log\"}", "application/json; charset=utf-8");
            return;
        }
        res.status = 201;
        res.set_content(body.constData(), body.size(), "application/json; charset=utf-8");
    });
}
