#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <atomic>
#include <memory>
#include <thread>

class QJsonObject;
class QWebSocket;
class QWebSocketServer;

class CameraWorker;
class DatabaseManager;
class FaceEngine;
class SystemMonitor;

namespace httplib {
class Server;
}

class WebServer : public QObject
{
    Q_OBJECT

public:
    WebServer(DatabaseManager *database,
              FaceEngine *engine,
              SystemMonitor *monitor,
              CameraWorker *camera,
              QObject *controllerObject,
              QObject *parent = nullptr);
    ~WebServer() override;

    bool start(quint16 httpPort = 8000, quint16 wsPort = 8001);
    void stop();

    bool isRunning() const;
    quint16 httpPort() const;
    quint16 wsPort() const;
    QString webDirectory() const;

    void broadcastJson(const QJsonObject &payload);

signals:
    void databaseMutated();

private slots:
    void onNewWsConnection();
    void onWsDisconnected();

private:
    QString resolveWebDirectory() const;
    void setupRoutes();
    QByteArray signToken(const QString &username, const QString &role) const;
    bool verifyAuth(const QString &authHeader,
                    const QString &queryToken,
                    bool requireAdmin,
                    QString *outUser = nullptr,
                    QString *outRole = nullptr,
                    int *outStatus = nullptr,
                    QString *outErr = nullptr) const;

    DatabaseManager *m_database = nullptr;
    FaceEngine *m_engine = nullptr;
    SystemMonitor *m_monitor = nullptr;
    CameraWorker *m_camera = nullptr;
    QObject *m_controllerObject = nullptr;
    QByteArray m_authSecret;

    std::unique_ptr<httplib::Server> m_http;
    std::thread m_httpThread;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_stopping{false};
    std::atomic<bool> m_httpFinished{true};

    QWebSocketServer *m_wsServer = nullptr;
    QList<QWebSocket *> m_wsClients;

    quint16 m_httpPort = 8000;
    quint16 m_wsPort = 8001;
    QString m_webDir;
};
