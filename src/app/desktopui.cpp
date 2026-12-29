#include "desktopui.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qsettings.h>
#include <qtimer.h>

#include <cstdlib>
#include <utility>

#include <windows.h>

#include "windowsquiet.hpp"

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr auto kSerializeKey
    = u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Serialize";
constexpr auto kWinlogonKey = u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";
// Set while the delay value is one the shell wrote, and so is its to remove.
constexpr auto kOwnsDelayKey = "ownsStartupDelay";

std::function<void(const char*)> openInstead;
HWINEVENTHOOK panels = nullptr;
HWINEVENTHOOK popups[2]{};
HWND blanked = nullptr;

// Explorer holds back the programs that start at sign-in for some seconds, the
// shell among them.
void startAtOnce(bool on) {
    QSettings serialize(QString::fromUtf16(kSerializeKey), QSettings::NativeFormat);
    QSettings settings;
    if (on) {
        if (serialize.contains(u"StartupDelayInMSec"_s))
            return;
        serialize.setValue(u"StartupDelayInMSec"_s, 0);
        settings.setValue(QLatin1String(kOwnsDelayKey), true);
    } else if (settings.value(QLatin1String(kOwnsDelayKey)).toBool()) {
        serialize.remove(u"StartupDelayInMSec"_s);
        settings.remove(QLatin1String(kOwnsDelayKey));
    }
}

QString programOf(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    wchar_t path[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process)) {
        QueryFullProcessImageNameW(handle, 0, path, &length);
        CloseHandle(handle);
    }
    return QString::fromWCharArray(path).section(u'\\', -1).toLower();
}

// The notification centre and the calendar run the height of the screen; a
// banner, which is nothing to close, does not.
bool tall(HWND window) {
    RECT rect{};
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    return GetWindowRect(window, &rect)
        && GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info)
        && rect.bottom - rect.top > (info.rcMonitor.bottom - info.rcMonitor.top) / 2;
}

// Windows hands the focus back once its panel has gone, and a drawer open by
// then would take that as a click elsewhere and close again.
void openOnceGone(HWND panel, const char* drawer, int waited) {
    if (GetForegroundWindow() == panel && waited < 1500) {
        QTimer::singleShot(50, qApp, [=] { openOnceGone(panel, drawer, waited + 50); });
        return;
    }
    QTimer::singleShot(250, qApp, [drawer] {
        if (openInstead)
            openInstead(drawer);
    });
}

void CALLBACK onForeground(HWINEVENTHOOK, DWORD, HWND window, LONG, LONG, DWORD, DWORD) {
    wchar_t name[64]{};
    if (!window || !GetClassNameW(window, name, 63) || wcscmp(name, L"Windows.UI.Core.CoreWindow") != 0)
        return;
    const QString program = programOf(window);
    const char* drawer = nullptr;
    if (program == u"searchhost.exe"_s || program == u"startmenuexperiencehost.exe"_s)
        drawer = "launcher";
    else if (program == u"shellexperiencehost.exe"_s && tall(window))
        drawer = "sidebar";
    if (!drawer)
        return;
    // Escape is how each of them is closed. It goes to whatever is in front, so
    // only while that is still the panel: elsewhere it would cancel something.
    if (GetForegroundWindow() != window)
        return;
    keybd_event(VK_ESCAPE, 0, 0, 0);
    keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
    openOnceGone(window, drawer, 0);
}

// The pop-up is one small untitled window of Explorer's, kept hidden between
// uses. Task switching and others are of the same class, but far larger.
bool isVolumePopup(HWND window) {
    wchar_t name[64]{};
    if (!window || !GetClassNameW(window, name, 63) || wcscmp(name, L"XamlExplorerHostIslandWindow") != 0
        || GetWindowTextLengthW(window) != 0)
        return false;
    RECT rect{};
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetWindowRect(window, &rect) || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info))
        return false;
    const int dpi = static_cast<int>(GetDpiForWindow(window));
    const LONG width = rect.right - rect.left;
    const LONG height = rect.bottom - rect.top;
    const LONG middle = (info.rcMonitor.left + info.rcMonitor.right) / 2;
    return width >= MulDiv(100, dpi, 96) && width <= MulDiv(420, dpi, 96) && height >= MulDiv(30, dpi, 96)
        && height <= MulDiv(120, dpi, 96) && std::abs((rect.left + rect.right) / 2 - middle) < MulDiv(60, dpi, 96)
        && rect.top > (info.rcMonitor.top + info.rcMonitor.bottom) / 2 && programOf(window) == u"explorer.exe"_s;
}

// An empty region: it goes on showing and hiding itself, with nothing to see.
void blank(HWND window) {
    if (window == blanked || !isVolumePopup(window))
        return;
    if (SetWindowRgn(window, CreateRectRgn(0, 0, 0, 0), TRUE))
        blanked = window;
}

void lookForPopup() {
    for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, L"XamlExplorerHostIslandWindow", nullptr));)
        blank(window);
}

void CALLBACK onPopup(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    if (event == EVENT_OBJECT_DESTROY) {
        if (window == blanked)
            blanked = nullptr; // Explorer ended; its next one makes another
        return;
    }
    blank(window);
}

} // namespace

void hideWindowsVolume(bool on) {
    constexpr DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    if (on && !popups[0]) {
        lookForPopup();
        // Explorer's alone: everyone's moves, the pointer's included, would keep
        // the interface's thread busy with nothing.
        DWORD explorer = 0;
        GetWindowThreadProcessId(FindWindowW(L"Progman", nullptr), &explorer);
        popups[0] = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, nullptr, &onPopup, explorer, 0, flags);
        popups[1] = SetWinEventHook(
            EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, &onPopup, explorer, 0, flags);
    } else if (!on && popups[0]) {
        for (auto& hook : popups) {
            if (hook)
                UnhookWinEvent(hook);
            hook = nullptr;
        }
        if (blanked && IsWindow(blanked))
            SetWindowRgn(blanked, nullptr, TRUE);
        blanked = nullptr;
    }
}

void standInForDesktop(bool on) {
    silenceWindowsBanners(on);
    startAtOnce(on);
}

void setWindowsShell(bool on, const QString& folder) {
    QSettings winlogon(QString::fromUtf16(kWinlogonKey), QSettings::NativeFormat);
    const QString host = folder + u"/vaelestia-host.exe"_s;
    if (on) {
        if (QFile::exists(host))
            winlogon.setValue(u"Shell"_s, u'"' + QDir::toNativeSeparators(host) + u"\" --shell"_s);
        return;
    }
    const QString now = winlogon.value(u"Shell"_s).toString();
    if (now.contains(u"vaelestia-host"_s) || now.contains(u"caelestia-host"_s))
        winlogon.remove(u"Shell"_s);
}

void guardPanels(bool on, std::function<void(const char*)> open) {
    openInstead = std::move(open);
    if (on && !panels) {
        panels = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, &onForeground, 0, 0,
            WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    } else if (!on && panels) {
        UnhookWinEvent(panels);
        panels = nullptr;
    }
}

} // namespace app
