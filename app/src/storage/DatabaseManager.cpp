#include "DatabaseManager.h"

#include <QByteArray>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

namespace {

QString nonNullText(const QString &value, const QString &fallback = QStringLiteral(""))
{
    const QString &chosen = value.isNull() ? fallback : value;
    return chosen.isNull() ? QStringLiteral("") : chosen;
}

} // namespace

DatabaseManager::DatabaseManager(QObject *parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("facesentinel_edge_sqlite_%1").arg(reinterpret_cast<quintptr>(this), 0, 16))
{
}

DatabaseManager::~DatabaseManager()
{
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool DatabaseManager::initialize(const QString &dbPathOverride)
{
    QString targetPath = dbPathOverride;
    if (targetPath.isEmpty()) {
        targetPath = qEnvironmentVariable("FACESENTINEL_DB_PATH");
    }
    if (targetPath.isEmpty()) {
        const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        targetPath = QDir(baseDir).filePath(QStringLiteral("facesentinel.db"));
    }

    const QFileInfo fi(targetPath);
    QDir().mkpath(fi.absolutePath());
    m_dbPath = fi.absoluteFilePath();

    QSqlDatabase db = QSqlDatabase::contains(m_connectionName)
        ? QSqlDatabase::database(m_connectionName)
        : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);

    db.setDatabaseName(m_dbPath);
    if (!db.open()) {
        m_lastError = db.lastError().text();
        m_isOpen = false;
        return false;
    }

    QSqlQuery pragma(db);
    pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL;"));
    pragma.exec(QStringLiteral("PRAGMA synchronous=NORMAL;"));
    pragma.exec(QStringLiteral("PRAGMA foreign_keys=ON;"));

    m_isOpen = ensureSchema();
    return m_isOpen;
}

bool DatabaseManager::ensureSchema()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery query(db);

    const QStringList ddlStatements = {
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS device_state (
                key TEXT PRIMARY KEY,
                value TEXT NOT NULL
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS local_persons (
                person_uuid TEXT PRIMARY KEY,
                person_no TEXT NOT NULL DEFAULT '',
                name TEXT NOT NULL,
                person_type TEXT NOT NULL DEFAULT 'STUDENT',
                room_no TEXT NOT NULL DEFAULT '',
                valid_from INTEGER NOT NULL DEFAULT 0,
                valid_to INTEGER NOT NULL DEFAULT 4102444799,
                schedule_json TEXT NOT NULL DEFAULT '{}',
                is_active INTEGER NOT NULL DEFAULT 1,
                updated_seq INTEGER NOT NULL DEFAULT 0
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS local_embeddings (
                embedding_uuid TEXT PRIMARY KEY,
                person_uuid TEXT NOT NULL,
                model_version TEXT NOT NULL DEFAULT 'sface_2021dec',
                vector_blob BLOB NOT NULL,
                FOREIGN KEY (person_uuid) REFERENCES local_persons(person_uuid) ON DELETE CASCADE
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS outbox_access_logs (
                log_uuid TEXT PRIMARY KEY,
                person_uuid TEXT NOT NULL DEFAULT '',
                person_name TEXT NOT NULL DEFAULT '未知人员',
                direction TEXT NOT NULL DEFAULT 'IN',
                event_type TEXT NOT NULL DEFAULT 'PASS',
                liveness_status TEXT NOT NULL DEFAULT 'UNKNOWN',
                liveness_score REAL NOT NULL DEFAULT 0.0,
                similarity_score REAL NOT NULL DEFAULT 0.0,
                snapshot_path TEXT NOT NULL DEFAULT '',
                occurred_at INTEGER NOT NULL,
                sync_state INTEGER NOT NULL DEFAULT 0,
                retry_count INTEGER NOT NULL DEFAULT 0
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS outbox_alerts (
                alert_uuid TEXT PRIMARY KEY,
                alert_type TEXT NOT NULL,
                severity TEXT NOT NULL DEFAULT 'WARN',
                detail_json TEXT NOT NULL DEFAULT '{}',
                occurred_at INTEGER NOT NULL,
                sync_state INTEGER NOT NULL DEFAULT 0
            );
        )sql"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_outbox_logs_sync ON outbox_access_logs(sync_state, occurred_at);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_outbox_logs_time ON outbox_access_logs(occurred_at DESC);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_local_emb_person ON local_embeddings(person_uuid);")
    };

    for (const QString &sql : ddlStatements) {
        if (!query.exec(sql)) {
            m_lastError = query.lastError().text();
            return false;
        }
    }
    return true;
}

bool DatabaseManager::isOpen() const
{
    return m_isOpen;
}

QString DatabaseManager::databasePath() const
{
    return m_dbPath;
}

QString DatabaseManager::lastError() const
{
    return m_lastError;
}

QString DatabaseManager::getStateValue(const QString &key, const QString &fallback) const
{
    if (!m_isOpen) {
        return fallback;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("SELECT value FROM device_state WHERE key = :k;"));
    q.bindValue(QStringLiteral(":k"), key);
    if (q.exec() && q.next()) {
        return q.value(0).toString();
    }
    return fallback;
}

bool DatabaseManager::setStateValue(const QString &key, const QString &value)
{
    if (!m_isOpen) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "INSERT INTO device_state (key, value) VALUES (:k, :v) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value;"));
    q.bindValue(QStringLiteral(":k"), key);
    q.bindValue(QStringLiteral(":v"), value);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        qWarning() << "setStateValue failed:" << m_lastError;
        return false;
    }
    return true;
}

qint64 DatabaseManager::lastSyncSeq() const
{
    bool ok = false;
    const qint64 seq = getStateValue(QStringLiteral("last_sync_seq"), QStringLiteral("0")).toLongLong(&ok);
    return ok ? seq : 0;
}

int DatabaseManager::personCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM local_persons WHERE is_active = 1;")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

int DatabaseManager::todayAccessCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    const qint64 startOfDay = QDateTime(QDate::currentDate(), QTime(0, 0, 0)).toSecsSinceEpoch();
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM outbox_access_logs WHERE occurred_at >= :ts;"));
    q.bindValue(QStringLiteral(":ts"), startOfDay);
    if (q.exec() && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

int DatabaseManager::spoofBlockedCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM outbox_access_logs WHERE event_type = 'SPOOF_BLOCKED';")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

int DatabaseManager::pendingOutboxCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM outbox_access_logs WHERE sync_state = 0;")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

QVariantList DatabaseManager::fetchPersons(int limit) const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT p.person_uuid, p.person_no, p.name, p.person_type, p.room_no, p.valid_from, p.valid_to, "
        "(SELECT COUNT(*) FROM local_embeddings e WHERE e.person_uuid = p.person_uuid) AS embedding_count "
        "FROM local_persons p WHERE p.is_active = 1 ORDER BY p.person_no ASC LIMIT :limit;"));
    q.bindValue(QStringLiteral(":limit"), limit);
    if (!q.exec()) {
        return items;
    }

    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("personUuid")] = q.value(0).toString();
        row[QStringLiteral("employeeCode")] = q.value(1).toString();
        row[QStringLiteral("name")] = q.value(2).toString();
        row[QStringLiteral("personType")] = q.value(3).toString();
        row[QStringLiteral("department")] = q.value(4).toString().isEmpty()
            ? q.value(3).toString()
            : QStringLiteral("%1 · %2").arg(q.value(3).toString(), q.value(4).toString());
        row[QStringLiteral("validFrom")] = q.value(5).toLongLong();
        row[QStringLiteral("validTo")] = q.value(6).toLongLong();
        row[QStringLiteral("embeddingCount")] = q.value(7).toInt();
        items.append(row);
    }
    return items;
}

QVariantList DatabaseManager::fetchRecentLogs(int limit) const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT log_uuid, person_uuid, person_name, direction, event_type, liveness_status, "
        "liveness_score, similarity_score, occurred_at, sync_state "
        "FROM outbox_access_logs ORDER BY occurred_at DESC LIMIT :limit;"));
    q.bindValue(QStringLiteral(":limit"), limit);
    if (!q.exec()) {
        return items;
    }

    while (q.next()) {
        QVariantMap row;
        const qint64 occurred = q.value(8).toLongLong();
        row[QStringLiteral("logUuid")] = q.value(0).toString();
        row[QStringLiteral("personUuid")] = q.value(1).toString();
        row[QStringLiteral("personName")] = q.value(2).toString();
        row[QStringLiteral("direction")] = q.value(3).toString();
        row[QStringLiteral("eventType")] = q.value(4).toString();
        row[QStringLiteral("livenessStatus")] = q.value(5).toString();
        row[QStringLiteral("livenessScore")] = q.value(6).toDouble();
        row[QStringLiteral("similarityScore")] = q.value(7).toDouble();
        row[QStringLiteral("createdAt")] = QDateTime::fromSecsSinceEpoch(occurred).toString(QStringLiteral("MM-dd HH:mm:ss"));
        row[QStringLiteral("syncState")] = q.value(9).toInt();
        items.append(row);
    }
    return items;
}

QVariantList DatabaseManager::fetchAllEmbeddings(const QString &modelVersion) const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT p.person_uuid, p.person_no, p.name, p.person_type, p.room_no, "
        "p.valid_from, p.valid_to, p.schedule_json, e.vector_blob "
        "FROM local_embeddings e "
        "INNER JOIN local_persons p ON p.person_uuid = e.person_uuid "
        "WHERE p.is_active = 1 AND e.model_version = :mv;"));
    q.bindValue(QStringLiteral(":mv"), modelVersion);
    if (!q.exec()) {
        return items;
    }

    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("personUuid")] = q.value(0).toString();
        row[QStringLiteral("personNo")] = q.value(1).toString();
        row[QStringLiteral("name")] = q.value(2).toString();
        row[QStringLiteral("personType")] = q.value(3).toString();
        row[QStringLiteral("roomNo")] = q.value(4).toString();
        row[QStringLiteral("validFrom")] = q.value(5).toLongLong();
        row[QStringLiteral("validTo")] = q.value(6).toLongLong();
        row[QStringLiteral("scheduleJson")] = q.value(7).toString();
        row[QStringLiteral("vectorBlob")] = q.value(8).toByteArray();
        items.append(row);
    }
    return items;
}

bool DatabaseManager::applySnapshot(qint64 snapshotSeq, const QJsonArray &items)
{
    if (!m_isOpen) {
        return false;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        m_lastError = db.lastError().text();
        return false;
    }

    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("DELETE FROM local_embeddings;"))
        || !q.exec(QStringLiteral("DELETE FROM local_persons;"))) {
        m_lastError = q.lastError().text();
        db.rollback();
        return false;
    }

    QSqlQuery insertPerson(db);
    insertPerson.prepare(QStringLiteral(
        "INSERT INTO local_persons "
        "(person_uuid, person_no, name, person_type, room_no, valid_from, valid_to, schedule_json, is_active, updated_seq) "
        "VALUES (:uuid, :pno, :name, :ptype, :room, :vf, :vt, :sched, 1, :seq);"));

    QSqlQuery insertEmb(db);
    insertEmb.prepare(QStringLiteral(
        "INSERT INTO local_embeddings (embedding_uuid, person_uuid, model_version, vector_blob) "
        "VALUES (:euuid, :puuid, :mv, :blob);"));

    for (const QJsonValue &val : items) {
        const QJsonObject item = val.toObject();
        const QJsonObject person = item.value(QStringLiteral("person")).toObject();
        const QString personUuid = person.value(QStringLiteral("person_uuid")).toString();
        if (personUuid.isEmpty()) {
            continue;
        }

        const QJsonValue schedVal = person.value(QStringLiteral("schedule_json"));
        const QString schedStr = schedVal.isObject()
            ? QString::fromUtf8(QJsonDocument(schedVal.toObject()).toJson(QJsonDocument::Compact))
            : QStringLiteral("{}");

        insertPerson.bindValue(QStringLiteral(":uuid"), personUuid);
        insertPerson.bindValue(QStringLiteral(":pno"), person.value(QStringLiteral("person_no")).toString());
        insertPerson.bindValue(QStringLiteral(":name"), person.value(QStringLiteral("name")).toString());
        insertPerson.bindValue(QStringLiteral(":ptype"), person.value(QStringLiteral("person_type")).toString(QStringLiteral("STUDENT")));
        insertPerson.bindValue(QStringLiteral(":room"), person.value(QStringLiteral("room_no")).toString());
        insertPerson.bindValue(QStringLiteral(":vf"), person.value(QStringLiteral("valid_from")).toInteger(0));
        insertPerson.bindValue(QStringLiteral(":vt"), person.value(QStringLiteral("valid_to")).toInteger(4102444799));
        insertPerson.bindValue(QStringLiteral(":sched"), schedStr);
        insertPerson.bindValue(QStringLiteral(":seq"), snapshotSeq);
        if (!insertPerson.exec()) {
            m_lastError = insertPerson.lastError().text();
            db.rollback();
            return false;
        }

        const QJsonArray embs = item.value(QStringLiteral("embeddings")).toArray();
        for (const QJsonValue &ev : embs) {
            const QJsonObject emb = ev.toObject();
            const QByteArray vec = QByteArray::fromBase64(emb.value(QStringLiteral("vector_b64")).toString().toLatin1());
            if (vec.isEmpty()) {
                continue;
            }
            insertEmb.bindValue(QStringLiteral(":euuid"), emb.value(QStringLiteral("embedding_uuid")).toString());
            insertEmb.bindValue(QStringLiteral(":puuid"), personUuid);
            insertEmb.bindValue(QStringLiteral(":mv"), emb.value(QStringLiteral("model_version")).toString(QStringLiteral("sface_2021dec")));
            insertEmb.bindValue(QStringLiteral(":blob"), vec);
            if (!insertEmb.exec()) {
                m_lastError = insertEmb.lastError().text();
                db.rollback();
                return false;
            }
        }
    }

    QSqlQuery stateQ(db);
    stateQ.prepare(QStringLiteral(
        "INSERT INTO device_state (key, value) VALUES ('last_sync_seq', :v) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value;"));
    stateQ.bindValue(QStringLiteral(":v"), QString::number(snapshotSeq));
    if (!stateQ.exec()) {
        m_lastError = stateQ.lastError().text();
        db.rollback();
        return false;
    }

    if (!db.commit()) {
        m_lastError = db.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::applyIncrementalChanges(qint64 nextSeq, const QJsonArray &changes)
{
    if (!m_isOpen) {
        return false;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        m_lastError = db.lastError().text();
        return false;
    }

    QSqlQuery delPerson(db);
    delPerson.prepare(QStringLiteral("DELETE FROM local_persons WHERE person_uuid = :uuid;"));

    QSqlQuery delEmbs(db);
    delEmbs.prepare(QStringLiteral("DELETE FROM local_embeddings WHERE person_uuid = :uuid;"));

    QSqlQuery upsertPerson(db);
    upsertPerson.prepare(QStringLiteral(
        "INSERT INTO local_persons "
        "(person_uuid, person_no, name, person_type, room_no, valid_from, valid_to, schedule_json, is_active, updated_seq) "
        "VALUES (:uuid, :pno, :name, :ptype, :room, :vf, :vt, :sched, 1, :seq) "
        "ON CONFLICT(person_uuid) DO UPDATE SET "
        "  person_no = excluded.person_no, name = excluded.name, person_type = excluded.person_type, "
        "  room_no = excluded.room_no, valid_from = excluded.valid_from, valid_to = excluded.valid_to, "
        "  schedule_json = excluded.schedule_json, is_active = 1, updated_seq = excluded.updated_seq;"));

    QSqlQuery insertEmb(db);
    insertEmb.prepare(QStringLiteral(
        "INSERT INTO local_embeddings (embedding_uuid, person_uuid, model_version, vector_blob) "
        "VALUES (:euuid, :puuid, :mv, :blob);"));

    for (const QJsonValue &val : changes) {
        const QJsonObject ch = val.toObject();
        const QString op = ch.value(QStringLiteral("op")).toString();
        const QString personUuid = ch.value(QStringLiteral("person_uuid")).toString();
        const qint64 seq = ch.value(QStringLiteral("seq")).toInteger(nextSeq);
        if (personUuid.isEmpty()) {
            continue;
        }

        if (op == QStringLiteral("DELETE")) {
            delPerson.bindValue(QStringLiteral(":uuid"), personUuid);
            if (!delPerson.exec()) {
                m_lastError = delPerson.lastError().text();
                db.rollback();
                return false;
            }
            continue;
        }

        const QJsonObject person = ch.value(QStringLiteral("person")).toObject();
        const QJsonValue schedVal = person.value(QStringLiteral("schedule_json"));
        const QString schedStr = schedVal.isObject()
            ? QString::fromUtf8(QJsonDocument(schedVal.toObject()).toJson(QJsonDocument::Compact))
            : QStringLiteral("{}");

        upsertPerson.bindValue(QStringLiteral(":uuid"), personUuid);
        upsertPerson.bindValue(QStringLiteral(":pno"), person.value(QStringLiteral("person_no")).toString());
        upsertPerson.bindValue(QStringLiteral(":name"), person.value(QStringLiteral("name")).toString());
        upsertPerson.bindValue(QStringLiteral(":ptype"), person.value(QStringLiteral("person_type")).toString(QStringLiteral("STUDENT")));
        upsertPerson.bindValue(QStringLiteral(":room"), person.value(QStringLiteral("room_no")).toString());
        upsertPerson.bindValue(QStringLiteral(":vf"), person.value(QStringLiteral("valid_from")).toInteger(0));
        upsertPerson.bindValue(QStringLiteral(":vt"), person.value(QStringLiteral("valid_to")).toInteger(4102444799));
        upsertPerson.bindValue(QStringLiteral(":sched"), schedStr);
        upsertPerson.bindValue(QStringLiteral(":seq"), seq);
        if (!upsertPerson.exec()) {
            m_lastError = upsertPerson.lastError().text();
            db.rollback();
            return false;
        }

        delEmbs.bindValue(QStringLiteral(":uuid"), personUuid);
        if (!delEmbs.exec()) {
            m_lastError = delEmbs.lastError().text();
            db.rollback();
            return false;
        }

        const QJsonArray embs = ch.value(QStringLiteral("embeddings")).toArray();
        for (const QJsonValue &ev : embs) {
            const QJsonObject emb = ev.toObject();
            const QByteArray vec = QByteArray::fromBase64(emb.value(QStringLiteral("vector_b64")).toString().toLatin1());
            if (vec.isEmpty()) {
                continue;
            }
            insertEmb.bindValue(QStringLiteral(":euuid"), emb.value(QStringLiteral("embedding_uuid")).toString());
            insertEmb.bindValue(QStringLiteral(":puuid"), personUuid);
            insertEmb.bindValue(QStringLiteral(":mv"), emb.value(QStringLiteral("model_version")).toString(QStringLiteral("sface_2021dec")));
            insertEmb.bindValue(QStringLiteral(":blob"), vec);
            if (!insertEmb.exec()) {
                m_lastError = insertEmb.lastError().text();
                db.rollback();
                return false;
            }
        }
    }

    QSqlQuery stateQ(db);
    stateQ.prepare(QStringLiteral(
        "INSERT INTO device_state (key, value) VALUES ('last_sync_seq', :v) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value;"));
    stateQ.bindValue(QStringLiteral(":v"), QString::number(nextSeq));
    if (!stateQ.exec()) {
        m_lastError = stateQ.lastError().text();
        db.rollback();
        return false;
    }

    if (!db.commit()) {
        m_lastError = db.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::clearSyncedDirectory()
{
    return applySnapshot(0, QJsonArray{});
}

bool DatabaseManager::upsertLocalPersonWithFeature(const QString &personNo,
                                                 const QString &name,
                                                 const QString &personType,
                                                 const QString &roomNo,
                                                 const QByteArray &vectorBlob,
                                                 QString *outPersonUuid)
{
    if (!m_isOpen || name.trimmed().isEmpty() || vectorBlob.isEmpty()) {
        return false;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        m_lastError = db.lastError().text();
        return false;
    }

    QString personUuid;
    const QString trimmedNo = personNo.trimmed();
    if (!trimmedNo.isEmpty()) {
        QSqlQuery findQ(db);
        findQ.prepare(QStringLiteral("SELECT person_uuid FROM local_persons WHERE person_no = :pno LIMIT 1;"));
        findQ.bindValue(QStringLiteral(":pno"), trimmedNo);
        if (findQ.exec() && findQ.next()) {
            personUuid = findQ.value(0).toString();
        }
    }
    if (personUuid.isEmpty()) {
        personUuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    const QString ptype = personType.trimmed().isEmpty() ? QStringLiteral("STUDENT") : personType.trimmed().toUpper();
    QSqlQuery upPerson(db);
    upPerson.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO local_persons "
        "(person_uuid, person_no, name, person_type, room_no, valid_from, valid_to, schedule_json, is_active, updated_seq) "
        "VALUES (:uuid, :pno, :name, :ptype, :room, 0, 4102444799, '{}', 1, 0);"));
    upPerson.bindValue(QStringLiteral(":uuid"), personUuid);
    upPerson.bindValue(QStringLiteral(":pno"), nonNullText(trimmedNo));
    upPerson.bindValue(QStringLiteral(":name"), nonNullText(name.trimmed()));
    upPerson.bindValue(QStringLiteral(":ptype"), ptype);
    upPerson.bindValue(QStringLiteral(":room"), nonNullText(roomNo.trimmed()));
    if (!upPerson.exec()) {
        m_lastError = upPerson.lastError().text();
        db.rollback();
        return false;
    }

    QSqlQuery delEmb(db);
    delEmb.prepare(QStringLiteral("DELETE FROM local_embeddings WHERE person_uuid = :puuid;"));
    delEmb.bindValue(QStringLiteral(":puuid"), personUuid);
    if (!delEmb.exec()) {
        m_lastError = delEmb.lastError().text();
        db.rollback();
        return false;
    }

    QSqlQuery insEmb(db);
    insEmb.prepare(QStringLiteral(
        "INSERT INTO local_embeddings (embedding_uuid, person_uuid, model_version, vector_blob) "
        "VALUES (:euuid, :puuid, 'sface_2021dec', :blob);"));
    insEmb.bindValue(QStringLiteral(":euuid"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    insEmb.bindValue(QStringLiteral(":puuid"), personUuid);
    insEmb.bindValue(QStringLiteral(":blob"), vectorBlob);
    if (!insEmb.exec()) {
        m_lastError = insEmb.lastError().text();
        db.rollback();
        return false;
    }

    if (!db.commit()) {
        m_lastError = db.lastError().text();
        db.rollback();
        return false;
    }
    if (outPersonUuid) {
        *outPersonUuid = personUuid;
    }
    return true;
}

bool DatabaseManager::deleteLocalPerson(const QString &personUuid)
{
    if (!m_isOpen || personUuid.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("DELETE FROM local_persons WHERE person_uuid = :uuid;"));
    q.bindValue(QStringLiteral(":uuid"), personUuid.trimmed());
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return q.numRowsAffected() > 0;
}

bool DatabaseManager::recordOutboxLog(const QString &personUuid,
                                      const QString &personName,
                                      const QString &direction,
                                      const QString &eventType,
                                      const QString &livenessStatus,
                                      double livenessScore,
                                      double similarityScore,
                                      qint64 occurredAtSec,
                                      const QString &snapshotPath,
                                      QVariantMap *createdRecord)
{
    if (!m_isOpen) {
        return false;
    }
    const QString logUuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "INSERT INTO outbox_access_logs "
        "(log_uuid, person_uuid, person_name, direction, event_type, liveness_status, "
        "liveness_score, similarity_score, snapshot_path, occurred_at, sync_state, retry_count) "
        "VALUES (:luuid, :puuid, :pname, :dir, :etype, :lstatus, :lscore, :sscore, :spath, :ts, 0, 0);"));
    q.bindValue(QStringLiteral(":luuid"), logUuid);
    q.bindValue(QStringLiteral(":puuid"), nonNullText(personUuid));
    q.bindValue(QStringLiteral(":pname"), nonNullText(personName, QStringLiteral("未知人员")));
    q.bindValue(QStringLiteral(":dir"), nonNullText(direction, QStringLiteral("IN")));
    q.bindValue(QStringLiteral(":etype"), nonNullText(eventType, QStringLiteral("PASS")));
    q.bindValue(QStringLiteral(":lstatus"), nonNullText(livenessStatus, QStringLiteral("UNKNOWN")));
    q.bindValue(QStringLiteral(":lscore"), livenessScore);
    q.bindValue(QStringLiteral(":sscore"), similarityScore);
    q.bindValue(QStringLiteral(":spath"), nonNullText(snapshotPath));
    q.bindValue(QStringLiteral(":ts"), occurredAtSec);

    if (!q.exec()) {
        m_lastError = q.lastError().text();
        qWarning() << "recordOutboxLog failed:" << m_lastError;
        return false;
    }

    if (createdRecord) {
        (*createdRecord)[QStringLiteral("log_uuid")] = logUuid;
        (*createdRecord)[QStringLiteral("person_uuid")] = personUuid;
        (*createdRecord)[QStringLiteral("person_name")] = personName;
        (*createdRecord)[QStringLiteral("event_type")] = eventType;
        (*createdRecord)[QStringLiteral("liveness_status")] = livenessStatus;
        (*createdRecord)[QStringLiteral("liveness_score")] = livenessScore;
        (*createdRecord)[QStringLiteral("similarity_score")] = similarityScore;
        (*createdRecord)[QStringLiteral("occurred_at")] = occurredAtSec;
    }
    return true;
}

QVariantList DatabaseManager::fetchPendingOutboxLogs(int limit) const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT log_uuid, person_uuid, person_name, direction, event_type, liveness_status, "
        "liveness_score, similarity_score, snapshot_path, occurred_at "
        "FROM outbox_access_logs WHERE sync_state = 0 ORDER BY occurred_at ASC LIMIT :limit;"));
    q.bindValue(QStringLiteral(":limit"), limit);
    if (!q.exec()) {
        return items;
    }
    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("log_uuid")] = q.value(0).toString();
        row[QStringLiteral("person_uuid")] = q.value(1).toString();
        row[QStringLiteral("person_name")] = q.value(2).toString();
        row[QStringLiteral("direction")] = q.value(3).toString();
        row[QStringLiteral("event_type")] = q.value(4).toString();
        row[QStringLiteral("liveness_status")] = q.value(5).toString();
        row[QStringLiteral("liveness_score")] = q.value(6).toDouble();
        row[QStringLiteral("similarity_score")] = q.value(7).toDouble();
        row[QStringLiteral("snapshot_path")] = q.value(8).toString();
        row[QStringLiteral("occurred_at")] = q.value(9).toLongLong();
        items.append(row);
    }
    return items;
}

bool DatabaseManager::markOutboxLogsSynced(const QStringList &logUuids)
{
    if (!m_isOpen || logUuids.isEmpty()) {
        return true;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        return false;
    }
    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE outbox_access_logs SET sync_state = 1 WHERE log_uuid = :u;"));
    for (const QString &u : logUuids) {
        q.bindValue(QStringLiteral(":u"), u);
        if (!q.exec()) {
            db.rollback();
            return false;
        }
    }
    return db.commit();
}

bool DatabaseManager::incrementOutboxLogRetry(const QStringList &logUuids)
{
    if (!m_isOpen || logUuids.isEmpty()) {
        return true;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        return false;
    }
    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE outbox_access_logs SET retry_count = retry_count + 1 WHERE log_uuid = :u;"));
    for (const QString &u : logUuids) {
        q.bindValue(QStringLiteral(":u"), u);
        if (!q.exec()) {
            db.rollback();
            return false;
        }
    }
    return db.commit();
}

bool DatabaseManager::recordOutboxAlert(const QString &alertType,
                                        const QString &severity,
                                        const QString &detailJson,
                                        qint64 occurredAtSec)
{
    if (!m_isOpen) {
        return false;
    }
    const QString alertUuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "INSERT INTO outbox_alerts (alert_uuid, alert_type, severity, detail_json, occurred_at, sync_state) "
        "VALUES (:u, :t, :s, :d, :ts, 0);"));
    q.bindValue(QStringLiteral(":u"), alertUuid);
    q.bindValue(QStringLiteral(":t"), alertType);
    q.bindValue(QStringLiteral(":s"), severity);
    q.bindValue(QStringLiteral(":d"), detailJson.isEmpty() ? QStringLiteral("{}") : detailJson);
    q.bindValue(QStringLiteral(":ts"), occurredAtSec);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        qWarning() << "recordOutboxAlert failed:" << m_lastError;
        return false;
    }
    return true;
}

QVariantList DatabaseManager::fetchPendingOutboxAlerts(int limit) const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT alert_uuid, alert_type, severity, detail_json, occurred_at "
        "FROM outbox_alerts WHERE sync_state = 0 ORDER BY occurred_at ASC LIMIT :limit;"));
    q.bindValue(QStringLiteral(":limit"), limit);
    if (!q.exec()) {
        return items;
    }
    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("alert_uuid")] = q.value(0).toString();
        row[QStringLiteral("alert_type")] = q.value(1).toString();
        row[QStringLiteral("severity")] = q.value(2).toString();
        row[QStringLiteral("detail_json")] = q.value(3).toString();
        row[QStringLiteral("occurred_at")] = q.value(4).toLongLong();
        items.append(row);
    }
    return items;
}

bool DatabaseManager::markOutboxAlertsSynced(const QStringList &alertUuids)
{
    if (!m_isOpen || alertUuids.isEmpty()) {
        return true;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        return false;
    }
    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE outbox_alerts SET sync_state = 1 WHERE alert_uuid = :u;"));
    for (const QString &u : alertUuids) {
        q.bindValue(QStringLiteral(":u"), u);
        if (!q.exec()) {
            db.rollback();
            return false;
        }
    }
    return db.commit();
}

void DatabaseManager::pruneSyncedSnapshots(const QString &snapshotsDir, qint64 maxBytes, int maxDays)
{
    QDir dir(snapshotsDir);
    if (!dir.exists()) {
        return;
    }
    QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Time | QDir::Reversed);
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-maxDays);
    qint64 totalBytes = 0;
    for (const QFileInfo &fi : files) {
        totalBytes += fi.size();
    }
    for (const QFileInfo &fi : files) {
        if (fi.lastModified() < cutoff || totalBytes > maxBytes) {
            const qint64 sz = fi.size();
            if (QFile::remove(fi.absoluteFilePath())) {
                totalBytes = std::max<qint64>(0, totalBytes - sz);
            }
        }
    }
}
