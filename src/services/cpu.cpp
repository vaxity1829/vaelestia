// Windows implementation of upstream cpu.hpp: GetSystemTimes + registry name.
#include "cpu.hpp"

#include <qbytearray.h>
#include <qregularexpression.h>

#include <algorithm>
#include <cmath>

#include <windows.h>
#include <pdhmsg.h>

namespace caelestia::shell::services {

using Qt::StringLiterals::operator""_s;

namespace {

quint64 toTicks(const FILETIME& time) {
    return (static_cast<quint64>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

} // namespace

Cpu::Cpu(QObject* parent)
    : TickingService(parent) {
    readNameOnce();

    // The laptop's thermal sensor, as the firmware reports it. The chip's own
    // sensors need a kernel driver.
    if (PdhOpenQueryW(nullptr, 0, &m_thermalQuery) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(m_thermalQuery, L"\\Thermal Zone Information(*)\\High Precision Temperature", 0,
                &m_thermalCounter) != ERROR_SUCCESS)
            m_thermalCounter = nullptr;
    }
}

Cpu::~Cpu() {
    if (m_thermalQuery)
        PdhCloseQuery(m_thermalQuery);
}

QString Cpu::name() const {
    return m_name;
}

qreal Cpu::percentage() const {
    return m_percentage;
}

qreal Cpu::temperature() const {
    return m_temperature;
}

void Cpu::tick() {
    if (!m_nameLoaded) {
        readNameOnce();
    }
    refreshPercentage();
    refreshTemperature();
}

void Cpu::readNameOnce() {
    wchar_t buffer[256] = {};
    DWORD size = sizeof(buffer);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
            L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS) {
        return;
    }
    m_name = cleanName(QString::fromWCharArray(buffer));
    m_nameLoaded = true;
    emit nameChanged();
}

void Cpu::refreshPercentage() {
    FILETIME idleTime;
    FILETIME kernelTime;
    FILETIME userTime;
    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        return;
    }

    const quint64 idle = toTicks(idleTime);
    const quint64 total = toTicks(kernelTime) + toTicks(userTime); // kernel time includes idle

    const quint64 totalDiff = total > m_lastTotal ? total - m_lastTotal : 0;
    const quint64 idleDiff = idle > m_lastIdle ? idle - m_lastIdle : 0;
    const qreal newPerc = totalDiff > 0 ? 1.0 - static_cast<qreal>(idleDiff) / static_cast<qreal>(totalDiff) : 0.0;

    m_lastTotal = total;
    m_lastIdle = idle;

    if (std::abs(newPerc - m_percentage) > 0.0001) {
        m_percentage = newPerc;
        emit percentageChanged();
    }
}

void Cpu::refreshTemperature() {
    // 0 = unknown, on machines that report no thermal zone.
    if (!m_thermalCounter || PdhCollectQueryData(m_thermalQuery) != ERROR_SUCCESS)
        return;

    DWORD size = 0;
    DWORD count = 0;
    if (PdhGetFormattedCounterArrayW(m_thermalCounter, PDH_FMT_DOUBLE, &size, &count, nullptr) != PDH_MORE_DATA)
        return;
    QByteArray buffer(static_cast<qsizetype>(size), Qt::Uninitialized);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    if (PdhGetFormattedCounterArrayW(m_thermalCounter, PDH_FMT_DOUBLE, &size, &count, items) != ERROR_SUCCESS)
        return;

    // The warmest zone, in tenths of a kelvin. Some firmware reports zones that
    // are not sensors at all: nothing outside what a working chip can read counts.
    double warmest = 0.0;
    for (DWORD i = 0; i < count; ++i) {
        const double celsius = items[i].FmtValue.doubleValue / 10.0 - 273.15;
        if (celsius > 20.0 && celsius < 120.0)
            warmest = std::max(warmest, celsius);
    }

    if (std::abs(warmest - m_temperature) > 0.05) {
        m_temperature = warmest;
        emit temperatureChanged();
    }
}

QString Cpu::cleanName(QString s) {
    static const QRegularExpression k_noise(
        u"\\(R\\)|\\(TM\\)|CPU|\\d+(?:th|nd|rd|st) Gen |Core |Processor"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k_spaces(u"\\s+"_s);

    s.replace(k_noise, {});
    s.replace(k_spaces, u" "_s);
    return s.trimmed();
}

} // namespace caelestia::shell::services
