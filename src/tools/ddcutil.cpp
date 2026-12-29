// The subset of `ddcutil` that the shell's Brightness.qml runs. A laptop's own
// panel is driven through the display driver (\\.\LCD), external monitors over
// DDC/CI. Displays that support neither are not listed.

#include "common.hpp"

#include <winioctl.h>

#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <ntddvdeo.h>
#include <physicalmonitorenumerationapi.h>

#include <algorithm>
#include <cstdlib>

using tool::fail;
using tool::print;
using tool::utf8;

namespace {

struct Display {
    std::string name;     // the name Qt gives the screen
    std::wstring device;  // \\.\DISPLAYn
    bool internal = false;
};

std::vector<Display> displays() {
    UINT32 pathCount = 0;
    UINT32 modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
        return {};
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr)
        != ERROR_SUCCESS)
        return {};

    std::vector<Display> found;
    for (UINT32 i = 0; i < pathCount; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), paths[i].sourceInfo.adapterId,
            paths[i].sourceInfo.id };
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = { DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), paths[i].targetInfo.adapterId,
            paths[i].targetInfo.id };
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS
            || DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS)
            continue;

        Display display;
        display.device = source.viewGdiDeviceName;
        // Qt's rule: the monitor's own name, else the GDI device name.
        display.name = utf8(target.monitorFriendlyDeviceName);
        if (display.name.empty())
            display.name = utf8(display.device);
        const auto technology = target.outputTechnology;
        display.internal = technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL
            || technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED
            || technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS
            || technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED;
        found.push_back(std::move(display));
    }
    return found;
}

// Percent, or -1 when unavailable. `level` >= 0 sets it first.
int panelBrightness(int level) {
    const HANDLE panel = CreateFileW(L"\\\\.\\LCD", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (panel == INVALID_HANDLE_VALUE)
        return -1;
    DWORD returned = 0;
    DISPLAY_BRIGHTNESS brightness{};
    if (level >= 0) {
        brightness.ucDisplayPolicy = DISPLAYPOLICY_BOTH;
        brightness.ucACBrightness = static_cast<UCHAR>(level);
        brightness.ucDCBrightness = static_cast<UCHAR>(level);
        if (!DeviceIoControl(panel, IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS, &brightness, sizeof(brightness), nullptr, 0,
                &returned, nullptr)) {
            CloseHandle(panel);
            return -1;
        }
    }
    int result = -1;
    if (DeviceIoControl(panel, IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS, nullptr, 0, &brightness, sizeof(brightness),
            &returned, nullptr)) {
        SYSTEM_POWER_STATUS power{};
        GetSystemPowerStatus(&power);
        result = power.ACLineStatus == 0 ? brightness.ucDCBrightness : brightness.ucACBrightness;
    }
    CloseHandle(panel);
    return result;
}

// Same contract as panelBrightness, over DDC/CI feature 0x10.
int monitorBrightness(const std::wstring& device, int level) {
    struct Search {
        const std::wstring& device;
        HMONITOR monitor = nullptr;
    } search{ device };
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM context) -> BOOL {
            auto* wanted = reinterpret_cast<Search*>(context);
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(monitor, &info) && wanted->device == info.szDevice)
                wanted->monitor = monitor;
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));

    DWORD count = 0;
    if (!search.monitor || !GetNumberOfPhysicalMonitorsFromHMONITOR(search.monitor, &count) || !count)
        return -1;
    std::vector<PHYSICAL_MONITOR> physical(count);
    if (!GetPhysicalMonitorsFromHMONITOR(search.monitor, count, physical.data()))
        return -1;

    int result = -1;
    DWORD current = 0;
    DWORD maximum = 0;
    const HANDLE handle = physical.front().hPhysicalMonitor;
    if (GetVCPFeatureAndVCPFeatureReply(handle, 0x10, nullptr, &current, &maximum) && maximum) {
        if (level >= 0 && SetVCPFeature(handle, 0x10, static_cast<DWORD>(level) * maximum / 100))
            result = level;
        else if (level < 0)
            result = static_cast<int>(current * 100 / maximum);
    }
    DestroyPhysicalMonitors(count, physical.data());
    return result;
}

int brightness(const Display& display, int level) {
    return display.internal ? panelBrightness(level) : monitorBrightness(display.device, level);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> args;
    int bus = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = utf8(argv[i]);
        if (arg == "-b" && i + 1 < argc)
            bus = std::atoi(utf8(argv[++i]).c_str());
        else if (arg != "--brief")
            args.push_back(arg);
    }
    if (args.empty())
        return fail("not supported on Windows", 2);

    const auto found = displays();
    if (args[0] == "detect") {
        for (size_t i = 0; i < found.size(); ++i) {
            if (brightness(found[i], -1) < 0)
                continue;
            print("Display " + std::to_string(i + 1));
            print("   I2C bus:  /dev/i2c-" + std::to_string(i + 1));
            print("   DRM connector:  " + found[i].name);
            print("");
        }
        return 0;
    }

    if (bus < 1 || bus > static_cast<int>(found.size()) || args.size() < 2 || args[1] != "10")
        return fail("no such display or feature");
    const Display& display = found[bus - 1];
    if (args[0] == "getvcp") {
        const int level = brightness(display, -1);
        if (level < 0)
            return fail("brightness is not readable on this display");
        print("VCP 10 C " + std::to_string(level) + " 100");
        return 0;
    }
    if (args[0] == "setvcp" && args.size() > 2) {
        const int level = std::clamp(std::atoi(args[2].c_str()), 0, 100);
        return brightness(display, level) < 0 ? fail("this display refused the brightness change") : 0;
    }
    return fail("not supported on Windows", 2);
}
