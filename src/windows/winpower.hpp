#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>

namespace caelestia::win {

// Battery / AC / idle / session power actions (GetSystemPowerStatus,
// GetLastInputInfo, SetThreadExecutionState, ExitWindowsEx, LockWorkStation).
class WinPower : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool batteryPresent READ batteryPresent NOTIFY batteryInfoChanged)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY batteryInfoChanged)
    Q_PROPERTY(bool batteryCharging READ batteryCharging NOTIFY batteryInfoChanged)
    Q_PROPERTY(bool acOnline READ acOnline NOTIFY batteryInfoChanged)
    Q_PROPERTY(int batteryTimeRemaining READ batteryTimeRemaining NOTIFY batteryInfoChanged)
    Q_PROPERTY(int idleSeconds READ idleSeconds NOTIFY idleSecondsChanged)
    // Destructive session actions (shutdown/reboot/logout/suspend) are blocked
    // while false; the Stage B session overlay flips this after confirmation.
    Q_PROPERTY(bool allowDestructiveActions READ allowDestructiveActions WRITE setAllowDestructiveActions NOTIFY
            allowDestructiveActionsChanged)
    Q_PROPERTY(bool idleInhibited READ idleInhibited WRITE setIdleInhibited NOTIFY idleInhibitedChanged)

public:
    explicit WinPower(QObject* parent = nullptr);

    [[nodiscard]] bool batteryPresent() const;
    [[nodiscard]] int batteryPercent() const;
    [[nodiscard]] bool batteryCharging() const;
    [[nodiscard]] bool acOnline() const;
    [[nodiscard]] int batteryTimeRemaining() const;
    [[nodiscard]] int idleSeconds() const;
    [[nodiscard]] bool allowDestructiveActions() const;
    void setAllowDestructiveActions(bool allow);
    [[nodiscard]] bool idleInhibited() const;
    void setIdleInhibited(bool inhibit);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void lock();
    Q_INVOKABLE void logout();
    Q_INVOKABLE void reboot();
    Q_INVOKABLE void shutdown();
    Q_INVOKABLE void suspend();
    Q_INVOKABLE void hibernate();

signals:
    void batteryInfoChanged();
    void idleSecondsChanged();
    void allowDestructiveActionsChanged();
    void idleInhibitedChanged();
    void actionBlocked(const QString& action);

private:
    void poll();

    QTimer m_fastTimer;  // battery + idle
    QTimer m_slowTimer;  // full refresh
    int m_batteryPercent = 0;
    int m_batteryFlag = 0;
    int m_acLine = 0;
    int m_batteryTimeRemaining = -1;
    int m_idleSeconds = 0;
    bool m_allowDestructive = false;
    bool m_idleInhibited = false;
};

} // namespace caelestia::win
