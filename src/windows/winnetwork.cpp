#include "winnetwork.hpp"

#include <qdebug.h>

#include <winsock2.h> // must precede windows.h for adapter-address types
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <wlanapi.h>

#pragma comment(lib, "wlanapi.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

// DOT11_SSID is a byte buffer, not wide characters
QString ssidToString(const DOT11_SSID& ssid) {
    return QString::fromUtf8(reinterpret_cast<const char*>(ssid.ucSSID), static_cast<qsizetype>(ssid.uSSIDLength));
}

WinNetwork::WinNetwork(QObject* parent)
    : QObject(parent) {
    DWORD version = 0;
    m_wifiApiOpened = WlanOpenHandle(WLAN_API_MAKE_VERSION(2, 0), nullptr, &version,
        reinterpret_cast<PHANDLE>(&m_wlanHandle)) == ERROR_SUCCESS;
    if (!m_wifiApiOpened)
        qWarning() << "[WinNetwork] wlanapi unavailable";

    connect(&m_timer, &QTimer::timeout, this, &WinNetwork::refresh);
    m_timer.setInterval(3000);
    m_timer.start();

    refresh();
    scanNetworks();
}

namespace {

struct ConnectionState {
    bool wifiConnected = false;
    QString ssid;
    int signal = 0;
    bool ethernet = false;
};

ConnectionState readConnectionState(void* wlanHandle, bool wlanOpened) {
    ConnectionState state;

    // Adapters: any ethernet up?
    ULONG size = 15 * 1024;
    QByteArray buf;
    buf.resize(static_cast<int>(size));
    if (GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, nullptr,
            reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &size) == ERROR_SUCCESS ||
        GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, nullptr,
            reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &size) == ERROR_SUCCESS) {
        for (auto* adapter = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()); adapter;
             adapter = adapter->Next) {
            if (adapter->OperStatus != IfOperStatusUp)
                continue;
            if (adapter->IfType == IF_TYPE_IEEE80211)
                state.wifiConnected = true;
            else if (adapter->IfType == IF_TYPE_ETHERNET_CSMACD)
                state.ethernet = true;
        }
    }

    // Wi-Fi interface state + SSID + signal
    if (wlanOpened && wlanHandle) {
        PWLAN_INTERFACE_INFO_LIST interfaces = nullptr;
        if (WlanEnumInterfaces(reinterpret_cast<HANDLE>(wlanHandle), nullptr, &interfaces) == ERROR_SUCCESS &&
            interfaces) {
            for (DWORD i = 0; i < interfaces->dwNumberOfItems; ++i) {
                const auto& info = interfaces->InterfaceInfo[i];
                PWLAN_CONNECTION_ATTRIBUTES conn = nullptr;
                DWORD connSize = sizeof(WLAN_CONNECTION_ATTRIBUTES);
                WLAN_OPCODE_VALUE_TYPE opcode = wlan_opcode_value_type_invalid;
                if (WlanQueryInterface(reinterpret_cast<HANDLE>(wlanHandle), &info.InterfaceGuid,
                        wlan_intf_opcode_current_connection, nullptr, &connSize,
                        reinterpret_cast<PVOID*>(&conn), &opcode) == ERROR_SUCCESS &&
                    conn) {
                    if (conn->isState == wlan_interface_state_connected) {
                        state.wifiConnected = true;
                        state.ssid = ssidToString(conn->wlanAssociationAttributes.dot11Ssid);
                        state.signal = static_cast<int>(conn->wlanAssociationAttributes.wlanSignalQuality);
                    }
                    WlanFreeMemory(conn);
                }
            }
            WlanFreeMemory(interfaces);
        }
    }

    return state;
}

} // namespace

void WinNetwork::refresh() {
    const auto state = readConnectionState(m_wlanHandle, m_wifiApiOpened);

    const bool changed = state.wifiConnected != m_wifiConnected || state.ssid != m_wifiSsid ||
                         state.signal != m_wifiSignal || state.ethernet != m_ethernetConnected;
    m_wifiConnected = state.wifiConnected;
    m_wifiSsid = state.ssid;
    m_wifiSignal = state.signal;
    m_ethernetConnected = state.ethernet;

    if (changed)
        emit connectivityChanged();
}

void WinNetwork::scanNetworks() {
    QVariantList networks;
    if (m_wifiApiOpened && m_wlanHandle) {
        PWLAN_INTERFACE_INFO_LIST interfaces = nullptr;
        if (WlanEnumInterfaces(reinterpret_cast<HANDLE>(m_wlanHandle), nullptr, &interfaces) == ERROR_SUCCESS &&
            interfaces) {
            for (DWORD i = 0; i < interfaces->dwNumberOfItems; ++i) {
                const auto& info = interfaces->InterfaceInfo[i];
                PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
                const DWORD result = WlanGetAvailableNetworkList(reinterpret_cast<HANDLE>(m_wlanHandle),
                    &info.InterfaceGuid, WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES, nullptr, &list);
                if (result != ERROR_SUCCESS) {
                    // ACCESS_DENIED when OS Location Services are disabled on 24H2+
                    continue;
                }
                for (DWORD n = 0; n < list->dwNumberOfItems; ++n) {
                    const auto& net = list->Network[n];
                    networks.append(QVariantMap{
                        { u"ssid"_s, ssidToString(net.dot11Ssid) },
                        { u"signal"_s, static_cast<int>(net.wlanSignalQuality) },
                        { u"secure"_s, net.dot11DefaultAuthAlgorithm != DOT11_AUTH_ALGO_80211_OPEN },
                        { u"connected"_s, (net.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0 },
                    });
                }
                WlanFreeMemory(list);
            }
            WlanFreeMemory(interfaces);
        }
    }

    m_networks = networks;
    emit networksChanged();
}

bool WinNetwork::wifiAvailable() const {
    return m_wifiApiOpened;
}

bool WinNetwork::wifiConnected() const {
    return m_wifiConnected;
}

QString WinNetwork::wifiSsid() const {
    return m_wifiSsid;
}

int WinNetwork::wifiSignal() const {
    return m_wifiSignal;
}

bool WinNetwork::ethernetConnected() const {
    return m_ethernetConnected;
}

QVariantList WinNetwork::networks() const {
    return m_networks;
}

} // namespace caelestia::win
