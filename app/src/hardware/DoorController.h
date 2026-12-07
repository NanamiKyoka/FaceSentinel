#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>

class DoorController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool unlocked READ isUnlocked NOTIFY stateChanged)
    Q_PROPERTY(bool doorOpen READ isDoorOpen NOTIFY stateChanged)
    Q_PROPERTY(bool alarmActive READ isAlarmActive NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString lastActionReason READ lastActionReason NOTIFY stateChanged)
    Q_PROPERTY(bool hardwareGpioMode READ isHardwareGpioMode CONSTANT)

public:
    explicit DoorController(QObject *parent = nullptr);
    ~DoorController() override;

    bool isUnlocked() const;
    bool isDoorOpen() const;
    bool isAlarmActive() const;
    QString statusText() const;
    QString lastActionReason() const;
    bool isHardwareGpioMode() const;

    void setDoorOpenTimeoutSec(int sec);

    Q_INVOKABLE void unlockDoor(int durationMs = 3000, const QString &reason = QStringLiteral("人脸放行"));
    Q_INVOKABLE void lockDoor();
    Q_INVOKABLE void simulateDoorSensor(bool open);
    Q_INVOKABLE void triggerExitButton();

signals:
    void stateChanged();
    void doorTimeoutAlert(int openSeconds);
    void exitTriggered();

private slots:
    void onRelockTimeout();
    void onDoorWatchdogTick();

private:
    bool initGpio();
    void writeGpioRelay(bool unlock);
    void closeGpio();

    bool m_unlocked = false;
    bool m_doorOpen = false;
    bool m_alarmActive = false;
    bool m_timeoutAlertEmitted = false;
    QString m_lastReason = QStringLiteral("待机上锁");

    int m_gpioPin = -1;
    int m_gpioLineFd = -1;
    bool m_gpioActiveLow = false;
    QString m_unlockCmd;
    QString m_lockCmd;
    int m_doorOpenTimeoutSec = 10;

    QTimer m_relockTimer;
    QTimer m_watchdogTimer;
    QElapsedTimer m_doorOpenedTimer;
};
