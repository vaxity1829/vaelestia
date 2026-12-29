// vaelestia-host: what stands between the shell and a black screen.
//
//   --shell                 be the Windows shell: start Explorer underneath and
//                           the shell on top, keep it running, and give the
//                           Windows desktop back if it cannot stay up
//   --enable | --disable    use, or stop using, this as the shell at sign-in
//   --restore               --disable, and start the Windows desktop now
//   --guard <pid> <state>   bring the hidden taskbar back when <pid> ends
//   --tidy <pid> <file>     when <pid> ends, show the windows it left hidden and
//                           give back the minimise buttons it took
//
// Only the current user's registry is changed; no administrator rights needed.
// "Replace Explorer" is --shell (see src/app/desktopui.hpp): Store apps and
// Settings will not run with Explorer gone altogether, so it stays underneath.

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../wm/cloak.hpp"

namespace {

constexpr auto kWinlogonKey = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";
constexpr auto kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto kRunOnceKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce";
constexpr auto kRun32Key = L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto kApprovedKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\";
constexpr auto kSessionKey = L"Software\\CaelestiaShell\\Session";
constexpr DWORD kRestartCode = 42; // the shell asks to be started again
constexpr int kBringBackHotkey = 1;

std::wstring folder() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    const std::wstring full = path;
    return full.substr(0, full.find_last_of(L'\\'));
}

std::wstring shellValue() {
    return L"\"" + folder() + L"\\vaelestia-host.exe\" --shell";
}

bool enable() {
    const std::wstring value = shellValue();
    return RegSetKeyValueW(HKEY_CURRENT_USER, kWinlogonKey, L"Shell", REG_SZ, value.c_str(),
               static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)))
        == ERROR_SUCCESS;
}

bool disable() {
    const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, kWinlogonKey, L"Shell");
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

bool enabled() {
    wchar_t value[1024]{};
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, kWinlogonKey, L"Shell", RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS
        && (std::wstring(value).find(L"vaelestia-host") != std::wstring::npos
            || std::wstring(value).find(L"caelestia-host") != std::wstring::npos);
}

HANDLE start(const std::wstring& command) {
    std::vector<wchar_t> line(command.begin(), command.end());
    line.push_back(0);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
}

HWND explorerTaskbar() {
    for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, L"Shell_TrayWnd", nullptr));) {
        DWORD process = 0;
        GetWindowThreadProcessId(bar, &process);
        wchar_t path[MAX_PATH]{};
        DWORD length = MAX_PATH;
        if (const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process)) {
            QueryFullProcessImageNameW(handle, 0, path, &length);
            CloseHandle(handle);
        }
        const std::wstring name = path;
        if (name.size() >= 12 && _wcsicmp(name.c_str() + name.size() - 12, L"explorer.exe") == 0)
            return bar;
    }
    return nullptr;
}

// Whether the taskbar is there and answering. While Explorer is still setting
// itself up it is not, and a program that calls on it then waits as long as it
// takes (registering a panel's screen edge is such a call).
bool desktopReady() {
    const HWND bar = explorerTaskbar();
    DWORD_PTR answer = 0;
    return bar && SendMessageTimeoutW(bar, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &answer);
}

// Explorer only becomes the desktop, taskbar and all, while the registry names
// it as the shell; started otherwise it just opens a folder window.
void startDesktop() {
    if (explorerTaskbar())
        return;
    const bool replaced = enabled();
    if (replaced)
        disable();
    wchar_t windows[MAX_PATH]{};
    GetWindowsDirectoryW(windows, MAX_PATH);
    if (const HANDLE explorer = start(std::wstring(windows) + L"\\explorer.exe"))
        CloseHandle(explorer);
    // Long enough at a slow sign-in: named too soon again, it stays a window.
    for (int i = 0, steady = 0; i < 200 && steady < 10; ++i) {
        steady = desktopReady() ? steady + 1 : 0;
        Sleep(100);
    }
    if (replaced)
        enable();
}

int guard(DWORD process, LPARAM state) {
    if (const HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, process)) {
        WaitForSingleObject(handle, INFINITE);
        CloseHandle(handle);
    }
    const HWND primary = explorerTaskbar();
    if (!primary)
        return 0;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = primary;
    data.lParam = state;
    SHAppBarMessage(ABM_SETSTATE, &data);
    ShowWindow(primary, SW_SHOWNA);
    for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr));)
        ShowWindow(bar, SW_SHOWNA);
    return 0;
}

// ── Windows the shell changed ───────────────────────────────────────────────

// The file lists them as "C|H|P|M window process"; see src/wm/wm.hpp.
int tidy(DWORD process, const wchar_t* path) {
    SetProcessDPIAware(); // window positions in real pixels, as the shell saw them
    if (const HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, process)) {
        WaitForSingleObject(handle, INFINITE);
        CloseHandle(handle);
    }
    FILE* file = nullptr;
    if (_wfopen_s(&file, path, L"rb") != 0 || !file)
        return 0; // left in order
    char kind = 0;
    unsigned long long window = 0;
    unsigned long owner = 0;
    while (fscanf_s(file, " %c %llu %lu", &kind, 1, &window, &owner) == 3) {
        const HWND target = reinterpret_cast<HWND>(static_cast<uintptr_t>(window));
        DWORD actual = 0;
        if (!IsWindow(target) || (GetWindowThreadProcessId(target, &actual), actual) != owner)
            continue;
        RECT rect{};
        if (kind == 'C')
            wm::setCloaked(target, false);
        else if (kind == 'H')
            ShowWindowAsync(target, SW_SHOWNA);
        else if (kind == 'P' && GetWindowRect(target, &rect) && rect.top > 10000) // wm::kParkDistance / 2
            SetWindowPos(target, nullptr, rect.left, rect.top - 20000, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        else if (kind == 'M')
            SetWindowLongPtrW(target, GWL_STYLE, GetWindowLongPtrW(target, GWL_STYLE) | WS_MINIMIZEBOX);
    }
    fclose(file);
    DeleteFileW(path);
    return 0;
}

// ── Startup programs, which Explorer would have run ─────────────────────────

// StartupApproved holds what Task Manager's Startup page switched off: an odd
// first byte means off.
bool approved(HKEY root, const wchar_t* list, const wchar_t* name) {
    for (const HKEY hive : { HKEY_CURRENT_USER, root }) {
        BYTE flags[32]{};
        DWORD size = sizeof(flags);
        const std::wstring key = std::wstring(kApprovedKey) + list;
        if (RegGetValueW(hive, key.c_str(), name, RRF_RT_REG_BINARY, nullptr, flags, &size) == ERROR_SUCCESS)
            return (flags[0] & 1) == 0;
    }
    return true;
}

void runKey(HKEY root, const wchar_t* path, const wchar_t* list, bool once) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path, 0, KEY_READ | (once ? KEY_SET_VALUE : 0), &key) != ERROR_SUCCESS)
        return;
    std::vector<std::pair<std::wstring, std::wstring>> entries;
    for (DWORD index = 0;; ++index) {
        wchar_t name[512]{};
        wchar_t command[4096]{};
        DWORD nameLength = 512;
        DWORD size = sizeof(command) - sizeof(wchar_t);
        DWORD type = 0;
        if (RegEnumValueW(key, index, name, &nameLength, nullptr, &type, reinterpret_cast<BYTE*>(command), &size)
            != ERROR_SUCCESS)
            break;
        if (type != REG_SZ && type != REG_EXPAND_SZ)
            continue;
        wchar_t expanded[4096]{};
        ExpandEnvironmentStringsW(command, expanded, 4096);
        entries.emplace_back(name, expanded);
    }
    for (const auto& [name, command] : entries) {
        if (name == L"CaelestiaShell" || (list && !approved(root, list, name.c_str())))
            continue;
        if (once)
            RegDeleteValueW(key, name.c_str());
        if (const HANDLE process = start(command))
            CloseHandle(process);
    }
    RegCloseKey(key);
}

void startupFolder(REFKNOWNFOLDERID id, HKEY root) {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
        return;
    const std::wstring directory = path;
    CoTaskMemFree(path);
    WIN32_FIND_DATAW found{};
    const HANDLE search = FindFirstFileW((directory + L"\\*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do {
        if ((found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN))
            || _wcsicmp(found.cFileName, L"desktop.ini") == 0 || !approved(root, L"StartupFolder", found.cFileName))
            continue;
        ShellExecuteW(nullptr, nullptr, (directory + L"\\" + found.cFileName).c_str(), nullptr, directory.c_str(),
            SW_SHOWNORMAL);
    } while (FindNextFileW(search, &found));
    FindClose(search);
}

void runStartupPrograms() {
    // Once per sign-in: the marker key is volatile and goes away at sign-out.
    HKEY marker = nullptr;
    DWORD disposition = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSessionKey, 0, nullptr, REG_OPTION_VOLATILE, KEY_WRITE, nullptr, &marker,
            &disposition)
        != ERROR_SUCCESS)
        return;
    RegCloseKey(marker);
    if (disposition != REG_CREATED_NEW_KEY)
        return;
    runKey(HKEY_LOCAL_MACHINE, kRunKey, L"Run", false);
    runKey(HKEY_LOCAL_MACHINE, kRun32Key, L"Run32", false);
    runKey(HKEY_CURRENT_USER, kRunKey, L"Run", false);
    runKey(HKEY_CURRENT_USER, kRunOnceKey, nullptr, true);
    startupFolder(FOLDERID_CommonStartup, HKEY_LOCAL_MACHINE);
    startupFolder(FOLDERID_Startup, HKEY_CURRENT_USER);
}

// ── The shell ───────────────────────────────────────────────────────────────

void announceReady() {
    // Winlogon keeps its "Welcome" screen up until the shell says it is there.
    for (const wchar_t* name : { L"msgina: ShellReadyEvent", L"Local\\ShellDesktopSwitchEvent", L"ShellDesktopSwitchEvent" }) {
        if (const HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name)) {
            SetEvent(event);
            CloseHandle(event);
        }
    }
    // With no taskbar, minimised windows would sit as title bars on the desktop.
    MINIMIZEDMETRICS metrics{};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoW(SPI_GETMINIMIZEDMETRICS, sizeof(metrics), &metrics, 0);
    metrics.iArrange |= ARW_HIDE;
    SystemParametersInfoW(SPI_SETMINIMIZEDMETRICS, sizeof(metrics), &metrics, 0);
}

// The shell's own switch, so that started by hand it does not take over again.
void forgetReplacement() {
    constexpr wchar_t off[] = L"false";
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Caelestia\\Caelestia Shell (Windows)", L"replaceExplorer", REG_SZ, off,
        sizeof(off));
}

int giveUp(const wchar_t* why) {
    disable();
    forgetReplacement();
    startDesktop();
    const std::wstring text = std::wstring(why)
        + L"\n\nThe Windows desktop is back, and Vaelestia will not replace it at the next sign-in.";
    MessageBoxW(nullptr, text.c_str(), L"Vaelestia Shell", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    return 1;
}

int runShell() {
    const HANDLE single = CreateMutexW(nullptr, FALSE, L"Local\\CaelestiaShellHost");
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;
    // The way out if the shell is up but unusable.
    RegisterHotKey(nullptr, kBringBackHotkey, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'E');

    // Explorer runs underneath: Settings, the Store and other apps need it, and
    // it runs the startup programs. The shell hides what of it shows.
    startDesktop();
    // Set after it: the programs Explorer starts are not run by this host.
    SetEnvironmentVariableW(L"CAELESTIA_HOST", L"1");

    const std::wstring command = L"\"" + folder() + L"\\vaelestia-shell.exe\"";
    HANDLE shell = start(command);
    if (!shell)
        return giveUp(L"Vaelestia Shell could not be started.");
    // Without it after all, its part is done here.
    if (!explorerTaskbar()) {
        announceReady();
        runStartupPrograms();
    }

    ULONGLONG crashes[2]{};
    int next = 0;
    for (;;) {
        const DWORD woke = MsgWaitForMultipleObjects(1, &shell, FALSE, INFINITE, QS_ALLINPUT);
        if (woke == WAIT_OBJECT_0 + 1) {
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_HOTKEY && message.wParam == kBringBackHotkey) {
                    TerminateProcess(shell, 1);
                    return giveUp(L"You pressed Ctrl+Alt+Shift+E.");
                }
                DispatchMessageW(&message);
            }
            continue;
        }

        DWORD code = 1;
        GetExitCodeProcess(shell, &code);
        CloseHandle(shell);
        if (code == 0) { // quit from the menu
            startDesktop();
            return 0;
        }
        if (code != kRestartCode) {
            // Three crashes inside two minutes is not going to get better.
            const ULONGLONG now = GetTickCount64();
            if (crashes[next] && now - crashes[next] < 120000)
                return giveUp(L"Vaelestia Shell stopped three times in two minutes.");
            crashes[next] = now;
            next = (next + 1) % 2;
            Sleep(1000);
        }
        shell = start(command);
        if (!shell)
            return giveUp(L"Vaelestia Shell could not be restarted.");
    }
}

} // namespace

int wmain(int count, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring mode = count > 1 ? argv[1] : L"";

    if (mode == L"--shell")
        return runShell();
    if (mode == L"--enable")
        return enable() ? 0 : 1;
    if (mode == L"--disable")
        return disable() ? 0 : 1;
    if (mode == L"--restore") {
        const bool done = disable();
        forgetReplacement();
        startDesktop();
        return done ? 0 : 1;
    }
    if (mode == L"--tidy" && count > 3)
        return tidy(wcstoul(argv[2], nullptr, 10), argv[3]);
    if (mode == L"--guard" && count > 3)
        return guard(wcstoul(argv[2], nullptr, 10), _wtoi(argv[3]));
    return 2;
}
