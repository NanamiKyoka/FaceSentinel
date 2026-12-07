#include <QtTest/QtTest>

#include "core/DeviceIdentity.h"
#include "core/ScheduleUtil.h"
#include "hardware/DoorController.h"
#include "storage/DatabaseManager.h"

#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimeZone>

class TestEdgeStorage : public QObject
{
    Q_OBJECT

private slots:
    void testDatabaseSnapshotIncrementalAndOutbox()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        DatabaseManager db;
        QVERIFY(db.initialize(QDir(tempDir.path()).filePath(QStringLiteral("edge_test.db"))));
        QVERIFY(db.isOpen());

        QVERIFY(db.setStateValue(QStringLiteral("cfg_liveness_threshold"), QStringLiteral("0.60")));
        QCOMPARE(db.getStateValue(QStringLiteral("cfg_liveness_threshold")), QStringLiteral("0.60"));

        QByteArray vec(128 * static_cast<int>(sizeof(float)), '\x01');
        QJsonObject embObj;
        embObj[QStringLiteral("embedding_uuid")] = QStringLiteral("emb-1");
        embObj[QStringLiteral("model_version")] = QStringLiteral("sface_2021dec");
        embObj[QStringLiteral("vector_b64")] = QString::fromLatin1(vec.toBase64());

        QJsonObject personObj;
        personObj[QStringLiteral("person_uuid")] = QStringLiteral("p-1");
        personObj[QStringLiteral("person_no")] = QStringLiteral("20260001");
        personObj[QStringLiteral("name")] = QStringLiteral("张三");
        personObj[QStringLiteral("person_type")] = QStringLiteral("STUDENT");
        personObj[QStringLiteral("room_no")] = QStringLiteral("301");
        personObj[QStringLiteral("valid_from")] = 1000;
        personObj[QStringLiteral("valid_to")] = 4000000000LL;
        personObj[QStringLiteral("schedule_json")] = QJsonObject{};

        QJsonObject snapItem;
        snapItem[QStringLiteral("person")] = personObj;
        snapItem[QStringLiteral("embeddings")] = QJsonArray{embObj};

        QVERIFY(db.applySnapshot(5, QJsonArray{snapItem}));
        QCOMPARE(db.lastSyncSeq(), 5LL);
        QCOMPARE(db.personCount(), 1);
        QCOMPARE(db.fetchAllEmbeddings().size(), 1);

        QJsonObject delChange;
        delChange[QStringLiteral("seq")] = 6;
        delChange[QStringLiteral("op")] = QStringLiteral("DELETE");
        delChange[QStringLiteral("person_uuid")] = QStringLiteral("p-1");
        QVERIFY(db.applyIncrementalChanges(6, QJsonArray{delChange}));
        QCOMPARE(db.lastSyncSeq(), 6LL);
        QCOMPARE(db.personCount(), 0);

        QVariantMap created;
        QVERIFY(db.recordOutboxLog(
            QString(), QStringLiteral("张三"), QStringLiteral("IN"),
            QStringLiteral("PASS"), QStringLiteral("REAL"), 0.92, 0.65,
            QDateTime::currentSecsSinceEpoch(), QString(), &created));
        QCOMPARE(db.pendingOutboxCount(), 1);
        QCOMPARE(db.todayAccessCount(), 1);

        const QVariantList pendingLogs = db.fetchPendingOutboxLogs(10);
        QCOMPARE(pendingLogs.size(), 1);
        const QString logUuid = pendingLogs.first().toMap().value(QStringLiteral("log_uuid")).toString();
        QVERIFY(db.markOutboxLogsSynced({logUuid}));
        QCOMPARE(db.pendingOutboxCount(), 0);

        QVERIFY(db.recordOutboxAlert(
            QStringLiteral("SPOOF_BURST"), QStringLiteral("CRITICAL"),
            QStringLiteral("{\"spoof_count\":3}"), QDateTime::currentSecsSinceEpoch()));
        const QVariantList pendingAlerts = db.fetchPendingOutboxAlerts(10);
        QCOMPARE(pendingAlerts.size(), 1);
        const QString alertUuid = pendingAlerts.first().toMap().value(QStringLiteral("alert_uuid")).toString();
        QVERIFY(db.markOutboxAlertsSynced({alertUuid}));
        QCOMPARE(db.fetchPendingOutboxAlerts(10).size(), 0);
    }

    void testDeviceIdentityPersistence()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        qputenv("FACESENTINEL_DATA_DIR", tempDir.path().toUtf8());
        qputenv("FACESENTINEL_INSTANCE_ID", "unit_in");

        DeviceIdentity id1;
        id1.initialize();
        QCOMPARE(id1.instanceId(), QStringLiteral("unit_in"));
        QVERIFY(id1.hwUid().endsWith(QStringLiteral(":unit_in")));
        QVERIFY(!id1.isPaired());

        id1.setHubUrl(QStringLiteral("http://192.168.31.10:8080/"));
        id1.setMqttBroker(QStringLiteral("tcp://192.168.31.10:1883"));
        id1.setMqttAuth(QStringLiteral("edge_u"), QStringLiteral("edge_p"));

        DeviceIdentity::Credentials creds;
        creds.deviceId = QStringLiteral("dev-123");
        creds.deviceCode = QStringLiteral("DORM-E3-IN");
        creds.buildingId = QStringLiteral("bldg-1");
        creds.zoneId = QStringLiteral("zone-1");
        creds.direction = QStringLiteral("IN");
        creds.deviceToken = QStringLiteral("secret-tok");
        QVERIFY(id1.saveCredentials(creds));

        qunsetenv("FACESENTINEL_HUB_URL");
        qunsetenv("FACESENTINEL_MQTT_BROKER");
        qunsetenv("FACESENTINEL_MQTT_USER");
        qunsetenv("FACESENTINEL_MQTT_PASS");

        DeviceIdentity id2;
        id2.initialize();
        QVERIFY(id2.isPaired());
        QCOMPARE(id2.hwUid(), id1.hwUid());
        QCOMPARE(id2.hubUrl(), QStringLiteral("http://192.168.31.10:8080"));
        QCOMPARE(id2.mqttBroker(), QStringLiteral("tcp://192.168.31.10:1883"));
        QCOMPARE(id2.mqttUser(), QStringLiteral("edge_u"));
        QCOMPARE(id2.mqttPass(), QStringLiteral("edge_p"));
        QCOMPARE(id2.credentials().deviceCode, QStringLiteral("DORM-E3-IN"));
        QCOMPARE(id2.credentials().direction, QStringLiteral("IN"));

        QVERIFY(id2.setDirection(QStringLiteral("OUT")));
        QCOMPARE(id2.credentials().direction, QStringLiteral("OUT"));
        QVERIFY(!id2.setDirection(QStringLiteral("INVALID")));
        QCOMPARE(id2.credentials().direction, QStringLiteral("OUT"));

        DeviceIdentity id3;
        id3.initialize();
        QCOMPARE(id3.credentials().direction, QStringLiteral("OUT"));

        QVERIFY(id2.clearCredentials());
        QVERIFY(!id2.isPaired());

        qunsetenv("FACESENTINEL_DATA_DIR");
        qunsetenv("FACESENTINEL_INSTANCE_ID");
    }

    void testDailyAndOvernightSchedules()
    {
        const qint64 morning = QDateTime(QDate(2026, 11, 30), QTime(9, 30)).toSecsSinceEpoch();
        const qint64 night = QDateTime(QDate(2026, 11, 30), QTime(23, 15)).toSecsSinceEpoch();
        const qint64 early = QDateTime(QDate(2026, 11, 30), QTime(5, 0)).toSecsSinceEpoch();

        const QString daySched = QStringLiteral("{\"start\":\"08:00\",\"end\":\"18:00\"}");
        QVERIFY(isWithinDailySchedule(daySched, morning));
        QVERIFY(!isWithinDailySchedule(daySched, night));

        const QString nightSched = QStringLiteral("{\"start\":\"22:00\",\"end\":\"06:00\"}");
        QVERIFY(isWithinDailySchedule(nightSched, night));
        QVERIFY(isWithinDailySchedule(nightSched, early));
        QVERIFY(!isWithinDailySchedule(nightSched, morning));

        QVERIFY(isWithinDailySchedule(QStringLiteral("{}"), morning));

        QCOMPARE(calculateCurfewLateMinutes(QStringLiteral("23:00"), QStringLiteral("05:30"), night), 15);
        QCOMPARE(calculateCurfewLateMinutes(QStringLiteral("23:00"), QStringLiteral("05:30"), early), 360);
        QCOMPARE(calculateCurfewLateMinutes(QStringLiteral("23:00"), QStringLiteral("05:30"), morning), -1);
    }

    void testDoorControllerStateAndTimeout()
    {
        DoorController door;
        door.setDoorOpenTimeoutSec(3);
        QVERIFY(!door.isUnlocked());

        door.unlockDoor(2000, QStringLiteral("test_unlock"));
        QVERIFY(door.isUnlocked());
        QCOMPARE(door.lastActionReason(), QStringLiteral("test_unlock"));

        door.lockDoor();
        QVERIFY(!door.isUnlocked());

        QSignalSpy spy(&door, &DoorController::doorTimeoutAlert);
        door.simulateDoorSensor(true);
        QVERIFY(door.isDoorOpen());
        QVERIFY(spy.wait(4200));
        QVERIFY(door.isAlarmActive());

        door.simulateDoorSensor(false);
        QVERIFY(!door.isDoorOpen());
        QVERIFY(!door.isAlarmActive());
    }
};

QTEST_MAIN(TestEdgeStorage)
#include "test_edge_storage.moc"
