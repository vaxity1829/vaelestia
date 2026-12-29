#include "winsysinfo.hpp"

#include <qdatetime.h>
#include <qdebug.h>
#include <qstorageinfo.h>

#include <algorithm>

#include <winsock2.h> // must precede windows.h for netioapi/iphlpapi types
#include <ws2tcpip.h>
#include <windows.h>
#include <dxgi.h>
#include <iphlpapi.h>
#include <netioapi.h>

#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "dxgi.lib")

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

QString readCpuName() {
    QString name;
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) ==
        ERROR_SUCCESS) {
        wchar_t buffer[256] = {};
        DWORD size = sizeof(buffer);
        if (RegQueryValueExW(key, L"ProcessorNameString", nullptr, nullptr, reinterpret_cast<LPBYTE>(buffer),
                &size) == ERROR_SUCCESS)
            name = QString::fromWCharArray(buffer);
        RegCloseKey(key);
    }
    return name.simplified();
}

} // namespace

WinSysInfo::WinSysInfo(QObject* parent)
    : QObject(parent) {
    m_cpuName = readCpuName();
    emit cpuNameChanged();

    // DXGI adapter name (discrete GPU preferred)
    IDXGIFactory1* factory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) {
        IDXGIAdapter1* adapter = nullptr;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc = {};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                m_gpuName = QString::fromWCharArray(desc.Description);
                break;
            }
            adapter->Release();
        }
        if (factory)
            factory->Release();
    }
    emit gpuNameChanged();

    // PDH English counters (locale-safe per Phase 2/3B)
    if (PdhOpenQueryW(nullptr, 0, &m_query) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(m_query, L"\\Processor(_Total)\\% Processor Time", 0, &m_cpuCounter) ==
            ERROR_SUCCESS) {
            const LPCWSTR gpuPath = L"\\GPU Engine(*)\\Utilization Percentage";
            m_gpuCounter = nullptr;
            PdhAddEnglishCounterW(m_query, gpuPath, 0, &m_gpuCounter); // optional; may not exist
            PdhCollectQueryData(m_query);
            m_pdhReady = true;
        }
    }
    if (!m_pdhReady)
        qWarning() << "[WinSysInfo] PDH counters unavailable";

    connect(&m_timer, &QTimer::timeout, this, &WinSysInfo::poll);
    m_timer.setInterval(1000);
    m_timer.start();

    connect(&m_netTimer, &QTimer::timeout, this, &WinSysInfo::pollNetwork);
    m_netTimer.setInterval(1000);
    m_netTimer.start();

    pollNetwork();
    poll();
}

QString WinSysInfo::cpuName() const {
    return m_cpuName;
}

qreal WinSysInfo::cpuUsage() const {
    return m_cpuUsage;
}

qint64 WinSysInfo::memoryTotal() const {
    return m_memoryTotal;
}

qint64 WinSysInfo::memoryUsed() const {
    return m_memoryUsed;
}

QString WinSysInfo::gpuName() const {
    return m_gpuName;
}

qreal WinSysInfo::gpuUsage() const {
    return m_gpuUsage;
}

QVariantList WinSysInfo::disks() const {
    return m_disks;
}

qint64 WinSysInfo::networkRxRate() const {
    return m_networkRxRate;
}

qint64 WinSysInfo::networkTxRate() const {
    return m_networkTxRate;
}

qint64 WinSysInfo::uptimeSeconds() const {
    return static_cast<qint64>(GetTickCount64() / 1000);
}

void WinSysInfo::poll() {
    // Memory
    MEMORYSTATUSEX status = { sizeof(status), 0 };
    if (GlobalMemoryStatusEx(&status)) {
        m_memoryTotal = static_cast<qint64>(status.ullTotalPhys);
        m_memoryUsed = static_cast<qint64>(status.ullTotalPhys - status.ullAvailPhys);
    }

    // CPU / GPU via PDH
    if (m_pdhReady) {
        if (PdhCollectQueryData(m_query) == ERROR_SUCCESS) {
            PDH_FMT_COUNTERVALUE value;
            if (PdhGetFormattedCounterValue(m_cpuCounter, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS)
                m_cpuUsage = std::clamp(value.doubleValue / 100.0, 0.0, 1.0);

            if (m_gpuCounter) {
                PDH_FMT_COUNTERVALUE_ITEM_W items[128];
                DWORD itemCapacity = 128;
                DWORD byteSize = sizeof(items);
                // Sum of all GPU engines can exceed 100% (one engine per process
                // per type); it is reported per-engine by Windows itself.
                if (PdhGetFormattedCounterArrayW(m_gpuCounter, PDH_FMT_DOUBLE, &itemCapacity, &byteSize, items) ==
                        ERROR_SUCCESS &&
                    itemCapacity <= 128) {
                    double sum = 0;
                    for (DWORD i = 0; i < itemCapacity; ++i)
                        sum += items[i].FmtValue.doubleValue;
                    m_gpuUsage = std::clamp(sum / 100.0, 0.0, 1.0);
                }
            }
        }
    }

    // Disks
    QVariantList disks;
    const auto volumes = QStorageInfo::mountedVolumes();
    for (const auto& volume : volumes) {
        if (!volume.isValid() || !volume.isReady() || volume.isReadOnly() && volume.fileSystemType().isEmpty())
            continue;
        if (volume.rootPath().startsWith(u"A:"_s) && volume.bytesTotal() == 0)
            continue;
        disks.append(QVariantMap{
            { u"path"_s, volume.rootPath() },
            { u"fileSystem"_s, QString::fromUtf8(volume.fileSystemType()) },
            { u"total"_s, static_cast<qint64>(volume.bytesTotal()) },
            { u"free"_s, static_cast<qint64>(volume.bytesAvailable()) },
        });
    }
    if (disks != m_disks) {
        m_disks = disks;
        emit disksChanged();
    }

    emit telemetryChanged();
}

void WinSysInfo::pollNetwork() {
    MIB_IF_TABLE2* table = nullptr;
    qint64 rx = 0;
    qint64 tx = 0;
    if (GetIfTable2(&table) == NO_ERROR) {
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const auto& row = table->Table[i];
            if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.OperStatus != IfOperStatusUp)
                continue;
            rx += static_cast<qint64>(row.InOctets);
            tx += static_cast<qint64>(row.OutOctets);
        }
        FreeMibTable(table);
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_networkRxBytes >= 0 && m_lastNetPollMs > 0) {
        const double seconds = (now - m_lastNetPollMs) / 1000.0;
        if (seconds > 0) {
            m_networkRxRate = static_cast<qint64>(std::max<qint64>(0, rx - m_networkRxBytes) / seconds);
            m_networkTxRate = static_cast<qint64>(std::max<qint64>(0, tx - m_networkTxBytes) / seconds);
        }
    }
    m_networkRxBytes = rx;
    m_networkTxBytes = tx;
    m_lastNetPollMs = now;
    emit telemetryChanged();
}

} // namespace caelestia::win
