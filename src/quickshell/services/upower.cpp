#include "upower.hpp"

#include <qcoreapplication.h>
#include <qguiapplication.h>
#include <qqmlengine.h>

#include <windows.h>
#include <powrprof.h>

namespace qs::services::shim {

using Qt::StringLiterals::operator""_s;

// ── UPowerDevice ─────────────────────────────────────────────────────────────

UPowerDevice::UPowerDevice(QObject* parent)
    : QObject(parent) {
    poll();
    auto* timer = new QTimer(this);
    timer->setInterval(5000);
    connect(timer, &QTimer::timeout, this, &UPowerDevice::poll);
    timer->start();
}

void UPowerDevice::poll() {
    SYSTEM_POWER_STATUS status{};
    if (!GetSystemPowerStatus(&status))
        return;

    if (status.BatteryLifePercent != m_batteryPercent) {
        m_batteryPercent = status.BatteryLifePercent;
        emit percentageChanged();
        emit stateChanged();
    }
    if (status.ACLineStatus != m_acOnline) {
        m_acOnline = status.ACLineStatus;
        emit stateChanged();
    }

    // Plugged in is not the same as charging: a charge limit (battery care) or a
    // weak charger leaves the battery as it is.
    bool charging = false;
    qlonglong toFull = 0;
    SYSTEM_BATTERY_STATE battery{};
    if (CallNtPowerInformation(SystemBatteryState, nullptr, 0, &battery, sizeof(battery)) == 0) {
        charging = battery.Charging;
        const auto rate = static_cast<LONG>(battery.Rate); // mW, positive into the battery
        if (charging && rate > 0 && battery.MaxCapacity > battery.RemainingCapacity)
            toFull = (battery.MaxCapacity - battery.RemainingCapacity) * 3600LL / rate;
    }
    // The rate wanders; a change of under half a minute is not news.
    if (charging != m_charging || qAbs(toFull - m_timeToFull) > 30) {
        m_charging = charging;
        m_timeToFull = toFull;
        emit stateChanged();
    }
}

double UPowerDevice::percentage() const {
    // A fraction, as in Quickshell's UPower service: 1.0 is full.
    return m_batteryPercent == 255 ? 0.0 : m_batteryPercent / 100.0;
}

bool UPowerDevice::isLaptopBattery() const {
    return m_batteryPercent != 255;
}

double UPowerDevice::energyRate() const {
    // Windows does not expose instantaneous battery drain through a public API.
    return 0.0;
}

qlonglong UPowerDevice::timeToEmpty() const {
    SYSTEM_POWER_STATUS status{};
    if (GetSystemPowerStatus(&status) && status.ACLineStatus == 0 && status.BatteryLifeTime != -1)
        return status.BatteryLifeTime;
    return 0;
}

qlonglong UPowerDevice::timeToFull() const {
    return m_timeToFull;
}

qlonglong UPowerDevice::timeToEnd() const {
    return timeToEmpty();
}

bool UPowerDevice::charging() const {
    return m_charging;
}

bool UPowerDevice::acOnline() const {
    return m_acOnline != 0;
}

UPowerDeviceState::Enum UPowerDevice::state() const {
    if (m_batteryPercent == 255)
        return UPowerDeviceState::Unknown;
    if (!m_acOnline)
        return UPowerDeviceState::Discharging;
    if (m_batteryPercent >= 100)
        return UPowerDeviceState::FullyCharged;
    return m_charging ? UPowerDeviceState::Charging : UPowerDeviceState::PendingCharge;
}

QString UPowerDevice::model() const {
    return QString();
}

QString UPowerDevice::nativePath() const {
    return u"win32-battery"_s;
}

// ── UPower ───────────────────────────────────────────────────────────────────

UPower::UPower(QObject* parent)
    : QObject(parent)
    , m_displayDevice(new UPowerDevice(this)) {
    connect(m_displayDevice, &UPowerDevice::percentageChanged, this, &UPower::displayDevicePercentageChanged);
    // onBattery shares that signal: it has to hear of the charger too.
    connect(m_displayDevice, &UPowerDevice::stateChanged, this, &UPower::displayDevicePercentageChanged);
}

UPower* UPower::create(QQmlEngine* engine, QJSEngine* jsEngine) {
    Q_UNUSED(jsEngine);
    auto* instance = new UPower(engine);
    QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
    return instance;
}

UPowerDevice* UPower::displayDevice() const {
    return m_displayDevice;
}

bool UPower::onBattery() const {
    return !m_displayDevice->acOnline();
}

// ── PowerProfiles ────────────────────────────────────────────────────────────

namespace {

constexpr GUID k_saverPlan = { 0xa1841308, 0x3541, 0x4fab, { 0xbc, 0x81, 0xf7, 0x15, 0x56, 0xf2, 0x0b, 0x4a } };
constexpr GUID k_balancedPlan = { 0x381b4222, 0xf694, 0x41f0, { 0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e } };
constexpr GUID k_performancePlan = { 0x8c5e7fda, 0xe8bf, 0x4a96, { 0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c } };

} // namespace

PowerProfiles::PowerProfiles(QObject* parent)
    : QObject(parent) {
    poll();
    connect(&m_timer, &QTimer::timeout, this, &PowerProfiles::poll);
    m_timer.start(5000);
}

PowerProfile::Enum PowerProfiles::profile() const {
    return m_profile;
}

void PowerProfiles::setProfile(PowerProfile::Enum profile) {
    const GUID& plan = profile == PowerProfile::PowerSaver    ? k_saverPlan
                       : profile == PowerProfile::Performance ? k_performancePlan
                                                              : k_balancedPlan;
    PowerSetActiveScheme(nullptr, &plan);
    poll();
}

bool PowerProfiles::hasPerformanceProfile() const {
    DWORD size = 0;
    return PowerReadFriendlyName(nullptr, &k_performancePlan, nullptr, nullptr, nullptr, &size) == ERROR_SUCCESS;
}

void PowerProfiles::poll() {
    GUID* active = nullptr;
    if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS || !active)
        return;
    const auto next = IsEqualGUID(*active, k_saverPlan)         ? PowerProfile::PowerSaver
                      : IsEqualGUID(*active, k_performancePlan) ? PowerProfile::Performance
                                                                : PowerProfile::Balanced;
    LocalFree(active);
    if (next != m_profile) {
        m_profile = next;
        emit profileChanged();
    }
}

} // namespace qs::services::shim
