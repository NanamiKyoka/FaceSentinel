#include "DatabaseManager.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

namespace {

QString nonNullText(const QString &value, const QString &fallback = QStringLiteral(""))
{
    if (value.isNull()) {
        return fallback;
    }
    return value;
}

} // namespace

DatabaseManager::DatabaseManager(QObject *parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("facesentinel_sqlite"))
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
            CREATE TABLE IF NOT EXISTS persons (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                uuid TEXT NOT NULL UNIQUE,
                name TEXT NOT NULL,
                employee_code TEXT NOT NULL DEFAULT '',
                department TEXT NOT NULL DEFAULT '',
                role TEXT NOT NULL DEFAULT 'member',
                photo_path TEXT NOT NULL DEFAULT '',
                is_active INTEGER NOT NULL DEFAULT 1,
                created_at TEXT NOT NULL DEFAULT (datetime('now', 'localtime'))
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS face_embeddings (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                person_id INTEGER NOT NULL,
                vector_blob BLOB NOT NULL,
                model_name TEXT NOT NULL DEFAULT 'sface_2021dec',
                created_at TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),
                FOREIGN KEY (person_id) REFERENCES persons(id) ON DELETE CASCADE
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS access_logs (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                person_id INTEGER,
                person_name TEXT NOT NULL DEFAULT '未知人员',
                liveness_status TEXT NOT NULL DEFAULT 'UNKNOWN',
                liveness_score REAL NOT NULL DEFAULT 0.0,
                similarity_score REAL NOT NULL DEFAULT 0.0,
                snapshot_path TEXT NOT NULL DEFAULT '',
                created_at TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),
                FOREIGN KEY (person_id) REFERENCES persons(id) ON DELETE SET NULL
            );
        )sql"),
        QStringLiteral(R"sql(
            CREATE TABLE IF NOT EXISTS system_config (
                key TEXT PRIMARY KEY,
                value TEXT NOT NULL
            );
        )sql")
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

int DatabaseManager::personCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM persons WHERE is_active = 1;")) && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

int DatabaseManager::todayAccessCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    if (query.exec(QStringLiteral(
            "SELECT COUNT(*) FROM access_logs WHERE date(created_at) = date('now', 'localtime');"))
        && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

int DatabaseManager::spoofBlockedCount() const
{
    if (!m_isOpen) {
        return 0;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    if (query.exec(QStringLiteral(
            "SELECT COUNT(*) FROM access_logs WHERE liveness_status IN ('PAPER_SPOOF', 'SCREEN_SPOOF');"))
        && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

QVariantList DatabaseManager::fetchPersons(int limit) const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }

    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "SELECT p.id, p.uuid, p.name, p.employee_code, p.department, p.role, p.created_at, "
        "(SELECT COUNT(*) FROM face_embeddings e WHERE e.person_id = p.id) AS embedding_count "
        "FROM persons p WHERE p.is_active = 1 ORDER BY p.id DESC LIMIT :limit;"));
    query.bindValue(QStringLiteral(":limit"), limit);

    if (!query.exec()) {
        return items;
    }

    while (query.next()) {
        QVariantMap row;
        row[QStringLiteral("id")] = query.value(0).toInt();
        row[QStringLiteral("uuid")] = query.value(1).toString();
        row[QStringLiteral("name")] = query.value(2).toString();
        row[QStringLiteral("employeeCode")] = query.value(3).toString();
        row[QStringLiteral("department")] = query.value(4).toString();
        row[QStringLiteral("role")] = query.value(5).toString();
        row[QStringLiteral("createdAt")] = query.value(6).toString();
        row[QStringLiteral("embeddingCount")] = query.value(7).toInt();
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

    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "SELECT id, person_id, person_name, liveness_status, liveness_score, similarity_score, created_at "
        "FROM access_logs ORDER BY id DESC LIMIT :limit;"));
    query.bindValue(QStringLiteral(":limit"), limit);

    if (!query.exec()) {
        return items;
    }

    while (query.next()) {
        QVariantMap row;
        row[QStringLiteral("id")] = query.value(0).toInt();
        row[QStringLiteral("personId")] = query.value(1).toInt();
        row[QStringLiteral("personName")] = query.value(2).toString();
        row[QStringLiteral("livenessStatus")] = query.value(3).toString();
        row[QStringLiteral("livenessScore")] = query.value(4).toDouble();
        row[QStringLiteral("similarityScore")] = query.value(5).toDouble();
        row[QStringLiteral("createdAt")] = query.value(6).toString();
        items.append(row);
    }

    return items;
}

QVariantList DatabaseManager::fetchAllEmbeddings() const
{
    QVariantList items;
    if (!m_isOpen) {
        return items;
    }

    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    if (!query.exec(QStringLiteral(
            "SELECT p.id, p.name, p.employee_code, p.department, e.vector_blob "
            "FROM face_embeddings e "
            "INNER JOIN persons p ON p.id = e.person_id "
            "WHERE p.is_active = 1;"))) {
        return items;
    }

    while (query.next()) {
        QVariantMap row;
        row[QStringLiteral("personId")] = query.value(0).toInt();
        row[QStringLiteral("name")] = query.value(1).toString();
        row[QStringLiteral("employeeCode")] = query.value(2).toString();
        row[QStringLiteral("department")] = query.value(3).toString();
        row[QStringLiteral("vectorBlob")] = query.value(4).toByteArray();
        items.append(row);
    }

    return items;
}

bool DatabaseManager::addPerson(const QString &name,
                                const QString &employeeCode,
                                const QString &department,
                                const QString &role,
                                QVariantMap *createdRecord)
{
    if (!m_isOpen || name.trimmed().isEmpty()) {
        return false;
    }

    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "INSERT INTO persons (uuid, name, employee_code, department, role) "
        "VALUES (:uuid, :name, :code, :dept, :role);"));
    query.bindValue(QStringLiteral(":uuid"), uuid);
    query.bindValue(QStringLiteral(":name"), nonNullText(name.trimmed()));
    query.bindValue(QStringLiteral(":code"), nonNullText(employeeCode.trimmed()));
    query.bindValue(QStringLiteral(":dept"), nonNullText(department.trimmed()));
    query.bindValue(QStringLiteral(":role"), nonNullText(role.trimmed(), QStringLiteral("member")));

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }

    if (createdRecord) {
        const int insertedId = query.lastInsertId().toInt();
        QSqlQuery fetch(QSqlDatabase::database(m_connectionName));
        fetch.prepare(QStringLiteral(
            "SELECT id, uuid, name, employee_code, department, role, is_active, created_at "
            "FROM persons WHERE id = :id;"));
        fetch.bindValue(QStringLiteral(":id"), insertedId);
        if (fetch.exec() && fetch.next()) {
            (*createdRecord)[QStringLiteral("id")] = fetch.value(0).toInt();
            (*createdRecord)[QStringLiteral("uuid")] = fetch.value(1).toString();
            (*createdRecord)[QStringLiteral("name")] = fetch.value(2).toString();
            (*createdRecord)[QStringLiteral("employee_code")] = fetch.value(3).toString();
            (*createdRecord)[QStringLiteral("department")] = fetch.value(4).toString();
            (*createdRecord)[QStringLiteral("role")] = fetch.value(5).toString();
            (*createdRecord)[QStringLiteral("is_active")] = fetch.value(6).toInt();
            (*createdRecord)[QStringLiteral("created_at")] = fetch.value(7).toString();
            (*createdRecord)[QStringLiteral("embedding_count")] = 0;
        }
    }

    return true;
}

bool DatabaseManager::saveEmbedding(int personId, const QByteArray &vectorBlob, const QString &modelName)
{
    if (!m_isOpen || personId <= 0 || vectorBlob.isEmpty()) {
        return false;
    }

    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "INSERT INTO face_embeddings (person_id, vector_blob, model_name) "
        "VALUES (:pid, :blob, :model);"));
    query.bindValue(QStringLiteral(":pid"), personId);
    query.bindValue(QStringLiteral(":blob"), vectorBlob);
    query.bindValue(QStringLiteral(":model"), nonNullText(modelName, QStringLiteral("sface_2021dec")));

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deletePerson(int personId, bool *found)
{
    if (!m_isOpen) {
        return false;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral("DELETE FROM persons WHERE id = :id;"));
    query.bindValue(QStringLiteral(":id"), personId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    const bool existed = query.numRowsAffected() > 0;
    if (found) {
        *found = existed;
    }
    return existed;
}

bool DatabaseManager::recordAccessLog(int personId,
                                      const QString &personName,
                                      const QString &livenessStatus,
                                      double livenessScore,
                                      double similarityScore,
                                      const QString &snapshotPath,
                                      QVariantMap *createdRecord)
{
    if (!m_isOpen) {
        return false;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "INSERT INTO access_logs (person_id, person_name, liveness_status, liveness_score, similarity_score, snapshot_path) "
        "VALUES (:pid, :pname, :lstatus, :lscore, :sscore, :spath);"));

    if (personId > 0) {
        query.bindValue(QStringLiteral(":pid"), personId);
    } else {
        query.bindValue(QStringLiteral(":pid"), QVariant(QMetaType::fromType<int>()));
    }
    query.bindValue(QStringLiteral(":pname"), nonNullText(personName, QStringLiteral("未知人员")));
    query.bindValue(QStringLiteral(":lstatus"), nonNullText(livenessStatus, QStringLiteral("UNKNOWN")));
    query.bindValue(QStringLiteral(":lscore"), livenessScore);
    query.bindValue(QStringLiteral(":sscore"), similarityScore);
    query.bindValue(QStringLiteral(":spath"), nonNullText(snapshotPath));

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }

    if (createdRecord) {
        const int insertedId = query.lastInsertId().toInt();
        QSqlQuery fetch(QSqlDatabase::database(m_connectionName));
        fetch.prepare(QStringLiteral(
            "SELECT id, person_id, person_name, liveness_status, liveness_score, similarity_score, snapshot_path, created_at "
            "FROM access_logs WHERE id = :id;"));
        fetch.bindValue(QStringLiteral(":id"), insertedId);
        if (fetch.exec() && fetch.next()) {
            (*createdRecord)[QStringLiteral("id")] = fetch.value(0).toInt();
            (*createdRecord)[QStringLiteral("person_id")] = fetch.value(1).isNull() ? QVariant() : fetch.value(1).toInt();
            (*createdRecord)[QStringLiteral("person_name")] = fetch.value(2).toString();
            (*createdRecord)[QStringLiteral("liveness_status")] = fetch.value(3).toString();
            (*createdRecord)[QStringLiteral("liveness_score")] = fetch.value(4).toDouble();
            (*createdRecord)[QStringLiteral("similarity_score")] = fetch.value(5).toDouble();
            (*createdRecord)[QStringLiteral("snapshot_path")] = fetch.value(6).toString();
            (*createdRecord)[QStringLiteral("created_at")] = fetch.value(7).toString();
        }
    }

    return true;
}
