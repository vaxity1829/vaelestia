#pragma once

// Quickshell.Services.UPower over real Windows power state. The display device
// wraps GetSystemPowerStatus (battery percentage, charge state, AC line), so
// every value the bar and dashboard show is genuine.

#include <qobject.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qtimer.h>

namespace qs::services::shim {

// UPower's device states; Windows only distinguishes charging/discharging/full.
class UPowerDeviceState : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(UPowerDeviceState)

public:
    enum Enum : quint8 {
        Unknown = 0,
        Charging = 1,
        Discharging = 2,
        Empty = 3,
        FullyCharged = 4,
        PendingCharge = 5,
        PendingDischarge = 6,
    };
    Q_ENUM(Enum)
};

class UPowerDevice : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(UPowerDevice)
    QML_UNCREATABLE("UPowerDevice instances are provided by UPower")

    // The power state is read on construction, so the device is always ready.
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(double percentage READ percentage NOTIFY percentageChanged)
    Q_PROPERTY(bool isLaptopBattery READ isLaptopBattery NOTIFY stateChanged)
    Q_PROPERTY(double energyRate READ energyRate NOTIFY stateChanged)
    Q_PROPERTY(qlonglong timeToEmpty READ timeToEmpty NOTIFY stateChanged)
    Q_PROPERTY(qlonglong timeToFull READ timeToFull NOTIFY stateChanged)
    Q_PROPERTY(qlonglong timeToEnd READ timeToEnd NOTIFY stateChanged)
    Q_PROPERTY(bool charging READ charging NOTIFY stateChanged)
    Q_PROPERTY(bool acOnline READ acOnline NOTIFY stateChanged)
    Q_PROPERTY(UPowerDeviceState::Enum state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString nativePath READ nativePath CONSTANT)

public:
    explicit UPowerDevice(QObject* parent = nullptr);

    [[nodiscard]] bool ready() const { return true; }
    [[nodiscard]] double percentage() const;
    [[nodiscard]] bool isLaptopBattery() const;
    [[nodiscard]] double energyRate() const;
    [[nodiscard]] qlonglong timeToEmpty() const;
    [[nodiscard]] qlonglong timeToFull() const;
    [[nodiscard]] qlonglong timeToEnd() const;
    [[nodiscard]] bool charging() const;
    [[nodiscard]] bool acOnline() const;
    [[nodiscard]] UPowerDeviceState::Enum state() const;
    [[nodiscard]] QString model() const;
    [[nodiscard]] QString nativePath() const;

    void poll();

signals:
    void readyChanged();
    void percentageChanged();
    void stateChanged();

private:
    quint8 m_batteryPercent = 255; // 255 = no battery
    bool m_acOnline = true;
    bool m_charging = false;
    qlonglong m_timeToFull = 0; // seconds; 0 = unknown
};

class UPower : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(UPower)
    QML_SINGLETON

    Q_PROPERTY(UPowerDevice* displayDevice READ displayDevice CONSTANT)
    Q_PROPERTY(bool onBattery READ onBattery NOTIFY displayDevicePercentageChanged)

public:
    static UPower* create(QQmlEngine* engine, QJSEngine* jsEngine);

    explicit UPower(QObject* parent = nullptr);

    [[nodiscard]] UPowerDevice* displayDevice() const;
    [[nodiscard]] bool onBattery() const;

signals:
    void displayDevicePercentageChanged();

private:
    UPowerDevice* const m_displayDevice;
};

class PowerProfile : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PowerProfile)
    QML_SINGLETON

public:
    enum Enum : quint8 { PowerSaver = 0, Balanced = 1, Performance = 2 };
    Q_ENUM(Enum)
};

class PerformanceDegradationReason : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PerformanceDegradationReason)
    QML_SINGLETON

public:
    enum Enum : quint8 { None = 0, LapDetected = 1, HighTemperature = 2 };
    Q_ENUM(Enum)
};

// Maps onto the classic Windows power plans. Setting a profile only succeeds
// when the machine actually has that plan; otherwise the property is unchanged.
class PowerProfiles : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PowerProfiles)
    QML_SINGLETON

    Q_PROPERTY(qs::services::shim::PowerProfile::Enum profile READ profile WRITE setProfile NOTIFY profileChanged)
    Q_PROPERTY(bool hasPerformanceProfile READ hasPerformanceProfile CONSTANT)
    Q_PROPERTY(qs::services::shim::PerformanceDegradationReason::Enum degradationReason READ degradationReason CONSTANT)

public:
    explicit PowerProfiles(QObject* parent = nullptr);

    [[nodiscard]] PowerProfile::Enum profile() const;
    void setProfile(PowerProfile::Enum profile);
    [[nodiscard]] bool hasPerformanceProfile() const;

    [[nodiscard]] PerformanceDegradationReason::Enum degradationReason() const {
        return PerformanceDegradationReason::None;
    }

signals:
    void profileChanged();

private:
    void poll();

    PowerProfile::Enum m_profile = PowerProfile::Balanced;
    QTimer m_timer;
};

} // namespace qs::services::shim
