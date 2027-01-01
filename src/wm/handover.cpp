#include "handover.hpp"

#include "wm.hpp"

#include <qcoreapplication.h>
#include <qtimer.h>

#include <windows.h>

namespace wm::handover {

namespace {

// How long after a launch the new program may still be on its way up.
constexpr ULONGLONG kLaunchWindow = 1500;
constexpr int kLaunchPatience = 3000;
// Long enough for a click elsewhere to have moved the focus there.
constexpr int kSettle = 60;

HWND lender = nullptr;
HWND aside = nullptr; // see steppedAside
ULONGLONG launchedAt = 0;
quint64 ticket = 0; // the latest request; earlier ones are dropped
std::function<bool()> wanted;

// One of the shell's own panels. Its settings window is an app like any other.
bool isPanel(HWND window) {
    if (!window)
        return false;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId() && (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
}

bool isClass(HWND window, const wchar_t* wanted) {
    wchar_t name[32]{};
    GetClassNameW(window, name, 31);
    return wcscmp(name, wanted) == 0;
}

bool isDesktop(HWND window) {
    return isClass(window, L"Progman") || isClass(window, L"WorkerW");
}

} // namespace

void borrow() {
    ++ticket; // whatever was about to be handed back stays borrowed
    const HWND front = GetForegroundWindow();
    // One panel after another: the lender is still whoever it was.
    if (!front || isPanel(front))
        return;
    lender = isClass(front, L"Shell_TrayWnd") ? nullptr : front;
    aside = nullptr;
}

void giveBack() {
    const quint64 mine = ++ticket;
    const bool starting = GetTickCount64() - launchedAt < kLaunchWindow;
    QTimer::singleShot(starting ? kLaunchPatience : kSettle, qApp, [mine, starting] {
        if (mine != ticket || (wanted && wanted()))
            return;
        const HWND front = GetForegroundWindow();
        // Clicked into another app, or what was started has come up.
        if (front && !isPanel(front))
            return;
        // Back into the game that minimised, unless something was started.
        if (!starting && lender && lender == aside && IsIconic(lender)) {
            aside = nullptr;
            ShowWindowAsync(lender, SW_RESTORE);
            return;
        }
        // A slow program must still be able to take the focus: the desktop
        // does not get it back from under a launch.
        if (lender && !(starting && isDesktop(lender)))
            focusBack(lender);
    });
}

void steppedAside(void* window) {
    aside = static_cast<HWND>(window);
}

void launched() {
    launchedAt = GetTickCount64();
}

void setStillWanted(std::function<bool()> stillWanted) {
    wanted = std::move(stillWanted);
}

} // namespace wm::handover
