#include "DoorController.h"

#include <QFile>
#include <QProcess>

#include <algorithm>

#ifdef Q_OS_LINUX
#include <cstring>
#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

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
    return m_gpioPin >= 0 || m_gpioLineFd >= 0 || !m_unlockCmd.isEmpty();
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
    m_gpioActiveLow = (qEnvironmentVariableIntValue("FACESENTINEL_GPIO_ACTIVE_LOW") == 1);
    m_unlockCmd = qEnvironmentVariable("FACESENTINEL_DOOR_UNLOCK_CMD").trimmed();
    m_lockCmd = qEnvironmentVariable("FACESENTINEL_DOOR_LOCK_CMD").trimmed();

#ifdef Q_OS_LINUX
    bool lineOk = false;
    const int gpioLine = qEnvironmentVariableIntValue("FACESENTINEL_GPIO_LINE", &lineOk);
    const QString gpioChip = qEnvironmentVariable("FACESENTINEL_GPIO_CHIP", QStringLiteral("/dev/gpiochip0")).trimmed();
    if (lineOk && gpioLine >= 0 && !gpioChip.isEmpty()) {
        const int chipFd = ::open(gpioChip.toUtf8().constData(), O_RDONLY | O_CLOEXEC);
        if (chipFd >= 0) {
            struct gpiohandle_request req{};
            req.lineoffsets[0] = static_cast<__u32>(gpioLine);
            req.flags = GPIOHANDLE_REQUEST_OUTPUT;
            req.default_values[0] = m_gpioActiveLow ? 1 : 0;
            std::strncpy(req.consumer_label, "facesentinel-door", sizeof(req.consumer_label) - 1);
            req.lines = 1;
            const int rc = ::ioctl(chipFd, GPIO_GET_LINEHANDLE_IOCTL, &req);
            ::close(chipFd);
            if (rc >= 0 && req.fd >= 0) {
                m_gpioLineFd = req.fd;
                writeGpioRelay(false);
                return true;
            }
        }
    }

    bool ok = false;
    const int pin = qEnvironmentVariableIntValue("FACESENTINEL_GPIO_PIN", &ok);
    if (ok && pin >= 0) {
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
    }
#endif

    return !m_unlockCmd.isEmpty();
}

void DoorController::writeGpioRelay(bool unlock)
{
    const bool level = m_gpioActiveLow ? !unlock : unlock;
#ifdef Q_OS_LINUX
    if (m_gpioLineFd >= 0) {
        struct gpiohandle_data data{};
        data.values[0] = level ? 1 : 0;
        ::ioctl(m_gpioLineFd, GPIOHANDLE_SET_LINE_VALUES_IOCTL, &data);
    }
    if (m_gpioPin >= 0) {
        QFile f(QStringLiteral("/sys/class/gpio/gpio%1/value").arg(m_gpioPin));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(level ? "1" : "0");
        }
    }
#endif

    const QString &cmd = unlock ? m_unlockCmd : m_lockCmd;
    if (!cmd.isEmpty()) {
#ifdef Q_OS_WIN
        QProcess::startDetached(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), cmd});
#else
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), cmd});
#endif
    }
}

void DoorController::closeGpio()
{
#ifdef Q_OS_LINUX
    if (m_gpioLineFd >= 0) {
        ::close(m_gpioLineFd);
        m_gpioLineFd = -1;
    }
#endif
}
