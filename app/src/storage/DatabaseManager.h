#pragma once

#include <QJsonArray>
#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class DatabaseManager : public QObject
{
    Q_OBJECT

public:
    explicit DatabaseManager(QObject *parent = nullptr);
    ~DatabaseManager() override;

    bool initialize(const QString &dbPathOverride = QString());
    bool isOpen() const;
    QString databasePath() const;
    QString lastError() const;

    QString getStateValue(const QString &key, const QString &fallback = QString()) const;
    bool setStateValue(const QString &key, const QString &value);
    qint64 lastSyncSeq() const;

    int personCount() const;
    int todayAccessCount() const;
    int spoofBlockedCount() const;
    int pendingOutboxCount() const;

    QVariantList fetchPersons(int limit = 100) const;
    QVariantList fetchRecentLogs(int limit = 50) const;
    QVariantList fetchAllEmbeddings(const QString &modelVersion = QStringLiteral("sface_2021dec")) const;

    bool applySnapshot(qint64 snapshotSeq, const QJsonArray &items);
    bool applyIncrementalChanges(qint64 nextSeq, const QJsonArray &changes);
    bool clearSyncedDirectory();
    bool upsertLocalPersonWithFeature(const QString &personNo,
                                      const QString &name,
                                      const QString &personType,
                                      const QString &roomNo,
                                      const QByteArray &vectorBlob,
                                      QString *outPersonUuid = nullptr);
    bool deleteLocalPerson(const QString &personUuid);

    bool recordOutboxLog(const QString &personUuid,
                         const QString &personName,
                         const QString &direction,
                         const QString &eventType,
                         const QString &livenessStatus,
                         double livenessScore,
                         double similarityScore,
                         qint64 occurredAtSec,
                         const QString &snapshotPath = QString(),
                         QVariantMap *createdRecord = nullptr);

    QVariantList fetchPendingOutboxLogs(int limit = 100) const;
    bool markOutboxLogsSynced(const QStringList &logUuids);
    bool incrementOutboxLogRetry(const QStringList &logUuids);

    bool recordOutboxAlert(const QString &alertType,
                           const QString &severity,
                           const QString &detailJson,
                           qint64 occurredAtSec);
    QVariantList fetchPendingOutboxAlerts(int limit = 50) const;
    bool markOutboxAlertsSynced(const QStringList &alertUuids);

    void pruneSyncedSnapshots(const QString &snapshotsDir, qint64 maxBytes = 1024LL * 1024LL * 1024LL, int maxDays = 14);

private:
    bool ensureSchema();

    QString m_connectionName;
    QString m_dbPath;
    QString m_lastError;
    bool m_isOpen = false;
};
