#include "gpu.hpp"

#include <qbytearray.h>
#include <qhash.h>

#include <algorithm>
#include <cmath>

#include <windows.h>
#include <dxgi.h>
#include <pdhmsg.h>

namespace caelestia::shell::services {

Gpu::Gpu(QObject* parent)
    : TickingService(parent) {
    detectAdapter();

    if (PdhOpenQueryW(nullptr, 0, &m_query) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(m_query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &m_counter) !=
            ERROR_SUCCESS)
            m_counter = nullptr;
    }
}

Gpu::~Gpu() {
    if (m_query)
        PdhCloseQuery(m_query);
}

GpuType Gpu::type() const {
    return m_type;
}

QString Gpu::name() const {
    return m_name;
}

bool Gpu::detecting() const {
    return false; // DXGI answers synchronously
}

qreal Gpu::percentage() const {
    return m_percentage;
}

qreal Gpu::temperature() const {
    return m_temperature; // 0 = unknown
}

// Windows has no vendor-neutral GPU temperature; NVIDIA's comes from its driver.
void Gpu::refreshTemperature() {
    if (m_type != GpuType::Nvidia)
        return;
    if (!m_nvmlTried) {
        m_nvmlTried = true;
        const HMODULE nvml = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!nvml)
            return;
        const auto init = reinterpret_cast<int (*)()>(GetProcAddress(nvml, "nvmlInit_v2"));
        const auto device =
            reinterpret_cast<int (*)(unsigned int, void**)>(GetProcAddress(nvml, "nvmlDeviceGetHandleByIndex_v2"));
        const auto read = reinterpret_cast<decltype(m_readTemperature)>(GetProcAddress(nvml, "nvmlDeviceGetTemperature"));
        if (init && device && read && init() == 0 && device(0, &m_nvidiaDevice) == 0)
            m_readTemperature = read;
    }
    unsigned int celsius = 0;
    // Sensor 0 is the GPU die.
    if (!m_readTemperature || m_readTemperature(m_nvidiaDevice, 0, &celsius) != 0)
        return;
    if (std::abs(celsius - m_temperature) > 0.05) {
        m_temperature = celsius;
        emit temperatureChanged();
    }
}

void Gpu::detectAdapter() {
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
        return;

    // The adapter with the most dedicated memory, so a discrete GPU wins.
    SIZE_T best = 0;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            (m_name.isEmpty() || desc.DedicatedVideoMemory > best)) {
            best = desc.DedicatedVideoMemory;
            m_name = QString::fromWCharArray(desc.Description);
            m_type = desc.VendorId == 0x10DE ? GpuType::Nvidia : GpuType::Generic;
        }
        adapter->Release();
    }
    factory->Release();
}

void Gpu::tick() {
    refreshTemperature();
    if (!m_counter || PdhCollectQueryData(m_query) != ERROR_SUCCESS)
        return;

    DWORD size = 0;
    DWORD count = 0;
    if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &size, &count, nullptr) != PDH_MORE_DATA)
        return;
    QByteArray buffer(static_cast<qsizetype>(size), Qt::Uninitialized);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &size, &count, items) != ERROR_SUCCESS)
        return;

    // Instances are per process per engine. Like Task Manager: sum each engine
    // across processes, then report the busiest engine.
    QHash<QString, double> engines;
    for (DWORD i = 0; i < count; ++i) {
        const QString instance = QString::fromWCharArray(items[i].szName);
        const qsizetype luid = instance.indexOf(u"luid_");
        engines[instance.mid(qMax<qsizetype>(luid, 0))] += items[i].FmtValue.doubleValue;
    }

    double busiest = 0.0;
    for (const double value : std::as_const(engines))
        busiest = std::max(busiest, value);

    const qreal next = std::clamp(busiest / 100.0, 0.0, 1.0);
    if (std::abs(next - m_percentage) > 0.0001) {
        m_percentage = next;
        emit percentageChanged();
    }
}

} // namespace caelestia::shell::services
