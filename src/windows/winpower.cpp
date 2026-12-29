#include "winpower.hpp"

#include <qdebug.h>

#include <windows.h>
#include <powrprof.h>
#include <reason.h>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

WinPower::WinPower(QObject* parent)
    : QObject(parent) {
    connect(&m_fastTimer, &QTimer::timeout, this, &WinPower::poll);
    m_fastTimer.setInterval(1000);
    m_fastTimer.start();

    connect(&m_slowTimer, &QTimer::timeout, this, &WinPower::refresh);
    m_slowTimer.setInterval(5000);
    m_slowTimer.start();

    refresh();
}

void WinPower::refresh() {
    SYSTEM_POWER_STATUS status;
    if (GetSystemPowerStatus(&status)) {
        const int newPercent = status.BatteryLifePercent > 100 ? 0 : status.BatteryLifePercent;
        const int newFlag = status.BatteryFlag;
        const int newAc = status.ACLineStatus;
        const int newTime = status.BatteryLifeTime == 0xFFFFFFFF ? -1 : static_cast<int>(status.BatteryLifeTime);

        if (m_batteryPercent != newPercent || m_batteryFlag != newFlag || m_acLine != newAc ||
            m_batteryTimeRemaining != newTime) {
            m_batteryPercent = newPercent;
            m_batteryFlag = newFlag;
            m_acLine = newAc;
            m_batteryTimeRemaining = newTime;
            emit batteryInfoChanged();
        }
    }
    poll();
}

void WinPower::poll() {
    LASTINPUTINFO info = { sizeof(LASTINPUTINFO), 0 };
    int newIdle = 0;
    if (GetLastInputInfo(&info)) {
        const DWORD now = GetTickCount();
        newIdle = now >= info.dwTime ? static_cast<int>((now - info.dwTime) / 1000) : 0;
    }
    if (m_idleSeconds != newIdle) {
        m_idleSeconds = newIdle;
        emit idleSecondsChanged();
    }
}

bool WinPower::batteryPresent() const {
    return m_batteryFlag != 128; // 128 = no system battery
}

int WinPower::batteryPercent() const {
    return m_batteryPercent;
}

bool WinPower::batteryCharging() const {
    return m_batteryFlag == 8;
}

bool WinPower::acOnline() const {
    return m_acLine == 1;
}

int WinPower::batteryTimeRemaining() const {
    return m_batteryTimeRemaining;
}

int WinPower::idleSeconds() const {
    return m_idleSeconds;
}

bool WinPower::allowDestructiveActions() const {
    return m_allowDestructive;
}

void WinPower::setAllowDestructiveActions(bool allow) {
    if (m_allowDestructive == allow)
        return;
    m_allowDestructive = allow;
    emit allowDestructiveActionsChanged();
}

bool WinPower::idleInhibited() const {
    return m_idleInhibited;
}

void WinPower::setIdleInhibited(bool inhibit) {
    if (m_idleInhibited == inhibit)
        return;
    // ES_CONTINUOUS must be re-set on every call; previously returned state is
    // replaced entirely.
    const EXECUTION_STATE prev =
        SetThreadExecutionState(ES_CONTINUOUS | (inhibit ? ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : 0));
    if (!prev) {
        qWarning() << "[WinPower] SetThreadExecutionState failed";
        return;
    }
    m_idleInhibited = inhibit;
    emit idleInhibitedChanged();
}

void WinPower::lock() {
    LockWorkStation();
}

void WinPower::logout() {
    if (!m_allowDestructive) {
        emit actionBlocked(u"logout"_s);
        return;
    }
    ExitWindowsEx(EWX_LOGOFF, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER);
}
void WinPower::reboot() {
    if (!m_allowDestructive) {
        emit actionBlocked(u"reboot"_s);
        return;
    }
    if (!ExitWindowsEx(EWX_REBOOT | EWX_FORCEIFHUNG, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER))
        qWarning() << "[WinPower] reboot failed, err =" << GetLastError();
}

void WinPower::shutdown() {
    if (!m_allowDestructive) {
        emit actionBlocked(u"shutdown"_s);
        return;
    }
    if (!ExitWindowsEx(EWX_SHUTDOWN | EWX_FORCEIFHUNG, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER))
        qWarning() << "[WinPower] shutdown failed, err =" << GetLastError();
}

void WinPower::suspend() {
    if (!m_allowDestructive) {
        emit actionBlocked(u"suspend"_s);
        return;
    }
    SetSuspendState(FALSE, FALSE, FALSE);
}

void WinPower::hibernate() {
    if (!m_allowDestructive) {
        emit actionBlocked(u"hibernate"_s);
        return;
    }
    SetSuspendState(TRUE, FALSE, FALSE);
}

} // namespace caelestia::win
