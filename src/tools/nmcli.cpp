// The subset of NetworkManager's `nmcli` that the shell's Nmcli.qml runs,
// answered from the Windows WLAN and IP Helper APIs. It reads state, and
// connects to or disconnects from networks Windows already knows. Joining a new
// network and forgetting one are left to Windows' own panels.

#include <winsock2.h>
#include <ws2tcpip.h>

#include "common.hpp"

#include <iphlpapi.h>
#include <netioapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <wlanapi.h>

#include <algorithm>
#include <map>

using tool::fail;
using tool::print;
using tool::utf8;
using tool::wide;

namespace {

struct Adapter {
    std::string name;
    std::wstring guid;
    bool wifi = false;
    bool up = false;
    std::string mac;
    std::vector<std::string> addresses;
    std::vector<std::string> gateways;
    std::vector<std::string> dns;
};

std::string addressText(const SOCKET_ADDRESS& address) {
    char text[64]{};
    const auto* v4 = reinterpret_cast<const sockaddr_in*>(address.lpSockaddr);
    if (address.lpSockaddr->sa_family != AF_INET || !inet_ntop(AF_INET, &v4->sin_addr, text, sizeof(text)))
        return {};
    return text;
}

// Physical network cards only: virtual switches and tunnels are not listed.
std::vector<Adapter> adapters() {
    ULONG size = 32 * 1024;
    std::vector<BYTE> buffer;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buffer.resize(size);
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
            reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    }
    std::vector<Adapter> found;
    if (result != NO_ERROR)
        return found;

    for (auto* entry = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); entry; entry = entry->Next) {
        const bool wifi = entry->IfType == IF_TYPE_IEEE80211;
        if (!wifi && entry->IfType != IF_TYPE_ETHERNET_CSMACD)
            continue;
        MIB_IF_ROW2 row{};
        row.InterfaceIndex = entry->IfIndex;
        if (GetIfEntry2(&row) != NO_ERROR || !row.InterfaceAndOperStatusFlags.HardwareInterface
            || row.PhysicalMediumType == NdisPhysicalMediumBluetooth)
            continue;

        Adapter adapter;
        adapter.name = utf8(entry->FriendlyName);
        adapter.guid = wide(entry->AdapterName);
        adapter.wifi = wifi;
        adapter.up = entry->OperStatus == IfOperStatusUp;
        for (ULONG i = 0; i < entry->PhysicalAddressLength; ++i) {
            char byte[4]{};
            sprintf_s(byte, "%s%02X", i ? ":" : "", entry->PhysicalAddress[i]);
            adapter.mac += byte;
        }
        for (auto* a = entry->FirstUnicastAddress; a; a = a->Next) {
            const std::string text = addressText(a->Address);
            if (!text.empty())
                adapter.addresses.push_back(text + "/" + std::to_string(a->OnLinkPrefixLength));
        }
        for (auto* a = entry->FirstGatewayAddress; a; a = a->Next) {
            const std::string text = addressText(a->Address);
            if (!text.empty())
                adapter.gateways.push_back(text);
        }
        for (auto* a = entry->FirstDnsServerAddress; a; a = a->Next) {
            const std::string text = addressText(a->Address);
            if (!text.empty())
                adapter.dns.push_back(text);
        }
        found.push_back(std::move(adapter));
    }
    return found;
}

std::string ssidText(const DOT11_SSID& ssid) {
    return std::string(reinterpret_cast<const char*>(ssid.ucSSID), ssid.uSSIDLength);
}

std::string macText(const DOT11_MAC_ADDRESS& mac) {
    char text[18]{};
    sprintf_s(text, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return text;
}

// nmcli's terse output separates fields with ':', so colons in values are escaped.
std::string escape(const std::string& value) {
    std::string result;
    for (const char c : value) {
        if (c == ':' || c == '\\')
            result += '\\';
        if (c != '\n' && c != '\r')
            result += c;
    }
    return result;
}

std::string authName(DOT11_AUTH_ALGORITHM algorithm) {
    switch (static_cast<int>(algorithm)) {
    case DOT11_AUTH_ALGO_80211_OPEN:
        return "";
    case DOT11_AUTH_ALGO_80211_SHARED_KEY:
        return "WEP";
    case DOT11_AUTH_ALGO_WPA:
    case DOT11_AUTH_ALGO_WPA_PSK:
        return "WPA1";
    case DOT11_AUTH_ALGO_RSNA:
        return "WPA2 802.1X";
    case DOT11_AUTH_ALGO_RSNA_PSK:
        return "WPA2";
    case 10: // OWE
        return "OWE";
    default:
        return "WPA3";
    }
}

struct Wlan {
    HANDLE handle = nullptr;
    GUID guid{};
    bool present = false;

    Wlan() {
        DWORD version = 0;
        if (WlanOpenHandle(2, nullptr, &version, &handle) != ERROR_SUCCESS) {
            handle = nullptr;
            return;
        }
        WLAN_INTERFACE_INFO_LIST* list = nullptr;
        if (WlanEnumInterfaces(handle, nullptr, &list) == ERROR_SUCCESS) {
            if (list->dwNumberOfItems) {
                guid = list->InterfaceInfo[0].InterfaceGuid;
                present = true;
            }
            WlanFreeMemory(list);
        }
    }

    ~Wlan() {
        if (handle)
            WlanCloseHandle(handle, nullptr);
    }

    Wlan(const Wlan&) = delete;
    Wlan& operator=(const Wlan&) = delete;

    bool current(std::string& ssid, std::string& bssid, std::string& profile) const {
        DWORD size = 0;
        WLAN_CONNECTION_ATTRIBUTES* attributes = nullptr;
        if (!present
            || WlanQueryInterface(handle, &guid, wlan_intf_opcode_current_connection, nullptr, &size,
                   reinterpret_cast<PVOID*>(&attributes), nullptr) != ERROR_SUCCESS)
            return false;
        const bool connected = attributes->isState == wlan_interface_state_connected;
        if (connected) {
            ssid = ssidText(attributes->wlanAssociationAttributes.dot11Ssid);
            bssid = macText(attributes->wlanAssociationAttributes.dot11Bssid);
            profile = utf8(attributes->strProfileName);
        }
        WlanFreeMemory(attributes);
        return connected;
    }

    bool radioState(WLAN_RADIO_STATE& state) const {
        DWORD size = 0;
        WLAN_RADIO_STATE* data = nullptr;
        if (!present
            || WlanQueryInterface(handle, &guid, wlan_intf_opcode_radio_state, nullptr, &size,
                   reinterpret_cast<PVOID*>(&data), nullptr) != ERROR_SUCCESS)
            return false;
        state = *data;
        WlanFreeMemory(data);
        return true;
    }

    std::vector<std::string> profiles() const {
        std::vector<std::string> names;
        WLAN_PROFILE_INFO_LIST* list = nullptr;
        if (present && WlanGetProfileList(handle, &guid, nullptr, &list) == ERROR_SUCCESS) {
            for (DWORD i = 0; i < list->dwNumberOfItems; ++i)
                names.push_back(utf8(list->ProfileInfo[i].strProfileName));
            WlanFreeMemory(list);
        }
        return names;
    }

    // The saved profile's XML, which never includes the key without elevation.
    std::string profileXml(const std::string& name) const {
        LPWSTR xml = nullptr;
        DWORD flags = 0;
        DWORD access = 0;
        if (!present || WlanGetProfile(handle, &guid, wide(name).c_str(), nullptr, &xml, &flags, &access) != ERROR_SUCCESS)
            return {};
        const std::string result = utf8(xml);
        WlanFreeMemory(xml);
        return result;
    }
};

struct Network {
    std::string ssid;
    std::string bssid;
    std::string security;
    ULONG signal = 0;
    ULONG frequency = 0; // MHz
    bool active = false;
};

// Fails with ERROR_ACCESS_DENIED when Windows' location permission is off.
DWORD scanResults(const Wlan& wlan, std::vector<Network>& networks) {
    if (!wlan.present)
        return ERROR_NOT_FOUND;

    std::map<std::string, std::string> security;
    WLAN_AVAILABLE_NETWORK_LIST* available = nullptr;
    DWORD result = WlanGetAvailableNetworkList(wlan.handle, &wlan.guid, 0, nullptr, &available);
    if (result != ERROR_SUCCESS)
        return result;
    for (DWORD i = 0; i < available->dwNumberOfItems; ++i) {
        const auto& network = available->Network[i];
        security[ssidText(network.dot11Ssid)] = authName(network.dot11DefaultAuthAlgorithm);
    }
    WlanFreeMemory(available);

    std::string ssid;
    std::string bssid;
    std::string profile;
    wlan.current(ssid, bssid, profile);

    WLAN_BSS_LIST* list = nullptr;
    result = WlanGetNetworkBssList(wlan.handle, &wlan.guid, nullptr, dot11_BSS_type_any, FALSE, nullptr, &list);
    if (result != ERROR_SUCCESS)
        return result;
    for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
        const auto& entry = list->wlanBssEntries[i];
        Network network;
        network.ssid = ssidText(entry.dot11Ssid);
        network.bssid = macText(entry.dot11Bssid);
        network.signal = entry.uLinkQuality;
        network.frequency = entry.ulChCenterFrequency / 1000;
        network.security = security[network.ssid];
        network.active = network.bssid == bssid;
        networks.push_back(std::move(network));
    }
    WlanFreeMemory(list);
    std::sort(networks.begin(), networks.end(), [](const Network& a, const Network& b) {
        return a.active != b.active ? a.active : a.signal > b.signal;
    });
    return ERROR_SUCCESS;
}

int listNetworks(const std::string& fields, bool rescan) {
    Wlan wlan;
    if (rescan && wlan.present) {
        WlanScan(wlan.handle, &wlan.guid, nullptr, nullptr, nullptr);
        Sleep(3500);
    }
    std::vector<Network> networks;
    const DWORD result = scanResults(wlan, networks);
    if (result == ERROR_ACCESS_DENIED)
        return fail("Windows location permission is off, so Wi-Fi networks cannot be listed");
    if (result != ERROR_SUCCESS)
        return fail("Wi-Fi is unavailable (code " + std::to_string(result) + ")");

    for (const auto& n : networks) {
        std::string line;
        size_t start = 0;
        while (start <= fields.size()) {
            const size_t end = fields.find(',', start);
            const std::string field = fields.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (!line.empty() || start)
                line += ':';
            if (field == "ACTIVE")
                line += n.active ? "yes" : "no";
            else if (field == "SIGNAL")
                line += std::to_string(n.signal);
            else if (field == "FREQ")
                line += std::to_string(n.frequency) + " MHz";
            else if (field == "SSID")
                line += escape(n.ssid);
            else if (field == "BSSID")
                line += escape(n.bssid);
            else if (field == "SECURITY")
                line += n.security;
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
        print(line);
    }
    return 0;
}

int deviceStatus() {
    Wlan wlan;
    std::string ssid;
    std::string bssid;
    std::string profile;
    const bool associated = wlan.current(ssid, bssid, profile);
    for (const auto& a : adapters()) {
        const bool connected = a.up && !a.addresses.empty();
        const char* state = connected ? "connected" : a.wifi ? "disconnected" : "unavailable";
        std::string connection = !connected ? "" : a.wifi && associated ? profile : a.name;
        print(escape(a.name) + (a.wifi ? ":wifi:" : ":ethernet:") + state + ":" + escape(connection));
    }
    return 0;
}

int deviceShow(const std::string& name) {
    for (const auto& a : adapters()) {
        if (a.name != name)
            continue;
        print("GENERAL.HWADDR:" + a.mac);
        for (size_t i = 0; i < a.addresses.size(); ++i)
            print("IP4.ADDRESS[" + std::to_string(i + 1) + "]:" + a.addresses[i]);
        print("IP4.GATEWAY:" + (a.gateways.empty() ? std::string("--") : a.gateways.front()));
        for (size_t i = 0; i < a.dns.size(); ++i)
            print("IP4.DNS[" + std::to_string(i + 1) + "]:" + a.dns[i]);
        return 0;
    }
    return fail("no device named " + name, 10);
}

int radio(const std::vector<std::string>& args) {
    Wlan wlan;
    WLAN_RADIO_STATE state{};
    if (!wlan.radioState(state))
        return fail("no Wi-Fi adapter");

    if (args.size() < 3) {
        bool on = false;
        for (DWORD i = 0; i < state.dwNumberOfPhys; ++i) {
            const auto& phy = state.PhyRadioState[i];
            on = on || (phy.dot11SoftwareRadioState == dot11_radio_state_on
                           && phy.dot11HardwareRadioState != dot11_radio_state_off);
        }
        print(on ? "enabled" : "disabled");
        return 0;
    }

    for (DWORD i = 0; i < state.dwNumberOfPhys; ++i) {
        WLAN_PHY_RADIO_STATE phy = state.PhyRadioState[i];
        phy.dot11SoftwareRadioState = args[2] == "on" ? dot11_radio_state_on : dot11_radio_state_off;
        const DWORD result =
            WlanSetInterface(wlan.handle, &wlan.guid, wlan_intf_opcode_radio_state, sizeof(phy), &phy, nullptr);
        if (result != ERROR_SUCCESS)
            return fail("Windows refused to switch the radio (code " + std::to_string(result) + ")");
    }
    return 0;
}

int connectProfile(const std::string& name) {
    Wlan wlan;
    const auto profiles = wlan.profiles();
    if (std::find(profiles.begin(), profiles.end(), name) == profiles.end()) {
        ShellExecuteW(nullptr, L"open", L"ms-availablenetworks:", nullptr, nullptr, SW_SHOWNORMAL);
        return fail("join new networks from the Windows Wi-Fi panel, which was opened");
    }
    const std::wstring profile = wide(name);
    WLAN_CONNECTION_PARAMETERS parameters{};
    parameters.wlanConnectionMode = wlan_connection_mode_profile;
    parameters.strProfile = profile.c_str();
    parameters.dot11BssType = dot11_BSS_type_any;
    const DWORD result = WlanConnect(wlan.handle, &wlan.guid, &parameters, nullptr);
    if (result != ERROR_SUCCESS)
        return fail("could not connect (code " + std::to_string(result) + ")");
    print("Connection activated");
    return 0;
}

int disconnect() {
    Wlan wlan;
    if (!wlan.present || WlanDisconnect(wlan.handle, &wlan.guid, nullptr) != ERROR_SUCCESS)
        return fail("could not disconnect");
    return 0;
}

// ── Saved networks ───────────────────────────────────────────────────────────

std::string xmlText(const std::string& value) {
    std::string result;
    for (const char c : value) {
        if (c == '&')
            result += "&amp;";
        else if (c == '<')
            result += "&lt;";
        else if (c == '>')
            result += "&gt;";
        else
            result += c;
    }
    return result;
}

bool storeProfile(const Wlan& wlan, const std::wstring& xml) {
    DWORD reason = 0;
    // Everyone's profile if allowed, otherwise this user's.
    for (const DWORD flags : { 0ul, static_cast<DWORD>(WLAN_PROFILE_USER) }) {
        if (WlanSetProfile(wlan.handle, &wlan.guid, flags, xml.c_str(), nullptr, TRUE, nullptr, &reason) == ERROR_SUCCESS)
            return true;
    }
    return false;
}

// What the network is using, from the last scan: "" open, "WPA2", "WPA3"...
std::string securityOf(const Wlan& wlan, const std::string& ssid, bool& seen) {
    std::vector<Network> networks;
    scanResults(wlan, networks);
    for (const auto& network : networks) {
        if (network.ssid == ssid) {
            seen = true;
            return network.security;
        }
    }
    seen = false;
    return {};
}

// Saves a network. An empty password means an open one.
int addProfile(const std::string& ssid, const std::string& password, bool hidden) {
    Wlan wlan;
    if (!wlan.present)
        return fail("no Wi-Fi adapter");
    bool seen = false;
    const std::string security = securityOf(wlan, ssid, seen);
    if (security.find("802.1X") != std::string::npos) {
        ShellExecuteW(nullptr, L"open", L"ms-availablenetworks:", nullptr, nullptr, SW_SHOWNORMAL);
        return fail("join company networks from the Windows Wi-Fi panel, which was opened");
    }
    if (!password.empty() && (password.size() < 8 || password.size() > 63))
        return fail("802-11-wireless-security.psk: the password must be 8 to 63 characters");

    const std::string name = xmlText(ssid);
    std::string xml = "<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
                      "<name>"
        + name + "</name><SSIDConfig><SSID><name>" + name + "</name></SSID><nonBroadcast>" + (hidden ? "true" : "false")
        + "</nonBroadcast></SSIDConfig><connectionType>ESS</connectionType><connectionMode>auto</connectionMode>"
          "<MSM><security><authEncryption><authentication>"
        + (password.empty() ? "open" : security == "WPA3" ? "WPA3SAE" : "WPA2PSK") + "</authentication><encryption>"
        + (password.empty() ? "none" : "AES") + "</encryption><useOneX>false</useOneX></authEncryption>";
    if (!password.empty())
        xml += "<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>" + xmlText(password)
            + "</keyMaterial></sharedKey>";
    xml += "</security></MSM></WLANProfile>";
    if (!storeProfile(wlan, wide(xml)))
        return fail("Windows did not accept the network settings");
    return 0;
}

int join(const std::string& ssid, const std::string& password) {
    Wlan wlan;
    if (!wlan.present)
        return fail("no Wi-Fi adapter");
    const auto profiles = wlan.profiles();
    const bool saved = std::find(profiles.begin(), profiles.end(), ssid) != profiles.end();
    if (!password.empty() || !saved) {
        bool seen = false;
        if (password.empty() && !securityOf(wlan, ssid, seen).empty())
            return fail("Secrets were required, but not provided");
        if (const int result = addProfile(ssid, password, false))
            return result;
    }
    return connectProfile(ssid);
}

int forget(const std::string& name) {
    Wlan wlan;
    if (!wlan.present || WlanDeleteProfile(wlan.handle, &wlan.guid, wide(name).c_str(), nullptr) != ERROR_SUCCESS)
        return fail("could not forget " + name, 10);
    return 0;
}

int setAutoconnect(const std::string& name, bool automatic) {
    Wlan wlan;
    LPWSTR text = nullptr;
    DWORD flags = 0;
    DWORD access = 0;
    if (!wlan.present
        || WlanGetProfile(wlan.handle, &wlan.guid, wide(name).c_str(), nullptr, &text, &flags, &access) != ERROR_SUCCESS)
        return fail("no saved network named " + name, 10);
    std::wstring xml = text;
    WlanFreeMemory(text);
    const std::wstring from = automatic ? L"<connectionMode>manual<" : L"<connectionMode>auto<";
    const std::wstring to = automatic ? L"<connectionMode>auto<" : L"<connectionMode>manual<";
    if (const size_t at = xml.find(from); at != std::wstring::npos) {
        // The key comes back encrypted for this PC and is accepted as it is.
        if (!storeProfile(wlan, xml.replace(at, from.size(), to)))
            return fail("Windows did not accept the change");
    }
    return 0;
}

int savedConnections() {
    Wlan wlan;
    for (const auto& name : wlan.profiles())
        print(escape(name) + ":802-11-wireless");
    return 0;
}

std::string xmlValue(const std::string& xml, const std::string& tag) {
    const size_t start = xml.find("<" + tag + ">");
    const size_t end = xml.find("</" + tag + ">");
    if (start == std::string::npos || end == std::string::npos)
        return {};
    return xml.substr(start + tag.size() + 2, end - start - tag.size() - 2);
}

int showConnection(const std::string& name) {
    Wlan wlan;
    const std::string xml = wlan.profileXml(name);
    if (xml.empty())
        return fail("no saved network named " + name, 10);
    const std::string auth = xmlValue(xml, "authentication");
    // <name> appears first for the profile and again inside <SSID>.
    const size_t ssidStart = xml.find("<SSID>");
    const std::string ssid = ssidStart == std::string::npos ? name : xmlValue(xml.substr(ssidStart), "name");
    print("connection.autoconnect:" + std::string(xmlValue(xml, "connectionMode") == "manual" ? "no" : "yes"));
    print("802-11-wireless.ssid:" + (ssid.empty() ? name : ssid));
    print("802-11-wireless-security.key-mgmt:"
        + std::string(auth == "open" ? "" : auth.rfind("WPA3", 0) == 0 ? "sae" : "wpa-psk"));
    return 0;
}

HANDLE parentProcess() {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    DWORD parent = 0;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (entry.th32ProcessID == GetCurrentProcessId()) {
            parent = entry.th32ParentProcessID;
            break;
        }
    }
    CloseHandle(snapshot);
    return parent ? OpenProcess(SYNCHRONIZE, FALSE, parent) : nullptr;
}

// Prints a line whenever the network changes, until the shell goes away.
int monitor() {
    const HANDLE changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE notification = nullptr;
    NotifyIpInterfaceChange(
        AF_UNSPEC, [](PVOID context, PMIB_IPINTERFACE_ROW, MIB_NOTIFICATION_TYPE) { SetEvent(context); }, changed, FALSE,
        &notification);
    Wlan wlan;
    if (wlan.handle) {
        WlanRegisterNotification(
            wlan.handle, WLAN_NOTIFICATION_SOURCE_ACM, TRUE,
            [](PWLAN_NOTIFICATION_DATA data, PVOID context) {
                // Scans finish constantly and change nothing on screen.
                if (data->NotificationCode != wlan_notification_acm_scan_complete)
                    SetEvent(context);
            },
            changed, nullptr, nullptr);
    }

    const HANDLE parent = parentProcess();
    const HANDLE handles[] = { changed, parent };
    for (;;) {
        if (WaitForMultipleObjects(parent ? 2 : 1, handles, FALSE, INFINITE) != WAIT_OBJECT_0)
            return 0;
        Sleep(500); // changes arrive in bursts
        ResetEvent(changed);
        if (!print("changed"))
            return 0;
    }
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> args;
    std::string fields;
    bool rescan = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = utf8(argv[i]);
        if (arg == "-t")
            continue;
        if ((arg == "-f" || arg == "-g") && i + 1 < argc) {
            fields = utf8(argv[++i]);
        } else if (arg == "--rescan" && i + 1 < argc) {
            rescan = utf8(argv[++i]) == "yes";
        } else {
            args.push_back(arg);
        }
    }
    const auto at = [&args](size_t i) { return i < args.size() ? args[i] : std::string(); };
    const std::string object = at(0);
    const std::string verb = at(1);

    if (object == "monitor")
        return monitor();
    if (object == "radio" && verb == "wifi")
        return radio(args);
    if (object == "connection" || object == "c") {
        if (verb == "show")
            return at(2).empty() ? savedConnections() : showConnection(at(2));
        if (verb == "up")
            return connectProfile(at(2));
        if (verb == "down")
            return disconnect();
        if (verb == "delete")
            return forget(at(2));
        // "add type wifi con-name X ssid X ... <key> <value>"
        if (verb == "add") {
            std::string ssid, password;
            bool hidden = false;
            for (size_t i = 2; i + 1 < args.size(); i += 2) {
                if (args[i] == "ssid")
                    ssid = args[i + 1];
                else if (args[i] == "802-11-wireless.hidden")
                    hidden = args[i + 1] == "yes";
                else if (args[i].size() >= 4 && args[i].compare(args[i].size() - 4, 4, ".psk") == 0)
                    password = args[i + 1];
            }
            return ssid.empty() ? fail("no network name", 2) : addProfile(ssid, password, hidden);
        }
        if (verb == "modify" && at(3) == "connection.autoconnect")
            return setAutoconnect(at(2), at(4) == "yes");
        ShellExecuteW(nullptr, L"open", L"ms-settings:network-wifi", nullptr, nullptr, SW_SHOWNORMAL);
        return fail("change saved networks in Windows Settings, which was opened");
    }
    if (object == "device" || object == "dev" || object == "d") {
        if (verb == "status")
            return deviceStatus();
        if (verb == "show")
            return deviceShow(at(2));
        if (verb == "disconnect")
            return disconnect();
        if (verb == "wifi" || verb == "w") {
            if (at(2) == "rescan") {
                rescan = true;
            } else if (at(2) == "connect") {
                return join(at(3), at(4) == "password" ? at(5) : std::string());
            }
            return listNetworks(fields.empty() ? "SSID,SIGNAL,SECURITY" : fields, rescan);
        }
    }
    return fail("not supported on Windows", 2);
}
