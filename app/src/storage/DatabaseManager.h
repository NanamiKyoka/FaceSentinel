#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QString>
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

    int personCount() const;
    int todayAccessCount() const;
    int spoofBlockedCount() const;

    QVariantList fetchPersons(int limit = 100) const;
    QVariantList fetchRecentLogs(int limit = 50) const;
    QVariantList fetchAllEmbeddings() const;

    bool addPerson(const QString &name,
                   const QString &employeeCode,
                   const QString &department,
                   const QString &role = QStringLiteral("member"),
                   QVariantMap *createdRecord = nullptr);
    bool saveEmbedding(int personId,
                       const QByteArray &vectorBlob,
                       const QString &modelName = QStringLiteral("sface_2021dec"));
    bool deletePerson(int personId, bool *found = nullptr);

    bool recordAccessLog(int personId,
                         const QString &personName,
                         const QString &livenessStatus,
                         double livenessScore,
                         double similarityScore,
                         const QString &snapshotPath = QString(),
                         QVariantMap *createdRecord = nullptr);

private:
    bool ensureSchema();

    QString m_connectionName;
    QString m_dbPath;
    QString m_lastError;
    bool m_isOpen = false;
};
