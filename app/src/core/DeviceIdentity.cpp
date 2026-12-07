#include "DeviceIdentity.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUuid>

#include <algorithm>

namespace {

QString readTrimmedTextFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    QByteArray raw = f.readAll();
    raw.replace('\0', "");
    return QString::fromUtf8(raw).trimmed();
}

QString firstPhysicalMacAddress()
{
#ifdef Q_OS_LINUX
    const QDir netDir(QStringLiteral("/sys/class/net"));
    QStringList ifaces = netDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    auto isVirtual = [](const QString &name) {
        return name == QStringLiteral("lo")
            || name.startsWith(QStringLiteral("docker"))
            || name.startsWith(QStringLiteral("veth"))
            || name.startsWith(QStringLiteral("br-"))
            || name.startsWith(QStringLiteral("virbr"))
            || name.startsWith(QStringLiteral("tun"))
            || name.startsWith(QStringLiteral("tap"));
    };

    for (const QString &iface : ifaces) {
        if (isVirtual(iface) || iface.startsWith(QStringLiteral("wl"))) {
            continue;
        }
        QString mac = readTrimmedTextFile(netDir.filePath(iface + QStringLiteral("/address")));
        mac.replace(':', "");
        if (!mac.isEmpty() && mac != QStringLiteral("000000000000")) {
            return mac;
        }
    }
    for (const QString &iface : ifaces) {
        if (isVirtual(iface)) {
            continue;
        }
        QString mac = readTrimmedTextFile(netDir.filePath(iface + QStringLiteral("/address")));
        mac.replace(':', "");
        if (!mac.isEmpty() && mac != QStringLiteral("000000000000")) {
            return mac;
        }
    }
#endif
    return {};
}

} // namespace

void DeviceIdentity::initialize()
{
    m_instanceId = resolveInstanceId();

    QString baseDir = qEnvironmentVariable("FACESENTINEL_DATA_DIR");
    if (baseDir.isEmpty()) {
        baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (!m_instanceId.isEmpty()) {
            baseDir = QDir(baseDir).filePath(QStringLiteral("instances/") + m_instanceId);
        }
    }
    QDir().mkpath(baseDir);
    m_dataDir = QDir(baseDir).absolutePath();
    QDir().mkpath(snapshotsDirectory());

    m_hwUid = resolveHwUid();
    m_hubUrl = qEnvironmentVariable("FACESENTINEL_HUB_URL", QStringLiteral("http://127.0.0.1:8080"));
    if (m_hubUrl.endsWith('/')) {
        m_hubUrl.chop(1);
    }
    m_mqttBroker = qEnvironmentVariable("FACESENTINEL_MQTT_BROKER", QStringLiteral("tcp://127.0.0.1:1883"));
    m_mqttUser = qEnvironmentVariable("FACESENTINEL_MQTT_USER").trimmed();
    m_mqttPass = qEnvironmentVariable("FACESENTINEL_MQTT_PASS");

    loadFromDisk();
    if (!QFile::exists(credentialsFilePath())) {
        writeToDisk();
    }
}

QString DeviceIdentity::instanceId() const
{
    return m_instanceId;
}

QString DeviceIdentity::dataDirectory() const
{
    return m_dataDir;
}

QString DeviceIdentity::dbPath() const
{
    const QString overridePath = qEnvironmentVariable("FACESENTINEL_DB_PATH");
    if (!overridePath.isEmpty() && m_instanceId.isEmpty()) {
        return overridePath;
    }
    return QDir(m_dataDir).filePath(QStringLiteral("facesentinel.db"));
}

QString DeviceIdentity::snapshotsDirectory() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("snapshots"));
}

QString DeviceIdentity::hwUid() const
{
    return m_hwUid;
}

QString DeviceIdentity::hubUrl() const
{
    return m_hubUrl;
}

void DeviceIdentity::setHubUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    m_hubUrl = trimmed;
    if (m_hubUrl.endsWith('/')) {
        m_hubUrl.chop(1);
    }
    writeToDisk();
}

QString DeviceIdentity::mqttBroker() const
{
    return m_mqttBroker;
}

void DeviceIdentity::setMqttBroker(const QString &broker)
{
    const QString trimmed = broker.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    m_mqttBroker = trimmed;
    writeToDisk();
}

QString DeviceIdentity::mqttUser() const
{
    return m_mqttUser;
}

QString DeviceIdentity::mqttPass() const
{
    return m_mqttPass;
}

void DeviceIdentity::setMqttAuth(const QString &user, const QString &pass)
{
    m_mqttUser = user.trimmed();
    m_mqttPass = pass;
    writeToDisk();
}

bool DeviceIdentity::isPaired() const
{
    return !m_creds.deviceId.isEmpty() && !m_creds.deviceToken.isEmpty();
}

DeviceIdentity::Credentials DeviceIdentity::credentials() const
{
    return m_creds;
}

bool DeviceIdentity::saveCredentials(const Credentials &creds)
{
    m_creds = creds;
    return writeToDisk();
}

bool DeviceIdentity::setDirection(const QString &direction)
{
    const QString norm = direction.trimmed().toUpper();
    if (norm != QStringLiteral("IN") && norm != QStringLiteral("OUT") && norm != QStringLiteral("BOTH")) {
        return false;
    }
    if (m_creds.direction == norm) {
        return true;
    }
    m_creds.direction = norm;
    return writeToDisk();
}

bool DeviceIdentity::clearCredentials()
{
    m_creds = Credentials{};
    return writeToDisk();
}

quint16 DeviceIdentity::suggestedHttpPort() const
{
    if (m_instanceId.isEmpty()) {
        return 8000;
    }
    return static_cast<quint16>(8100 + (qHash(m_instanceId) % 800));
}

quint16 DeviceIdentity::suggestedWsPort() const
{
    return static_cast<quint16>(suggestedHttpPort() + 1);
}

QString DeviceIdentity::resolveInstanceId() const
{
    const QString envId = qEnvironmentVariable("FACESENTINEL_INSTANCE_ID").trimmed();
    if (!envId.isEmpty()) {
        return envId;
    }
    if (QCoreApplication::instance()) {
        const QStringList args = QCoreApplication::arguments();
        for (int i = 1; i < args.size(); ++i) {
            if (args[i].startsWith(QStringLiteral("--instance="))) {
                return args[i].mid(11).trimmed();
            }
            if (args[i] == QStringLiteral("--instance") && (i + 1) < args.size()) {
                return args[i + 1].trimmed();
            }
        }
    }
    return {};
}

QString DeviceIdentity::resolveHwUid() const
{
    QString baseId;
#ifdef Q_OS_LINUX
    baseId = readTrimmedTextFile(QStringLiteral("/proc/device-tree/serial-number"));
    if (baseId.isEmpty()) {
        baseId = readTrimmedTextFile(QStringLiteral("/etc/machine-id"));
    }
    if (baseId.isEmpty()) {
        baseId = firstPhysicalMacAddress();
    }
#endif
    if (baseId.isEmpty()) {
        baseId = QString::fromLatin1(QSysInfo::machineUniqueId());
    }
    if (baseId.isEmpty()) {
        baseId = QSysInfo::machineHostName();
    }
    if (baseId.isEmpty()) {
        baseId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    if (!m_instanceId.isEmpty()) {
        return QStringLiteral("%1:%2").arg(baseId, m_instanceId);
    }
    return baseId;
}

QString DeviceIdentity::credentialsFilePath() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("device.json"));
}

bool DeviceIdentity::loadFromDisk()
{
    QFile f(credentialsFilePath());
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString savedHwUid = obj.value(QStringLiteral("hw_uid")).toString().trimmed();
    if (!savedHwUid.isEmpty()) {
        if (m_instanceId.isEmpty() || savedHwUid.endsWith(QStringLiteral(":") + m_instanceId)) {
            m_hwUid = savedHwUid;
        }
    }

    const QString savedHub = obj.value(QStringLiteral("hub_url")).toString().trimmed();
    const QString savedMqtt = obj.value(QStringLiteral("mqtt_broker")).toString().trimmed();
    const QString savedMqttUser = obj.value(QStringLiteral("mqtt_user")).toString().trimmed();
    const QString savedMqttPass = obj.value(QStringLiteral("mqtt_pass")).toString();
    if (!savedHub.isEmpty() && qEnvironmentVariableIsEmpty("FACESENTINEL_HUB_URL")) {
        m_hubUrl = savedHub;
    }
    if (!savedMqtt.isEmpty() && qEnvironmentVariableIsEmpty("FACESENTINEL_MQTT_BROKER")) {
        m_mqttBroker = savedMqtt;
    }
    if (!savedMqttUser.isEmpty() && qEnvironmentVariableIsEmpty("FACESENTINEL_MQTT_USER")) {
        m_mqttUser = savedMqttUser;
        m_mqttPass = savedMqttPass;
    }

    m_creds.deviceId = obj.value(QStringLiteral("device_id")).toString();
    m_creds.deviceCode = obj.value(QStringLiteral("device_code")).toString();
    m_creds.buildingId = obj.value(QStringLiteral("building_id")).toString();
    m_creds.zoneId = obj.value(QStringLiteral("zone_id")).toString();
    m_creds.direction = obj.value(QStringLiteral("direction")).toString();
    m_creds.deviceToken = obj.value(QStringLiteral("device_token")).toString();
    return isPaired();
}

bool DeviceIdentity::writeToDisk() const
{
    QJsonObject obj;
    obj[QStringLiteral("hw_uid")] = m_hwUid;
    obj[QStringLiteral("hub_url")] = m_hubUrl;
    obj[QStringLiteral("mqtt_broker")] = m_mqttBroker;
    if (!m_mqttUser.isEmpty()) {
        obj[QStringLiteral("mqtt_user")] = m_mqttUser;
        obj[QStringLiteral("mqtt_pass")] = m_mqttPass;
    }
    obj[QStringLiteral("device_id")] = m_creds.deviceId;
    obj[QStringLiteral("device_code")] = m_creds.deviceCode;
    obj[QStringLiteral("building_id")] = m_creds.buildingId;
    obj[QStringLiteral("zone_id")] = m_creds.zoneId;
    obj[QStringLiteral("direction")] = m_creds.direction;
    obj[QStringLiteral("device_token")] = m_creds.deviceToken;

    QFile f(credentialsFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}
