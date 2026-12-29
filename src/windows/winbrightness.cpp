#include "winbrightness.hpp"

#include <qdebug.h>

#include <cmath>

#include <windows.h>
#include <highlevelmonitorconfigurationapi.h>
#include <oleauto.h>
#include <physicalmonitorenumerationapi.h>
#include <wbemidl.h>

#pragma comment(lib, "wbemuuid.lib")

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

// WMI ROOT\WMI brightness read (internal panels; dxva2 fails 0x1f there per 3B)
bool wmiBrightness(qreal* out) {
    *out = -1;
    IWbemLocator* locator = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
            reinterpret_cast<void**>(&locator))))
        return false;

    IWbemServices* services = nullptr;
    BSTR ns = SysAllocString(L"ROOT\\WMI");
    const bool connected =
        SUCCEEDED(locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services)) &&
        services != nullptr;
    SysFreeString(ns);
    if (!connected) {
        locator->Release();
        return false;
    }

    CoSetProxyBlanket(services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
        RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);

    IEnumWbemClassObject* enumerator = nullptr;
    BSTR wql = SysAllocString(L"WQL");
    BSTR query = SysAllocString(L"SELECT CurrentBrightness FROM WmiMonitorBrightness");
    const bool queried = SUCCEEDED(services->ExecQuery(wql, query,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &enumerator)) &&
        enumerator != nullptr;
    SysFreeString(wql);
    SysFreeString(query);

    if (queried) {
        IWbemClassObject* obj = nullptr;
        ULONG returned = 0;
        if (enumerator->Next(WBEM_INFINITE, 1, &obj, &returned) == S_OK) {
            VARIANT level;
            VariantInit(&level);
            if (SUCCEEDED(obj->Get(L"CurrentBrightness", 0, &level, nullptr, nullptr))) {
                if (level.vt == VT_UI1)
                    *out = level.bVal / 100.0;
                else if (level.vt == VT_I4 || level.vt == VT_UI4)
                    *out = level.lVal / 100.0;
                else if (level.vt == VT_R4)
                    *out = level.fltVal / 100.0;
            }
            VariantClear(&level);
            obj->Release();
        }
        enumerator->Release();
    }

    services->Release();
    locator->Release();
    return *out >= 0;
}

bool wmiSetBrightness(qreal value) {
    IWbemLocator* locator = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
            reinterpret_cast<void**>(&locator))))
        return false;

    IWbemServices* services = nullptr;
    BSTR ns = SysAllocString(L"ROOT\\WMI");
    const bool connected =
        SUCCEEDED(locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services)) &&
        services != nullptr;
    SysFreeString(ns);
    if (!connected) {
        locator->Release();
        return false;
    }

    CoSetProxyBlanket(services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
        RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);

    bool result = false;
    IWbemClassObject* method = nullptr;
    IWbemClassObject* inDef = nullptr;
    IWbemClassObject* inInst = nullptr;
    BSTR className = SysAllocString(L"WmiMonitorBrightnessMethods");
    BSTR methodName = SysAllocString(L"WmiSetBrightness");

    if (SUCCEEDED(services->GetObject(className, 0, nullptr, &method, nullptr)) &&
        SUCCEEDED(method->GetMethod(methodName, 0, &inDef, nullptr)) &&
        SUCCEEDED(inDef->SpawnInstance(0, &inInst))) {
        VARIANT timeout;
        VARIANT level;
        VariantInit(&timeout);
        VariantInit(&level);
        timeout.vt = VT_I4;
        timeout.lVal = 0;
        level.vt = VT_I4;
        level.lVal = static_cast<LONG>(std::round(value * 100.0));
        inInst->Put(L"Timeout", 0, &timeout, 0);
        inInst->Put(L"Brightness", 0, &level, 0);

        IEnumWbemClassObject* enumerator = nullptr;
        BSTR cls = SysAllocString(L"WmiMonitorBrightnessMethods");
        const bool enumerated = SUCCEEDED(services->CreateInstanceEnum(cls,
            WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &enumerator)) &&
            enumerator != nullptr;
        SysFreeString(cls);

        if (enumerated) {
            IWbemClassObject* obj = nullptr;
            ULONG returned = 0;
            if (enumerator->Next(WBEM_INFINITE, 1, &obj, &returned) == S_OK) {
                VARIANT path;
                VariantInit(&path);
                if (SUCCEEDED(obj->Get(L"__PATH", 0, &path, nullptr, nullptr))) {
                    IWbemClassObject* out = nullptr;
                    result = SUCCEEDED(services->ExecMethod(V_BSTR(&path), methodName, 0, nullptr, inInst, &out,
                        nullptr));
                    if (out)
                        out->Release();
                    VariantClear(&path);
                }
                obj->Release();
            }
            enumerator->Release();
        }

        VariantClear(&timeout);
        VariantClear(&level);
    }

    if (inInst)
        inInst->Release();
    if (inDef)
        inDef->Release();
    if (method)
        method->Release();
    SysFreeString(className);
    SysFreeString(methodName);
    services->Release();
    locator->Release();
    return result;
}

struct PhysicalInfo {
    HMONITOR hmon = nullptr;
    QString description;
    QString device; // \\.\DISPLAYn
    DWORD min = 0;
    DWORD cur = 0;
    DWORD max = 0;
    bool ddcOk = false;
};

// Collect the first physical monitor of each display device (capture-less, so
// it can be passed straight to EnumDisplayMonitors)
BOOL CALLBACK collectMonitor(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam) {
    auto* out = reinterpret_cast<QList<PhysicalInfo>*>(lParam);

    MONITORINFOEXW info = {};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(hMonitor, &info))
        return TRUE;

    DWORD count = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(hMonitor, &count) || count == 0)
        return TRUE;

    QList<PHYSICAL_MONITOR> phys(static_cast<int>(count));
    if (!GetPhysicalMonitorsFromHMONITOR(hMonitor, static_cast<DWORD>(phys.size()), phys.data()))
        return TRUE;

    PhysicalInfo entry;
    entry.hmon = hMonitor;
    entry.device = QString::fromWCharArray(info.szDevice);
    entry.description = QString::fromWCharArray(phys[0].szPhysicalMonitorDescription);
    if (GetMonitorBrightness(phys[0].hPhysicalMonitor, &entry.min, &entry.cur, &entry.max) && entry.max > entry.min)
        entry.ddcOk = true;
    DestroyPhysicalMonitor(phys[0].hPhysicalMonitor);

    out->append(entry);
    return TRUE;
}

} // namespace

WinBrightness::WinBrightness(QObject* parent)
    : QObject(parent) {
    refresh();
}

void WinBrightness::refresh() {
    QList<PhysicalInfo> physicals;
    EnumDisplayMonitors(nullptr, nullptr, collectMonitor, reinterpret_cast<LPARAM>(&physicals));

    qreal wmiLevel = -1;
    const bool wmiOk = wmiBrightness(&wmiLevel);

    QList<MonitorState> monitors;
    int internalIdx = 0;
    for (const auto& physical : physicals) {
        MonitorState state;
        state.name = physical.description.isEmpty() ? physical.device : physical.description;
        state.internalPanel = !physical.ddcOk;

        if (physical.ddcOk) {
            state.id = physical.device;
            state.current = (physical.cur - physical.min) / static_cast<qreal>(physical.max - physical.min);
        } else if (wmiOk) {
            // One WMI instance per internal panel; Stage A targets the primary panel
            state.id = u"wmi:panel-"_s + QString::number(internalIdx++);
            state.current = wmiLevel;
        } else {
            continue;
        }

        monitors.append(state);
    }

    const bool wasAvailable = m_available;
    m_monitors = monitors;
    m_available = !monitors.isEmpty();
    if (m_available != wasAvailable)
        emit availableChanged();
    emit monitorsChanged();
    emit brightnessChanged();
}

bool WinBrightness::available() const {
    return m_available;
}

QVariantList WinBrightness::monitors() const {
    QVariantList result;
    for (const auto& monitor : m_monitors) {
        result.append(QVariantMap{
            { u"id"_s, monitor.id },
            { u"name"_s, monitor.name },
            { u"internal"_s, monitor.internalPanel },
            { u"brightness"_s, monitor.current },
        });
    }
    return result;
}

const WinBrightness::MonitorState* WinBrightness::findPrimary() const {
    if (m_monitors.isEmpty())
        return nullptr;
    return &m_monitors.first();
}

qreal WinBrightness::brightness() const {
    const auto* monitor = findPrimary();
    return monitor && monitor->current >= 0 ? monitor->current : 0;
}

void WinBrightness::setBrightness(qreal value) {
    setMonitorBrightness({}, value);
}

void WinBrightness::setMonitorBrightness(const QString& id, qreal value) {
    value = std::clamp(value, 0.0, 1.0);
    bool changed = false;

    for (auto& monitor : m_monitors) {
        if (!id.isEmpty() && monitor.id != id)
            continue;

        if (monitor.internalPanel) {
            if (wmiSetBrightness(value)) {
                monitor.current = value;
                changed = true;
            } else {
                qWarning() << "[WinBrightness] WMI set failed for" << monitor.id;
            }
        } else {
            QList<PhysicalInfo> physicals;
            EnumDisplayMonitors(nullptr, nullptr, collectMonitor, reinterpret_cast<LPARAM>(&physicals));
            for (const auto& physical : physicals) {
                if (physical.device != monitor.id || !physical.ddcOk)
                    continue;

                QList<PHYSICAL_MONITOR> phys;
                DWORD count = 0;
                if (!GetNumberOfPhysicalMonitorsFromHMONITOR(physical.hmon, &count))
                    break;
                phys.resize(static_cast<int>(count));
                if (!GetPhysicalMonitorsFromHMONITOR(physical.hmon, static_cast<DWORD>(phys.size()), phys.data()))
                    break;

                const DWORD target = physical.min + static_cast<DWORD>(value * (physical.max - physical.min));
                if (SetMonitorBrightness(phys[0].hPhysicalMonitor, target)) {
                    monitor.current = value;
                    changed = true;
                }
                DestroyPhysicalMonitor(phys[0].hPhysicalMonitor);
                break;
            }
        }
    }

    if (changed) {
        emit brightnessChanged();
        emit monitorsChanged();
    }
}

} // namespace caelestia::win
