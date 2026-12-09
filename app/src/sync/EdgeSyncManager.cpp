#include "EdgeSyncManager.h"

#include "core/DeviceIdentity.h"
#include "core/SystemMonitor.h"
#include "engine/FaceEngine.h"
#include "storage/DatabaseManager.h"

#include <MQTTAsync.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#include <cstring>

namespace {

QByteArray toCompactJson(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

void mqttConnectedCb(void *context, char *)
{
    static_cast<EdgeSyncManager *>(context)->notifyMqttConnected();
}

void mqttConnectionLostCb(void *context, char *cause)
{
    const QString causeStr = cause ? QString::fromUtf8(cause) : QString();
    static_cast<EdgeSyncManager *>(context)->notifyMqttConnectionLost(causeStr);
}

int mqttMessageArrivedCb(void *context, char *topicName, int topicLen, MQTTAsync_message *message)
{
    const QString topic = topicLen > 0
        ? QString::fromUtf8(topicName, topicLen)
        : QString::fromUtf8(topicName);
    const QByteArray payload(static_cast<const char *>(message->payload), message->payloadlen);

    MQTTAsync_freeMessage(&message);
    MQTTAsync_free(topicName);

    static_cast<EdgeSyncManager *>(context)->notifyMqttMessage(topic, payload);
    return 1;
}

} // namespace

EdgeSyncManager::EdgeSyncManager(DeviceIdentity *identity,
                                 DatabaseManager *database,
                                 FaceEngine *engine,
                                 SystemMonitor *monitor,
                                 QObject *parent)
    : QObject(parent)
    , m_identity(identity)
    , m_database(database)
    , m_engine(engine)
    , m_monitor(monitor)
{
    m_pairPollTimer.setInterval(3000);
    connect(&m_pairPollTimer, &QTimer::timeout, this, &EdgeSyncManager::onPairPollTick);

    m_syncTimer.setInterval(60000);
    connect(&m_syncTimer, &QTimer::timeout, this, &EdgeSyncManager::onSyncTick);

    m_outboxTimer.setInterval(15000);
    connect(&m_outboxTimer, &QTimer::timeout, this, &EdgeSyncManager::onOutboxTick);

    m_telemetryTimer.setInterval(20000);
    connect(&m_telemetryTimer, &QTimer::timeout, this, &EdgeSyncManager::onTelemetryTick);
}

EdgeSyncManager::~EdgeSyncManager()
{
    stop();
}

void EdgeSyncManager::start()
{
    if (m_started) {
        return;
    }
    m_started = true;

    if (m_identity->isPaired()) {
        startPairedRuntime();
    } else {
        setSyncStatusText(QStringLiteral("未配对 · 正在申请配对码"));
        requestPairing();
    }
}

void EdgeSyncManager::stop()
{
    if (!m_started) {
        return;
    }
    m_started = false;
    m_pairPollTimer.stop();
    m_syncTimer.stop();
    m_outboxTimer.stop();
    m_telemetryTimer.stop();
    stopMqtt();
}

bool EdgeSyncManager::isHubOnline() const
{
    return m_hubOnline;
}

bool EdgeSyncManager::isMqttConnected() const
{
    return m_mqttConnected.load();
}

QString EdgeSyncManager::pairingCode() const
{
    return m_pairingCode;
}

QString EdgeSyncManager::syncStatusText() const
{
    return m_syncStatusText;
}

qint64 EdgeSyncManager::calibratedNowSec() const
{
    return (QDateTime::currentMSecsSinceEpoch() + m_serverTimeOffsetMs.load()) / 1000;
}

void EdgeSyncManager::requestPairing()
{
    if (!m_identity || m_identity->isPaired()) {
        return;
    }

    const QString ver = QCoreApplication::applicationVersion().isEmpty()
        ? QStringLiteral("0.3.0")
        : QCoreApplication::applicationVersion();
    QJsonObject payload;
    payload[QStringLiteral("hw_uid")] = m_identity->hwUid();
    payload[QStringLiteral("app_version")] = ver;

    QNetworkRequest req(QUrl(m_identity->hubUrl() + QStringLiteral("/api/v1/edge/pair/request")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(5000);

    QNetworkReply *reply = m_nam.post(req, toCompactJson(payload));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        updateServerTimeFromReply(reply->rawHeader("X-Server-Time-Ms"));

        if (reply->error() != QNetworkReply::NoError) {
            setHubOnline(false);
            setSyncStatusText(QStringLiteral("中心未连通 · 等待重试配对"));
            QTimer::singleShot(5000, this, [this]() {
                if (m_started && !m_identity->isPaired()) {
                    requestPairing();
                }
            });
            return;
        }

        setHubOnline(true);
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        m_pairingCode = obj.value(QStringLiteral("pairing_code")).toString();
        m_pollToken = obj.value(QStringLiteral("poll_token")).toString();
        setSyncStatusText(QStringLiteral("请在管理端审批配对码: %1").arg(m_pairingCode));
        m_pairPollTimer.start();
        emit stateChanged();
    });
}

void EdgeSyncManager::unpairAndReset()
{
    stopMqtt();
    m_syncTimer.stop();
    m_outboxTimer.stop();
    m_telemetryTimer.stop();
    m_pairPollTimer.stop();

    m_pairingCode.clear();
    m_pollToken.clear();
    m_identity->clearCredentials();
    m_database->clearSyncedDirectory();
    emit directoryUpdated();
    setSyncStatusText(QStringLiteral("已解绑 · 重新申请配对码"));
    emit stateChanged();

    if (m_started) {
        requestPairing();
    }
}

void EdgeSyncManager::syncNow()
{
    if (!m_identity->isPaired()) {
        return;
    }
    if (m_database->lastSyncSeq() == 0) {
        syncSnapshot();
    } else {
        syncChanges();
    }
}

void EdgeSyncManager::flushOutboxNow()
{
    if (!m_identity->isPaired() || m_outboxInFlight) {
        return;
    }
    flushLogs();
    flushAlerts();
}

void EdgeSyncManager::reconnectWithUpdatedConfig()
{
    if (!m_started) {
        return;
    }
    if (m_identity->isPaired()) {
        connectMqtt();
        syncNow();
        flushOutboxNow();
    } else {
        m_pairPollTimer.stop();
        m_pairingCode.clear();
        m_pollToken.clear();
        setSyncStatusText(QStringLiteral("中心配置已更新 · 正在重新申请配对"));
        requestPairing();
    }
}

void EdgeSyncManager::onPairPollTick()
{
    if (!m_started || m_identity->isPaired() || m_pollToken.isEmpty()) {
        m_pairPollTimer.stop();
        return;
    }

    QUrl url(m_identity->hubUrl() + QStringLiteral("/api/v1/edge/pair/status"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("hw_uid"), m_identity->hwUid());
    q.addQueryItem(QStringLiteral("poll_token"), m_pollToken);
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setTransferTimeout(4000);
    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        updateServerTimeFromReply(reply->rawHeader("X-Server-Time-Ms"));
        if (reply->error() != QNetworkReply::NoError) {
            setHubOnline(false);
            return;
        }
        setHubOnline(true);

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString status = obj.value(QStringLiteral("status")).toString();
        if (status == QStringLiteral("EXPIRED")) {
            m_pairPollTimer.stop();
            requestPairing();
            return;
        }
        if (status != QStringLiteral("APPROVED")) {
            return;
        }

        const QJsonObject credsObj = obj.value(QStringLiteral("credentials")).toObject();
        DeviceIdentity::Credentials creds;
        creds.deviceId = credsObj.value(QStringLiteral("device_id")).toString();
        creds.deviceCode = credsObj.value(QStringLiteral("device_code")).toString();
        creds.buildingId = credsObj.value(QStringLiteral("building_id")).toString();
        creds.zoneId = credsObj.value(QStringLiteral("zone_id")).toString();
        creds.direction = credsObj.value(QStringLiteral("direction")).toString(QStringLiteral("IN"));
        creds.deviceToken = credsObj.value(QStringLiteral("device_token")).toString();

        if (!creds.deviceId.isEmpty() && !creds.deviceToken.isEmpty()) {
            m_pairPollTimer.stop();
            m_pairingCode.clear();
            m_pollToken.clear();
            m_identity->saveCredentials(creds);
            startPairedRuntime();
        }
    });
}

void EdgeSyncManager::onSyncTick()
{
    syncNow();
}

void EdgeSyncManager::onOutboxTick()
{
    flushOutboxNow();
}

void EdgeSyncManager::onTelemetryTick()
{
    if (!m_identity->isPaired() || !m_mqttConnected.load()) {
        return;
    }
    const auto creds = m_identity->credentials();
    QJsonObject obj;
    obj[QStringLiteral("ts")] = calibratedNowSec();
    obj[QStringLiteral("cpu_temp_c")] = m_monitor ? m_monitor->cpuTempC() : -1.0;
    obj[QStringLiteral("last_sync_seq")] = m_database->lastSyncSeq();
    obj[QStringLiteral("loaded_embeddings")] = m_engine ? m_engine->loadedEmbeddingCount() : 0;
    obj[QStringLiteral("outbox_pending")] = m_database->pendingOutboxCount();
    const QString ver = QCoreApplication::applicationVersion().isEmpty()
        ? QStringLiteral("0.3.0")
        : QCoreApplication::applicationVersion();
    obj[QStringLiteral("app_version")] = ver;
    publishMqttJson(QStringLiteral("campus/edge/%1/telemetry").arg(creds.deviceId), obj, 0, false);
}

void EdgeSyncManager::startPairedRuntime()
{
    setSyncStatusText(QStringLiteral("已绑定 %1 · 正在同步底库").arg(m_identity->credentials().deviceCode));
    emit stateChanged();

    connectMqtt();
    m_syncTimer.start();
    m_outboxTimer.start();
    m_telemetryTimer.start();

    syncNow();
    flushOutboxNow();
}

void EdgeSyncManager::connectMqtt()
{
    stopMqtt();
    if (!m_identity->isPaired()) {
        return;
    }

    const auto creds = m_identity->credentials();
    const QByteArray brokerUtf8 = m_identity->mqttBroker().toUtf8();
    const QByteArray clientIdUtf8 = QStringLiteral("fs-edge-%1").arg(creds.deviceId).toUtf8();

    if (MQTTAsync_create(&m_mqtt, brokerUtf8.constData(), clientIdUtf8.constData(), MQTTCLIENT_PERSISTENCE_NONE, nullptr) != MQTTASYNC_SUCCESS) {
        m_mqtt = nullptr;
        return;
    }

    MQTTAsync_setCallbacks(m_mqtt, this, mqttConnectionLostCb, mqttMessageArrivedCb, nullptr);
    MQTTAsync_setConnected(m_mqtt, this, mqttConnectedCb);

    m_willTopicUtf8 = QStringLiteral("campus/edge/%1/status").arg(creds.deviceId).toUtf8();
    m_willPayloadUtf8 = R"({"status":"offline","reason":"lwt_disconnect"})";

    MQTTAsync_willOptions willOpts = MQTTAsync_willOptions_initializer;
    willOpts.topicName = m_willTopicUtf8.constData();
    willOpts.message = m_willPayloadUtf8.constData();
    willOpts.retained = 1;
    willOpts.qos = 1;

    MQTTAsync_connectOptions connOpts = MQTTAsync_connectOptions_initializer;
    connOpts.keepAliveInterval = 20;
    connOpts.cleansession = 1;
    connOpts.automaticReconnect = 1;
    connOpts.minRetryInterval = 2;
    connOpts.maxRetryInterval = 30;
    connOpts.will = &willOpts;

    m_mqttUserUtf8 = m_identity->mqttUser().toUtf8();
    m_mqttPassUtf8 = m_identity->mqttPass().toUtf8();
    if (m_mqttUserUtf8.isEmpty()) {
        m_mqttUserUtf8 = qEnvironmentVariable("FACESENTINEL_MQTT_USER").trimmed().toUtf8();
        m_mqttPassUtf8 = qEnvironmentVariable("FACESENTINEL_MQTT_PASS").toUtf8();
    }
    if (!m_mqttUserUtf8.isEmpty()) {
        connOpts.username = m_mqttUserUtf8.constData();
        connOpts.password = m_mqttPassUtf8.constData();
    }

    const int rc = MQTTAsync_connect(m_mqtt, &connOpts);
    if (rc != MQTTASYNC_SUCCESS) {
        qWarning() << "MQTTAsync_connect init failed rc=" << rc;
    }
}

void EdgeSyncManager::stopMqtt()
{
    if (!m_mqtt) {
        return;
    }
    if (m_mqttConnected.exchange(false) && m_identity && m_identity->isPaired()) {
        QJsonObject offline;
        offline[QStringLiteral("status")] = QStringLiteral("offline");
        offline[QStringLiteral("reason")] = QStringLiteral("graceful_shutdown");
        offline[QStringLiteral("ts")] = calibratedNowSec();
        publishMqttJson(QStringLiteral("campus/edge/%1/status").arg(m_identity->credentials().deviceId), offline, 1, true);
    }
    MQTTAsync_disconnectOptions discOpts = MQTTAsync_disconnectOptions_initializer;
    discOpts.timeout = 500;
    MQTTAsync_disconnect(m_mqtt, &discOpts);
    MQTTAsync_destroy(&m_mqtt);
    m_mqtt = nullptr;
}

void EdgeSyncManager::subscribeMqttTopics()
{
    if (!m_mqtt || !m_identity->isPaired()) {
        return;
    }
    const auto creds = m_identity->credentials();
    QList<QByteArray> topics;
    topics << QByteArray("campus/sync/global");
    if (!creds.zoneId.isEmpty()) {
        topics << QStringLiteral("campus/sync/zone/%1").arg(creds.zoneId).toUtf8();
    }
    if (!creds.buildingId.isEmpty()) {
        topics << QStringLiteral("campus/sync/building/%1").arg(creds.buildingId).toUtf8();
    }
    topics << QStringLiteral("campus/edge/%1/cmd").arg(creds.deviceId).toUtf8();

    for (const QByteArray &t : topics) {
        MQTTAsync_responseOptions opts = MQTTAsync_responseOptions_initializer;
        MQTTAsync_subscribe(m_mqtt, t.constData(), 1, &opts);
    }
}

void EdgeSyncManager::publishMqttJson(const QString &topic, const QJsonObject &obj, int qos, bool retained)
{
    if (!m_mqtt || !m_mqttConnected.load()) {
        return;
    }
    const QByteArray topicBytes = topic.toUtf8();
    const QByteArray payloadBytes = toCompactJson(obj);
    MQTTAsync_message msg = MQTTAsync_message_initializer;
    msg.payload = const_cast<char *>(payloadBytes.constData());
    msg.payloadlen = payloadBytes.size();
    msg.qos = qos;
    msg.retained = retained ? 1 : 0;

    MQTTAsync_responseOptions opts = MQTTAsync_responseOptions_initializer;
    MQTTAsync_sendMessage(m_mqtt, topicBytes.constData(), &msg, &opts);
}

void EdgeSyncManager::onMqttConnectedInternal()
{
    m_mqttConnected.store(true);
    subscribeMqttTopics();

    const auto creds = m_identity->credentials();
    QJsonObject online;
    online[QStringLiteral("status")] = QStringLiteral("online");
    online[QStringLiteral("device_code")] = creds.deviceCode;
    online[QStringLiteral("ts")] = calibratedNowSec();
    publishMqttJson(QStringLiteral("campus/edge/%1/status").arg(creds.deviceId), online, 1, true);

    onTelemetryTick();
    syncNow();
    flushOutboxNow();
    emit stateChanged();
}

void EdgeSyncManager::onMqttConnectionLostInternal(const QString &cause)
{
    Q_UNUSED(cause);
    m_mqttConnected.store(false);
    emit stateChanged();
}

void EdgeSyncManager::onMqttMessageInternal(const QString &topic, const QByteArray &payload)
{
    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    if (topic.startsWith(QStringLiteral("campus/sync/"))) {
        const qint64 latestSeq = obj.value(QStringLiteral("latest_seq")).toInteger(0);
        if (latestSeq == 0 || latestSeq > m_database->lastSyncSeq()) {
            syncNow();
        }
        return;
    }
    if (topic.endsWith(QStringLiteral("/cmd"))) {
        handleCommandPayload(obj);
    }
}

void EdgeSyncManager::handleCommandPayload(const QJsonObject &obj)
{
    const QString cmdId = obj.value(QStringLiteral("cmd_id")).toString();
    const QString action = obj.value(QStringLiteral("action")).toString();
    const QJsonObject params = obj.value(QStringLiteral("params")).toObject();
    const qint64 expireAt = obj.value(QStringLiteral("expire_at")).toInteger(0);

    const QString ackTopic = QStringLiteral("campus/edge/%1/cmd/ack").arg(m_identity->credentials().deviceId);
    auto sendAck = [this, &ackTopic, &cmdId](const QString &status, const QString &detail) {
        if (cmdId.isEmpty()) {
            return;
        }
        QJsonObject ack;
        ack[QStringLiteral("cmd_id")] = cmdId;
        ack[QStringLiteral("status")] = status;
        ack[QStringLiteral("detail")] = detail;
        publishMqttJson(ackTopic, ack, 1, false);
    };

    if (expireAt > 0 && calibratedNowSec() > expireAt) {
        sendAck(QStringLiteral("ERR"), QStringLiteral("command expired"));
        return;
    }

    if (action == QStringLiteral("OPEN_DOOR")) {
        const int durationMs = params.value(QStringLiteral("duration_ms")).toInt(3000);
        const QString op = params.value(QStringLiteral("operator")).toString(QStringLiteral("中心远程"));
        emit remoteOpenDoorRequested(durationMs, QStringLiteral("远程开门 (%1)").arg(op));
        sendAck(QStringLiteral("OK"), QStringLiteral("door unlocked"));
    } else if (action == QStringLiteral("LOCK_DOOR")) {
        emit remoteLockDoorRequested();
        sendAck(QStringLiteral("OK"), QStringLiteral("door locked"));
    } else if (action == QStringLiteral("TRIGGER_EXIT_BUTTON")) {
        emit remoteExitButtonRequested();
        sendAck(QStringLiteral("OK"), QStringLiteral("exit triggered"));
    } else if (action == QStringLiteral("SIMULATE_DOOR_OPEN")) {
        const bool open = params.value(QStringLiteral("open")).toBool(true);
        emit remoteSimulateDoorOpenRequested(open);
        sendAck(QStringLiteral("OK"), open ? QStringLiteral("door opened") : QStringLiteral("door closed"));
    } else if (action == QStringLiteral("SET_DIRECTION")) {
        const QString dir = params.value(QStringLiteral("direction")).toString(QStringLiteral("IN")).trimmed().toUpper();
        emit remoteSetDirectionRequested(dir);
        sendAck(QStringLiteral("OK"), QStringLiteral("direction updated"));
    } else if (action == QStringLiteral("SLEEP_SCREEN")) {
        emit remoteScreenControlRequested(true);
        sendAck(QStringLiteral("OK"), QStringLiteral("screen sleep"));
    } else if (action == QStringLiteral("WAKE_SCREEN")) {
        emit remoteScreenControlRequested(false);
        sendAck(QStringLiteral("OK"), QStringLiteral("screen wake"));
    } else if (action == QStringLiteral("FORCE_RESYNC")) {
        syncNow();
        sendAck(QStringLiteral("OK"), QStringLiteral("sync triggered"));
    } else if (action == QStringLiteral("UPDATE_CONFIG")) {
        emit remoteConfigUpdateRequested(params);
        sendAck(QStringLiteral("OK"), QStringLiteral("config applied"));
    } else {
        sendAck(QStringLiteral("ERR"), QStringLiteral("unknown action"));
    }
}

void EdgeSyncManager::syncSnapshot()
{
    if (m_syncInFlight || !m_identity->isPaired()) {
        return;
    }
    m_syncInFlight = true;

    QNetworkRequest req = makeEdgeRequest(QStringLiteral("/api/v1/edge/sync/snapshot"));
    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_syncInFlight = false;
        updateServerTimeFromReply(reply->rawHeader("X-Server-Time-Ms"));

        if (reply->error() != QNetworkReply::NoError) {
            setHubOnline(false);
            setSyncStatusText(QStringLiteral("离线自治模式 · 使用本地底库 (%1 人)").arg(m_database->personCount()));
            return;
        }
        setHubOnline(true);

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject policy = obj.value(QStringLiteral("policy")).toObject();
        if (!policy.isEmpty()) {
            emit remoteConfigUpdateRequested(policy);
        }
        const qint64 snapSeq = obj.value(QStringLiteral("snapshot_seq")).toInteger(0);
        const QJsonArray items = obj.value(QStringLiteral("items")).toArray();

        if (m_database->applySnapshot(snapSeq, items)) {
            setSyncStatusText(QStringLiteral("全量同步完成 · seq=%1").arg(snapSeq));
            emit directoryUpdated();
            emit stateChanged();
        } else {
            setSyncStatusText(QStringLiteral("底库落盘失败: %1").arg(m_database->lastError()));
        }
    });
}

void EdgeSyncManager::syncChanges()
{
    if (m_syncInFlight || !m_identity->isPaired()) {
        return;
    }
    m_syncInFlight = true;

    const qint64 sinceSeq = m_database->lastSyncSeq();
    const QString path = QStringLiteral("/api/v1/edge/sync/changes?since_seq=%1&limit=200").arg(sinceSeq);
    QNetworkRequest req = makeEdgeRequest(path);

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_syncInFlight = false;
        updateServerTimeFromReply(reply->rawHeader("X-Server-Time-Ms"));

        if (reply->error() != QNetworkReply::NoError) {
            setHubOnline(false);
            setSyncStatusText(QStringLiteral("离线自治模式 · 使用本地底库 (%1 人)").arg(m_database->personCount()));
            return;
        }
        setHubOnline(true);

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject policy = obj.value(QStringLiteral("policy")).toObject();
        if (!policy.isEmpty()) {
            emit remoteConfigUpdateRequested(policy);
        }
        if (obj.value(QStringLiteral("full_resync_required")).toBool(false)) {
            syncSnapshot();
            return;
        }

        const qint64 nextSeq = obj.value(QStringLiteral("next_seq")).toInteger(m_database->lastSyncSeq());
        const bool hasMore = obj.value(QStringLiteral("has_more")).toBool(false);
        const QJsonArray changes = obj.value(QStringLiteral("changes")).toArray();

        if (!changes.isEmpty() || nextSeq != m_database->lastSyncSeq()) {
            if (m_database->applyIncrementalChanges(nextSeq, changes)) {
                if (!changes.isEmpty()) {
                    emit directoryUpdated();
                }
                setSyncStatusText(QStringLiteral("在线已同步 · seq=%1").arg(nextSeq));
                emit stateChanged();
            }
        } else {
            setSyncStatusText(QStringLiteral("在线已同步 · seq=%1").arg(nextSeq));
        }

        if (hasMore) {
            syncChanges();
        }
    });
}

void EdgeSyncManager::flushLogs()
{
    const QVariantList pending = m_database->fetchPendingOutboxLogs(50);
    if (pending.isEmpty()) {
        return;
    }
    m_outboxInFlight = true;

    QJsonArray arr;
    QMap<QString, QString> snapshotMap;
    QStringList attemptedUuids;
    for (const QVariant &v : pending) {
        const QVariantMap m = v.toMap();
        const QString logUuid = m.value(QStringLiteral("log_uuid")).toString();
        const QString snapPath = m.value(QStringLiteral("snapshot_path")).toString();
        const bool hasSnap = !snapPath.isEmpty() && QFile::exists(snapPath);
        if (hasSnap) {
            snapshotMap.insert(logUuid, snapPath);
        }
        attemptedUuids << logUuid;

        QJsonObject item;
        item[QStringLiteral("log_uuid")] = logUuid;
        const QString pu = m.value(QStringLiteral("person_uuid")).toString();
        if (!pu.isEmpty()) {
            item[QStringLiteral("person_uuid")] = pu;
        }
        item[QStringLiteral("person_name")] = m.value(QStringLiteral("person_name")).toString();
        item[QStringLiteral("direction")] = m.value(QStringLiteral("direction")).toString();
        item[QStringLiteral("event_type")] = m.value(QStringLiteral("event_type")).toString();
        item[QStringLiteral("liveness_status")] = m.value(QStringLiteral("liveness_status")).toString();
        item[QStringLiteral("liveness_score")] = m.value(QStringLiteral("liveness_score")).toDouble();
        item[QStringLiteral("similarity_score")] = m.value(QStringLiteral("similarity_score")).toDouble();
        item[QStringLiteral("occurred_at")] = m.value(QStringLiteral("occurred_at")).toLongLong();
        item[QStringLiteral("has_snapshot")] = hasSnap;
        arr.append(item);
    }

    QJsonObject bodyObj;
    bodyObj[QStringLiteral("logs")] = arr;

    QNetworkRequest req = makeEdgeRequest(QStringLiteral("/api/v1/edge/logs/batch"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QNetworkReply *reply = m_nam.post(req, toCompactJson(bodyObj));
    connect(reply, &QNetworkReply::finished, this, [this, reply, attemptedUuids, snapshotMap]() {
        reply->deleteLater();
        m_outboxInFlight = false;
        updateServerTimeFromReply(reply->rawHeader("X-Server-Time-Ms"));

        if (reply->error() != QNetworkReply::NoError) {
            setHubOnline(false);
            m_database->incrementOutboxLogRetry(attemptedUuids);
            return;
        }
        setHubOnline(true);

        const QJsonObject resObj = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonArray acceptedArr = resObj.value(QStringLiteral("accepted_uuids")).toArray();
        QStringList accepted;
        for (const QJsonValue &v : acceptedArr) {
            accepted << v.toString();
        }
        if (!accepted.isEmpty()) {
            m_database->markOutboxLogsSynced(accepted);
            emit outboxFlushed();
        }

        const QJsonObject urls = resObj.value(QStringLiteral("snapshot_upload_urls")).toObject();
        for (auto it = urls.constBegin(); it != urls.constEnd(); ++it) {
            const QString localPath = snapshotMap.value(it.key());
            if (!localPath.isEmpty()) {
                uploadSnapshotFile(it.value().toString(), localPath);
            }
        }
    });
}

void EdgeSyncManager::flushAlerts()
{
    const QVariantList pending = m_database->fetchPendingOutboxAlerts(50);
    if (pending.isEmpty()) {
        return;
    }

    QJsonArray arr;
    for (const QVariant &v : pending) {
        const QVariantMap m = v.toMap();
        QJsonObject item;
        item[QStringLiteral("alert_uuid")] = m.value(QStringLiteral("alert_uuid")).toString();
        item[QStringLiteral("alert_type")] = m.value(QStringLiteral("alert_type")).toString();
        item[QStringLiteral("severity")] = m.value(QStringLiteral("severity")).toString();
        item[QStringLiteral("detail_json")] = QJsonDocument::fromJson(m.value(QStringLiteral("detail_json")).toString().toUtf8()).object();
        item[QStringLiteral("occurred_at")] = m.value(QStringLiteral("occurred_at")).toLongLong();
        arr.append(item);
    }

    QJsonObject bodyObj;
    bodyObj[QStringLiteral("alerts")] = arr;

    QNetworkRequest req = makeEdgeRequest(QStringLiteral("/api/v1/edge/alerts/batch"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QNetworkReply *reply = m_nam.post(req, toCompactJson(bodyObj));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        const QJsonArray acceptedArr = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("accepted_uuids")).toArray();
        QStringList accepted;
        for (const QJsonValue &v : acceptedArr) {
            accepted << v.toString();
        }
        if (!accepted.isEmpty()) {
            m_database->markOutboxAlertsSynced(accepted);
        }
    });
}

void EdgeSyncManager::uploadSnapshotFile(const QString &uploadPath, const QString &localFilePath)
{
    auto *file = new QFile(localFilePath);
    if (!file->open(QIODevice::ReadOnly)) {
        delete file;
        return;
    }
    auto *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart imagePart;
    imagePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QStringLiteral("image/jpeg")));
    imagePart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant(QStringLiteral("form-data; name=\"snapshot\"; filename=\"snap.jpg\"")));
    imagePart.setBodyDevice(file);
    file->setParent(multiPart);
    multiPart->append(imagePart);

    QNetworkRequest req = makeEdgeRequest(uploadPath);
    QNetworkReply *reply = m_nam.post(req, multiPart);
    multiPart->setParent(reply);
    connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}

void EdgeSyncManager::setHubOnline(bool online)
{
    if (m_hubOnline == online) {
        return;
    }
    m_hubOnline = online;
    emit stateChanged();
}

void EdgeSyncManager::setSyncStatusText(const QString &text)
{
    if (m_syncStatusText == text) {
        return;
    }
    m_syncStatusText = text;
    emit stateChanged();
}

void EdgeSyncManager::updateServerTimeFromReply(const QByteArray &headerVal)
{
    if (headerVal.isEmpty()) {
        return;
    }
    bool ok = false;
    const qint64 serverMs = headerVal.toLongLong(&ok);
    if (ok && serverMs > 0) {
        m_serverTimeOffsetMs.store(serverMs - QDateTime::currentMSecsSinceEpoch());
    }
}

QNetworkRequest EdgeSyncManager::makeEdgeRequest(const QString &path) const
{
    const auto creds = m_identity->credentials();
    QNetworkRequest req(QUrl(m_identity->hubUrl() + path));
    req.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(creds.deviceToken).toUtf8());
    req.setRawHeader("X-Device-Id", creds.deviceId.toUtf8());
    req.setTransferTimeout(8000);
    return req;
}

void EdgeSyncManager::notifyMqttConnected()
{
    QMetaObject::invokeMethod(this, &EdgeSyncManager::onMqttConnectedInternal, Qt::QueuedConnection);
}

void EdgeSyncManager::notifyMqttConnectionLost(const QString &cause)
{
    QMetaObject::invokeMethod(
        this,
        [this, cause]() { onMqttConnectionLostInternal(cause); },
        Qt::QueuedConnection);
}

void EdgeSyncManager::notifyMqttMessage(const QString &topic, const QByteArray &payload)
{
    QMetaObject::invokeMethod(
        this,
        [this, topic, payload]() { onMqttMessageInternal(topic, payload); },
        Qt::QueuedConnection);
}
