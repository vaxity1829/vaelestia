#include "focusguard.hpp"

#include "wm.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qtimer.h>

#include <string>

namespace wm::focusguard {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr wchar_t kClass[] = L"VaelestiaFocus";
constexpr int kInterval = 150;

HWND guard = nullptr;
QTimer* timer = nullptr;
std::function<HWND()> wanted;
ULONGLONG lastTakeBack = 0;

DWORD processOf(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

// Run as administrator: Windows keeps input and window changes of ours out.
bool elevated(DWORD id) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process)
        return true;
    HANDLE token = nullptr;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool read = OpenProcessToken(process, TOKEN_QUERY, &token)
        && GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    if (token)
        CloseHandle(token);
    CloseHandle(process);
    return !read || elevation.TokenIsElevated;
}

// A window too small to see, which can take the focus and keep it from us.
bool isTrap(HWND window) {
    RECT rect{};
    if (!window || window == guard || !IsWindowVisible(window)
        || (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_NOACTIVATE) || !GetWindowRect(window, &rect))
        return false;
    if (rect.right - rect.left > 8 || rect.bottom - rect.top > 8)
        return false;
    const DWORD process = processOf(window);
    return process != GetCurrentProcessId() && elevated(process);
}

HWND highestTrap() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND window, LPARAM result) -> BOOL {
            if (!isTrap(window))
                return TRUE;
            *reinterpret_cast<HWND*>(result) = window;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

// Puts our window between `trap` and whatever is above it.
void standAbove(HWND trap) {
    const DWORD owner = processOf(trap);
    for (HWND above = GetWindow(trap, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
        if (above == guard)
            return; // already there
        if (IsWindowVisible(above) && processOf(above) != owner)
            break;
    }
    constexpr UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    // Windows refuses a place next to an administrator's window, and programs
    // keep hidden ones around theirs: go up until a place is accepted.
    for (HWND above = GetWindow(trap, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
        if (above != guard && processOf(above) != owner && SetWindowPos(guard, above, 0, 0, 0, 0, flags))
            return;
    }
    SetWindowPos(guard, HWND_TOP, 0, 0, 0, 0, flags);
}

void passOn() {
    if (!guard || GetForegroundWindow() != guard)
        return;
    const HWND next = wanted ? wanted() : nullptr;
    activate(next ? next : GetShellWindow());
}

// The trap has the focus anyway. Windows refuses to give it to us, but not to a
// program just started, which focus.exe (next to the shell) makes use of.
void takeBack() {
    if (GetTickCount64() - lastTakeBack < 1500)
        return;
    lastTakeBack = GetTickCount64();
    const QString program = QCoreApplication::applicationDirPath() + u"/focus.exe"_s;
    std::wstring command = u"\"%1\""_s.arg(QDir::toNativeSeparators(program)).toStdWString();
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

void check() {
    if (!guard)
        return;
    const HWND front = GetForegroundWindow();
    if (front == guard) {
        passOn();
    } else if (isTrap(front)) {
        takeBack();
    } else if (const HWND trap = highestTrap()) {
        standAbove(trap);
    }
}

LRESULT CALLBACK message(HWND window, UINT type, WPARAM wParam, LPARAM lParam) {
    // It can have the focus for a moment, and so be asked to close (Win+Q,
    // say): only stop() takes it away.
    if (type == WM_CLOSE)
        return 0;
    if (type == WM_ACTIVATE && LOWORD(wParam) != WA_INACTIVE)
        QTimer::singleShot(30, qApp, &check);
    return DefWindowProcW(window, type, wParam, lParam);
}

} // namespace

void start(std::function<HWND()> next) {
    if (guard)
        return;
    wanted = std::move(next);
    static const bool registered = [] {
        WNDCLASSW description{};
        description.lpfnWndProc = &message;
        description.hInstance = GetModuleHandleW(nullptr);
        description.lpszClassName = kClass;
        return RegisterClassW(&description) != 0;
    }();
    if (!registered)
        return;
    // Off screen, and a tool window: in no taskbar, switcher or workspace.
    guard = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, -200, -200, 1, 1, nullptr, nullptr,
        GetModuleHandleW(nullptr), nullptr);
    if (!guard)
        return;
    // Not ShowWindow, whose first call obeys how the program was started.
    SetWindowPos(guard, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, qApp, &check);
    timer->start(kInterval);
}

void stop() {
    delete timer;
    timer = nullptr;
    if (guard)
        DestroyWindow(guard);
    guard = nullptr;
    wanted = nullptr;
}

} // namespace wm::focusguard
