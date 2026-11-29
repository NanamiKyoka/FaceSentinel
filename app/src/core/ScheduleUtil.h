#pragma once

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QTime>

inline bool isWithinDailySchedule(const QString &scheduleJson, qint64 nowSec)
{
    if (scheduleJson.isEmpty() || scheduleJson == QStringLiteral("{}")) {
        return true;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(scheduleJson.toUtf8());
    if (!doc.isObject()) {
        return true;
    }
    const QJsonObject obj = doc.object();
    const QString startStr = obj.value(QStringLiteral("start")).toString();
    const QString endStr = obj.value(QStringLiteral("end")).toString();
    if (startStr.isEmpty() || endStr.isEmpty()) {
        return true;
    }
    const QTime startTime = QTime::fromString(startStr, QStringLiteral("HH:mm"));
    const QTime endTime = QTime::fromString(endStr, QStringLiteral("HH:mm"));
    if (!startTime.isValid() || !endTime.isValid()) {
        return true;
    }
    const QTime cur = QDateTime::fromSecsSinceEpoch(nowSec).time();
    if (startTime <= endTime) {
        return cur >= startTime && cur <= endTime;
    }
    return cur >= startTime || cur <= endTime;
}
