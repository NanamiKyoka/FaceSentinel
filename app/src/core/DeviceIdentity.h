#pragma once

#include <QString>

class DeviceIdentity
{
public:
    struct Credentials {
        QString deviceId;
        QString deviceCode;
        QString buildingId;
        QString zoneId;
        QString direction;
        QString deviceToken;
    };

    void initialize();

    QString instanceId() const;
    QString dataDirectory() const;
    QString dbPath() const;
    QString snapshotsDirectory() const;
    QString hwUid() const;

    QString hubUrl() const;
    void setHubUrl(const QString &url);
    QString mqttBroker() const;
    void setMqttBroker(const QString &broker);
    QString mqttUser() const;
    QString mqttPass() const;
    void setMqttAuth(const QString &user, const QString &pass);

    bool isPaired() const;
    Credentials credentials() const;
    bool saveCredentials(const Credentials &creds);
    bool setDirection(const QString &direction);
    bool clearCredentials();

    quint16 suggestedHttpPort() const;
    quint16 suggestedWsPort() const;

private:
    QString resolveInstanceId() const;
    QString resolveHwUid() const;
    QString credentialsFilePath() const;
    bool loadFromDisk();
    bool writeToDisk() const;

    QString m_instanceId;
    QString m_dataDir;
    QString m_hwUid;
    QString m_hubUrl;
    QString m_mqttBroker;
    QString m_mqttUser;
    QString m_mqttPass;
    Credentials m_creds;
};
