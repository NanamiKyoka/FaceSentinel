#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTimer>

#include <atomic>

typedef void *MQTTAsync;

class DatabaseManager;
class DeviceIdentity;
class FaceEngine;
class SystemMonitor;

class EdgeSyncManager : public QObject
{
    Q_OBJECT

public:
    EdgeSyncManager(DeviceIdentity *identity,
                    DatabaseManager *database,
                    FaceEngine *engine,
                    SystemMonitor *monitor,
                    QObject *parent = nullptr);
    ~EdgeSyncManager() override;

    void start();
    void stop();

    bool isHubOnline() const;
    bool isMqttConnected() const;
    QString pairingCode() const;
    QString syncStatusText() const;
    qint64 calibratedNowSec() const;

    Q_INVOKABLE void requestPairing();
    Q_INVOKABLE void unpairAndReset();
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void flushOutboxNow();
    void reconnectWithUpdatedConfig();

    void notifyMqttConnected();
    void notifyMqttConnectionLost(const QString &cause);
    void notifyMqttMessage(const QString &topic, const QByteArray &payload);

signals:
    void stateChanged();
    void directoryUpdated();
    void outboxFlushed();
    void remoteOpenDoorRequested(int durationMs, const QString &reason);
    void remoteLockDoorRequested();
    void remoteExitButtonRequested();
    void remoteSimulateDoorOpenRequested(bool open);
    void remoteSetDirectionRequested(const QString &direction);
    void remoteScreenControlRequested(bool sleep);
    void remoteConfigUpdateRequested(const QJsonObject &params);

private slots:
    void onPairPollTick();
    void onSyncTick();
    void onOutboxTick();
    void onTelemetryTick();
    void onMqttConnectedInternal();
    void onMqttConnectionLostInternal(const QString &cause);
    void onMqttMessageInternal(const QString &topic, const QByteArray &payload);

private:
    void startPairedRuntime();
    void stopMqtt();
    void connectMqtt();
    void subscribeMqttTopics();
    void publishMqttJson(const QString &topic, const QJsonObject &obj, int qos = 1, bool retained = false);
    void syncSnapshot();
    void syncChanges();
    void flushLogs();
    void flushAlerts();
    void uploadSnapshotFile(const QString &uploadPath, const QString &localFilePath);
    void handleCommandPayload(const QJsonObject &obj);

    void setHubOnline(bool online);
    void setSyncStatusText(const QString &text);
    void updateServerTimeFromReply(const QByteArray &headerVal);
    QNetworkRequest makeEdgeRequest(const QString &path) const;

    DeviceIdentity *m_identity = nullptr;
    DatabaseManager *m_database = nullptr;
    FaceEngine *m_engine = nullptr;
    SystemMonitor *m_monitor = nullptr;

    QNetworkAccessManager m_nam;
    MQTTAsync m_mqtt = nullptr;
    QByteArray m_willTopicUtf8;
    QByteArray m_willPayloadUtf8;
    QByteArray m_mqttUserUtf8;
    QByteArray m_mqttPassUtf8;

    bool m_started = false;
    bool m_hubOnline = false;
    std::atomic<bool> m_mqttConnected{false};
    bool m_syncInFlight = false;
    bool m_outboxInFlight = false;
    std::atomic<qint64> m_serverTimeOffsetMs{0};

    QString m_pairingCode;
    QString m_pollToken;
    QString m_syncStatusText = QStringLiteral("待初始化");

    QTimer m_pairPollTimer;
    QTimer m_syncTimer;
    QTimer m_outboxTimer;
    QTimer m_telemetryTimer;
};
