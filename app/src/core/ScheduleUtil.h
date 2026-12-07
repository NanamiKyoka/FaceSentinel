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

inline bool parseHHmmMinutes(const QString &hhmm, int &minutesOut)
{
    const QTime t = QTime::fromString(hhmm.trimmed(), QStringLiteral("HH:mm"));
    if (!t.isValid()) {
        return false;
    }
    minutesOut = t.hour() * 60 + t.minute();
    return true;
}

inline int calculateCurfewLateMinutes(const QString &curfewStartHHmm,
                                      const QString &morningEndHHmm,
                                      qint64 nowSec)
{
    int curfewMin = 0;
    int morningMin = 0;
    if (!parseHHmmMinutes(curfewStartHHmm, curfewMin)
        || !parseHHmmMinutes(morningEndHHmm, morningMin)
        || curfewMin == morningMin) {
        return -1;
    }
    const QTime cur = QDateTime::fromSecsSinceEpoch(nowSec).time();
    const int curMin = cur.hour() * 60 + cur.minute();
    if (curfewMin > morningMin) {
        if (curMin >= curfewMin) {
            return curMin - curfewMin;
        }
        if (curMin < morningMin) {
            return (24 * 60 - curfewMin) + curMin;
        }
        return -1;
    }
    if (curMin >= curfewMin && curMin < morningMin) {
        return curMin - curfewMin;
    }
    return -1;
}
