#include "DoorController.h"

#include <QFile>

#include <algorithm>

DoorController::DoorController(QObject *parent)
    : QObject(parent)
{
    m_relockTimer.setSingleShot(true);
    connect(&m_relockTimer, &QTimer::timeout, this, &DoorController::onRelockTimeout);

    m_watchdogTimer.setInterval(1000);
    connect(&m_watchdogTimer, &QTimer::timeout, this, &DoorController::onDoorWatchdogTick);

    initGpio();
}

DoorController::~DoorController()
{
    writeGpioRelay(false);
    closeGpio();
}

bool DoorController::isUnlocked() const
{
    return m_unlocked;
}

bool DoorController::isDoorOpen() const
{
    return m_doorOpen;
}

bool DoorController::isAlarmActive() const
{
    return m_alarmActive;
}

QString DoorController::statusText() const
{
    if (m_alarmActive) {
        return QStringLiteral("告警: 门超时未关");
    }
    if (m_unlocked && m_doorOpen) {
        return QStringLiteral("已开锁 · 门开启");
    }
    if (m_unlocked) {
        return QStringLiteral("已开锁 · 待通行");
    }
    if (m_doorOpen) {
        return QStringLiteral("门未关闭");
    }
    return QStringLiteral("门禁已上锁");
}

QString DoorController::lastActionReason() const
{
    return m_lastReason;
}

bool DoorController::isHardwareGpioMode() const
{
    return m_gpioPin >= 0;
}

void DoorController::setDoorOpenTimeoutSec(int sec)
{
    m_doorOpenTimeoutSec = std::clamp(sec, 3, 120);
}

void DoorController::unlockDoor(int durationMs, const QString &reason)
{
    const int clampedMs = std::clamp(durationMs, 1000, 15000);
    m_unlocked = true;
    m_lastReason = reason;
    writeGpioRelay(true);
    m_relockTimer.start(clampedMs);
    emit stateChanged();
}

void DoorController::lockDoor()
{
    m_relockTimer.stop();
    if (!m_unlocked) {
        return;
    }
    m_unlocked = false;
    writeGpioRelay(false);
    emit stateChanged();
}

void DoorController::simulateDoorSensor(bool open)
{
    if (m_doorOpen == open) {
        return;
    }
    m_doorOpen = open;
    if (open) {
        m_doorOpenedTimer.restart();
        m_timeoutAlertEmitted = false;
        m_watchdogTimer.start();
    } else {
        m_watchdogTimer.stop();
        m_alarmActive = false;
        m_timeoutAlertEmitted = false;
    }
    emit stateChanged();
}

void DoorController::triggerExitButton()
{
    unlockDoor(3000, QStringLiteral("室内出门按钮"));
    emit exitTriggered();
}

void DoorController::onRelockTimeout()
{
    m_unlocked = false;
    writeGpioRelay(false);
    emit stateChanged();
}

void DoorController::onDoorWatchdogTick()
{
    if (!m_doorOpen) {
        m_watchdogTimer.stop();
        return;
    }
    const int openSec = static_cast<int>(m_doorOpenedTimer.elapsed() / 1000);
    if (openSec >= m_doorOpenTimeoutSec) {
        if (!m_alarmActive) {
            m_alarmActive = true;
            emit stateChanged();
        }
        if (!m_timeoutAlertEmitted) {
            m_timeoutAlertEmitted = true;
            emit doorTimeoutAlert(openSec);
        }
    }
}

bool DoorController::initGpio()
{
#ifdef Q_OS_LINUX
    bool ok = false;
    const int pin = qEnvironmentVariableIntValue("FACESENTINEL_GPIO_PIN", &ok);
    if (!ok || pin < 0) {
        return false;
    }
    const QString valPath = QStringLiteral("/sys/class/gpio/gpio%1/value").arg(pin);
    if (!QFile::exists(valPath)) {
        QFile exp(QStringLiteral("/sys/class/gpio/export"));
        if (exp.open(QIODevice::WriteOnly)) {
            exp.write(QByteArray::number(pin));
            exp.close();
        }
    }
    QFile dir(QStringLiteral("/sys/class/gpio/gpio%1/direction").arg(pin));
    if (dir.open(QIODevice::WriteOnly)) {
        dir.write("out");
        dir.close();
    }
    if (QFile::exists(valPath)) {
        m_gpioPin = pin;
        writeGpioRelay(false);
        return true;
    }
#endif
    return false;
}

void DoorController::writeGpioRelay(bool unlock)
{
#ifdef Q_OS_LINUX
    if (m_gpioPin < 0) {
        return;
    }
    QFile f(QStringLiteral("/sys/class/gpio/gpio%1/value").arg(m_gpioPin));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(unlock ? "1" : "0");
    }
#else
    Q_UNUSED(unlock);
#endif
}

void DoorController::closeGpio()
{
}
