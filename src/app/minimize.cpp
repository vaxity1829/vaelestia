#include "minimize.hpp"

#include <qcoreapplication.h>
#include <qset.h>
#include <qsettings.h>
#include <qtimer.h>

#include <atomic>

#include <windows.h>
#include <dwmapi.h>

#include "wm/wm.hpp"

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

// The minimise animation as it was before we turned it off. Saved to disk so a
// crash cannot make "off" the value that gets restored later.
constexpr auto kAnimationKey = u"minimizeAnimation";

HWINEVENTHOOK minimiseHook = nullptr;
HWINEVENTHOOK showHook = nullptr;
HWINEVENTHOOK focusHook = nullptr;
std::atomic<bool> blocking = false; // read by the mouse hook's thread
QSet<HWND> quiet;    // no open and close animations
QSet<HWND> stripped; // minimise box removed

int animation() {
    ANIMATIONINFO info{ sizeof(info), 0 };
    SystemParametersInfoW(SPI_GETANIMATION, sizeof(info), &info, 0);
    return info.iMinAnimate;
}

// Not written to the user profile: signing out undoes it.
void setAnimation(int on) {
    ANIMATIONINFO info{ sizeof(info), on };
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(info), &info, 0);
}

// A borderless window filling its monitor is usually a game, which minimises
// itself when it loses focus. Bringing it back would take the focus back too.
bool fillsScreen(HWND window) {
    if ((GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
        return false;
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetWindowPlacement(window, &placement)
        || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return false;
    const RECT& own = placement.rcNormalPosition;
    const RECT& screen = monitor.rcMonitor;
    return own.right - own.left >= screen.right - screen.left && own.bottom - own.top >= screen.bottom - screen.top;
}

bool appWindow(HWND window) {
    return IsWindowVisible(window) && GetAncestor(window, GA_ROOT) == window
        && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE));
}

void frameChanged(HWND window) {
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
        SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

// Takes away a window's ways to minimise, and the animation for the ways that
// cannot be taken away (a program minimising itself).
void tame(HWND window) {
    if (!appWindow(window) || fillsScreen(window))
        return;
    const BOOL off = TRUE;
    if (SUCCEEDED(DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off))))
        quiet.insert(window);
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    if ((style & WS_CAPTION) != WS_CAPTION || !(style & WS_MINIMIZEBOX))
        return;
    wm::remember('M', window, true);
    SetWindowLongPtrW(window, GWL_STYLE, style & ~static_cast<LONG_PTR>(WS_MINIMIZEBOX));
    if (GetWindowLongPtrW(window, GWL_STYLE) & WS_MINIMIZEBOX) { // elevated
        wm::remember('M', window, false);
        return;
    }
    stripped.insert(window);
    frameChanged(window);
}

void untame() {
    for (const HWND window : std::as_const(stripped)) {
        if (IsWindow(window)) {
            SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | WS_MINIMIZEBOX);
            frameChanged(window);
        }
        wm::remember('M', window, false);
    }
    stripped.clear();
    const BOOL off = FALSE;
    for (const HWND window : std::as_const(quiet))
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
    quiet.clear();
}

void CALLBACK minimised(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF || GetAncestor(window, GA_ROOT) != window)
        return;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)
        return;
    // Not at once: an app that minimises to the tray hides its window just after.
    QTimer::singleShot(30, qApp, [window] {
        if (blocking && IsWindowVisible(window) && IsIconic(window) && !fillsScreen(window))
            ShowWindowAsync(window, SW_RESTORE);
    });
}

void CALLBACK appeared(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (window && object == OBJID_WINDOW && child == CHILDID_SELF)
        tame(window);
}

HWINEVENTHOOK watch(DWORD event, WINEVENTPROC callback) {
    return SetWinEventHook(event, event, nullptr, callback, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

} // namespace

void blockMinimizing(bool block) {
    QSettings settings;
    const QString key = QString::fromUtf16(kAnimationKey);
    if (block) {
        if (blocking)
            return;
        blocking = true;
        minimiseHook = watch(EVENT_SYSTEM_MINIMIZESTART, &minimised);
        showHook = watch(EVENT_OBJECT_SHOW, &appeared);
        focusHook = watch(EVENT_SYSTEM_FOREGROUND, &appeared);
        if (!settings.contains(key))
            settings.setValue(key, animation());
        setAnimation(0);
        EnumWindows(
            [](HWND window, LPARAM) -> BOOL {
                tame(window);
                return TRUE;
            },
            0);
        return;
    }
    blocking = false;
    // A run that was killed leaves windows without their animations.
    static bool cleaned = false;
    if (!cleaned) {
        cleaned = true;
        EnumWindows(
            [](HWND window, LPARAM) -> BOOL {
                const BOOL off = FALSE;
                if (appWindow(window))
                    DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
                return TRUE;
            },
            0);
    }
    for (HWINEVENTHOOK* hook : { &minimiseHook, &showHook, &focusHook }) {
        if (*hook)
            UnhookWinEvent(*hook);
        *hook = nullptr;
    }
    untame();
    if (settings.contains(key)) {
        setAnimation(settings.value(key).toInt());
        settings.remove(key);
    }
}

bool minimizingBlocked() {
    return blocking;
}

bool isMinimizeButton(long x, long y) {
    if (!blocking)
        return false;
    const HWND window = GetAncestor(WindowFromPoint({ x, y }), GA_ROOT);
    RECT rect{};
    // Title bars are at the top: do not question the window about anything else.
    if (!window || !GetWindowRect(window, &rect) || y > rect.top + 80)
        return false;
    DWORD_PTR part = HTNOWHERE;
    return SendMessageTimeoutW(window, WM_NCHITTEST, 0, MAKELPARAM(x, y), SMTO_ABORTIFHUNG, 80, &part)
        && part == HTMINBUTTON;
}

} // namespace app
