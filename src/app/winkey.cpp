#include "winkey.hpp"

#include <qcoreapplication.h>
#include <qstring.h>

#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <algorithm>
#include <atomic>
#include <thread>

#include "desktop.hpp"
#include "media.hpp"
#include "minimize.hpp"
#include "quickshell/explorer.hpp"
#include "wm/tiling.hpp"
#include "wm/wm.hpp"

namespace app {

namespace {

std::thread hookThread;
DWORD hookThreadId = 0;
std::function<void()> onTap;
std::atomic<bool> tapOpensLauncher = true;
std::atomic<bool> bindsOn = true;
std::atomic<bool> standingIn = false; // for Explorer's desktop
std::function<void(const char*)> openDrawer;

// Touched only by the hook thread.
bool winDown = false;
bool combined = false; // something else happened while Win was down
bool consumed = false; // ...and it was ours, so Windows did not see it
bool swallowed[256]{};  // keys whose press was taken: take the release too

struct Drag {
    HWND window = nullptr;
    bool resize = false;
    bool tiled = false; // a tile being resized: tiling.cpp sizes it
    bool left = false; // which edges a resize moves
    bool top = false;
    POINT from{};
    RECT rect{};
    DWORD lastMove = 0;
    SIZE sent{}; // the size last asked for, while resizing
} drag;
UINT swallowButtonUp = 0;

template <typename F>
void onGui(F action) {
    QMetaObject::invokeMethod(qApp, std::move(action), Qt::QueuedConnection);
}

INPUT key(WORD code, bool up, DWORD flags = 0) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = code;
    input.ki.dwFlags = flags | (up ? KEYEVENTF_KEYUP : 0);
    input.ki.dwExtraInfo = wm::kOwnInput;
    return input;
}

bool held(int code) {
    return (GetAsyncKeyState(code) & 0x8000) != 0;
}

bool winHeld() {
    return winDown && (held(VK_LWIN) || held(VK_RWIN));
}

// A game in exclusive fullscreen draws past every ordinary window, so our
// pop-up could not be seen: leave the volume keys to Windows, whose own can.
bool exclusiveFullscreen() {
    QUERY_USER_NOTIFICATION_STATE state{};
    return SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN;
}

void openDefaultBrowser() {
    wchar_t program[MAX_PATH]{};
    DWORD size = MAX_PATH;
    if (SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, L"https", L"open", program, &size)))
        ShellExecuteW(nullptr, nullptr, program, nullptr, nullptr, SW_SHOWNORMAL);
}

// The combinations Explorer provides, for when Explorer is not the shell.
bool runWithoutExplorer(DWORD code) {
    if (qs::shim::explorerTaskbar())
        return false;
    switch (code) {
    case 'E':
        ShellExecuteW(nullptr, nullptr, L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    case 'R':
        // The Run dialog.
        ShellExecuteW(nullptr, nullptr, L"rundll32.exe", L"shell32.dll,#61", nullptr, SW_SHOWNORMAL);
        return true;
    default:
        return false;
    }
}

void drawer(const char* name) {
    onGui([name] {
        if (openDrawer)
            openDrawer(name);
    });
}

// The combinations that bring up Explorer's own panels, while the shell stands
// in for it. Ones apps are opened with (Win+E, Win+I, Win+R) and tools (Win+V,
// Win+period, Win+L) stay with Windows.
bool explorerPanel(DWORD code, bool repeat) {
    if (held(VK_SHIFT) || held(VK_CONTROL) || held(VK_MENU))
        return false;
    const char* name = nullptr;
    switch (code) {
    case 'A': // quick settings
        name = "utilities";
        break;
    case 'N': // notifications
        name = "sidebar";
        break;
    case VK_TAB: // task view
        name = "dashboard";
        break;
    case 'X': // the power user menu
        name = "session";
        break;
    case 'B': // the tray
    case 'C': // Copilot
    case 'Z': // snap layouts
        return true;
    default:
        return false;
    }
    if (!repeat)
        drawer(name);
    return true;
}

// The window being dragged, with Win or by its own title bar.
HWND dragged() {
    if (drag.window)
        return drag.window;
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(0, &info) && (info.flags & GUI_INMOVESIZE) ? info.hwndMoveSize : nullptr;
}

// Hyprland's binds, as Caelestia's configuration sets them. `repeat` marks a
// key that is being held. Returns whether the key was taken.
bool bind(DWORD code, bool repeat) {
    const bool shift = held(VK_SHIFT);
    const bool ctrl = held(VK_CONTROL);
    const bool alt = held(VK_MENU);
    const HWND window = GetForegroundWindow();
    const auto once = [repeat](auto action) {
        if (!repeat)
            onGui(std::move(action));
        return true;
    };

    if (code >= '0' && code <= '9' && !ctrl) {
        const int number = code == '0' ? 10 : static_cast<int>(code - '0');
        if (const HWND carried = dragged())
            return once([carried, number] { wm::carry(carried, number); });
        if (shift || alt)
            return once([window, number] { wm::moveToWorkspace(window, number); });
        return once([number] { wm::switchTo(number); });
    }

    int dx = code == VK_LEFT ? -1 : code == VK_RIGHT ? 1 : 0;
    int dy = code == VK_UP ? -1 : code == VK_DOWN ? 1 : 0;
    if (ctrl && !shift && !alt && dx)
        return once([dx] { wm::switchBy(dx); });
    const bool tiled = wm::tiling::enabled();
    if (!ctrl && !alt && (dx || dy)) {
        if (shift && tiled)
            return once([window, dx, dy] { wm::tiling::swap(window, dx, dy); });
        if (shift)
            return once([window, dx, dy] { wm::snap(window, dx, dy); });
        return once([dx, dy] { wm::focusDirection(dx, dy); });
    }
    // Caelestia's layout binds, while windows are tiled.
    if (tiled && !ctrl) {
        if (code == VK_SPACE && alt && !shift) // plain Win+Space stays the input language
            return once([window] { wm::tiling::toggleFloating(window); });
        if (code == 'J' && !alt && !shift)
            return once([window] { wm::tiling::toggleSplit(window); });
        if ((code == VK_OEM_PLUS || code == VK_OEM_MINUS) && !alt) {
            // Win+= and Win+- for the width, with Shift for the height.
            const int step = code == VK_OEM_PLUS ? 1 : -1;
            onGui([window, step, shift] { wm::tiling::resize(window, shift ? 0 : step, shift ? step : 0); });
            return true;
        }
    }
    if (!ctrl && !shift && !alt && (code == VK_PRIOR || code == VK_NEXT))
        return once([code] { wm::switchBy(code == VK_PRIOR ? -1 : 1); });

    if (code == 'S' && !shift && !ctrl) { // Win+Shift+S stays the screenshot tool
        if (alt)
            return once([window] { wm::toggleInSpecial(window); });
        return once([] { wm::toggleSpecial(); });
    }
    if (ctrl || shift || alt)
        return false;
    switch (code) {
    case 'Q':
        return once([window] { wm::close(window); });
    case 'F':
        return once([window] { wm::toggleMaximize(window); });
    case 'T':
        return once([] { ShellExecuteW(nullptr, nullptr, L"wt.exe", nullptr, nullptr, SW_SHOWNORMAL); });
    case 'W':
        return once([] { openDefaultBrowser(); });
    case 'D': // show desktop and minimise all have nothing to do
    case 'M':
        return minimizingBlocked();
    default:
        return false;
    }
}

LRESULT CALLBACK keyboardHook(int code, WPARAM message, LPARAM parameter) {
    const auto* event = reinterpret_cast<const KBDLLHOOKSTRUCT*>(parameter);
    if (code != HC_ACTION || event->dwExtraInfo == wm::kOwnInput)
        return CallNextHookEx(nullptr, code, message, parameter);

    const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const DWORD vk = event->vkCode;

    if (vk == VK_VOLUME_UP || vk == VK_VOLUME_DOWN || vk == VK_VOLUME_MUTE) {
        if (down && !exclusiveFullscreen()) {
            swallowed[vk] = true;
            onGui([vk] {
                if (vk == VK_VOLUME_MUTE)
                    toggleMute();
                else
                    changeVolume(vk == VK_VOLUME_UP ? 1 : -1);
            });
            return 1;
        }
        if (!down && swallowed[vk]) {
            swallowed[vk] = false;
            return 1;
        }
        return CallNextHookEx(nullptr, code, message, parameter);
    }

    // Ctrl+Esc opens Start (Ctrl+Shift+Esc stays the task manager).
    if (vk == VK_ESCAPE && standingIn && held(VK_CONTROL) && !held(VK_SHIFT) && !held(VK_MENU) && !winHeld()) {
        if (down && !swallowed[vk]) {
            swallowed[vk] = true;
            drawer("launcher");
        }
        if (!down)
            swallowed[vk] = false;
        return 1;
    }

    if (vk == VK_LWIN || vk == VK_RWIN) {
        if (down) {
            if (!winDown || !held(static_cast<int>(vk))) { // not auto-repeat
                winDown = true;
                combined = held(VK_CONTROL) || held(VK_SHIFT) || held(VK_MENU);
                consumed = false;
            }
        } else {
            const bool tap = winDown && !combined && tapOpensLauncher;
            const bool hide = winDown && (tap || consumed);
            winDown = false;
            if (hide) {
                // Replaced, not passed on: the mask key has to arrive before the
                // release does, or Windows opens Start.
                INPUT inputs[] = { key(wm::kMaskKey, false), key(wm::kMaskKey, true),
                    key(static_cast<WORD>(vk), true, KEYEVENTF_EXTENDEDKEY) };
                SendInput(3, inputs, sizeof(INPUT));
                if (tap)
                    onGui([] { onTap(); });
                return 1;
            }
        }
    } else if (down && winHeld()) {
        combined = true;
        const bool repeat = vk < 256 && swallowed[vk];
        if (runWithoutExplorer(vk) || (standingIn && explorerPanel(vk, repeat)) || (bindsOn && bind(vk, repeat))) {
            consumed = true;
            if (vk < 256)
                swallowed[vk] = true;
            return 1;
        }
    } else if (!down && vk < 256 && swallowed[vk]) {
        swallowed[vk] = false;
        return 1;
    } else if (down && vk < 256) {
        swallowed[vk] = false; // a release that never came
    }
    return CallNextHookEx(nullptr, code, message, parameter);
}

// A window Win+drag can take hold of.
HWND draggable(POINT point) {
    const HWND window = GetAncestor(WindowFromPoint(point), GA_ROOT);
    if (!window || window == GetShellWindow()
        || (GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)))
        return nullptr;
    wchar_t name[64]{};
    GetClassNameW(window, name, 63);
    if (wcscmp(name, L"WorkerW") == 0 || wcscmp(name, L"Progman") == 0 || wcscmp(name, L"Shell_TrayWnd") == 0)
        return nullptr;
    return window;
}

bool beginDrag(HWND window, POINT point, bool resize) {
    if (resize && !(GetWindowLongPtrW(window, GWL_STYLE) & WS_THICKFRAME))
        return false;
    drag = Drag{};
    drag.window = window;
    drag.resize = resize;
    drag.tiled = resize && wm::tiling::tiled(window);
    drag.from = point;
    if (!GetWindowRect(window, &drag.rect))
        return false;
    if (IsZoomed(window)) {
        // As Hyprland floats a tiled window when dragged: restore it under the
        // pointer, then move that.
        WINDOWPLACEMENT placement{};
        placement.length = sizeof(placement);
        GetWindowPlacement(window, &placement);
        const int width = placement.rcNormalPosition.right - placement.rcNormalPosition.left;
        const int height = placement.rcNormalPosition.bottom - placement.rcNormalPosition.top;
        const double across = static_cast<double>(point.x - drag.rect.left) / (drag.rect.right - drag.rect.left);
        const int left = point.x - static_cast<int>(width * across);
        drag.rect = { left, drag.rect.top + 8, left + width, drag.rect.top + 8 + height };
        ShowWindowAsync(window, SW_SHOWNOACTIVATE);
        SetWindowPos(window, nullptr, drag.rect.left, drag.rect.top, width, height,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
    // Resizing moves the corner nearest to the pointer.
    drag.left = point.x < (drag.rect.left + drag.rect.right) / 2;
    drag.top = point.y < (drag.rect.top + drag.rect.bottom) / 2;
    onGui([window, resize] {
        wm::tiling::dragStarted(window, resize ? wm::tiling::Grip::Resize : wm::tiling::Grip::Move);
        wm::activate(window);
    });
    return true;
}

// `last` sets the final place, whatever is still being drawn.
void moveDrag(POINT point, bool last = false) {
    if (drag.tiled)
        return;
    const DWORD now = GetTickCount();
    if (!last && now - drag.lastMove < 8)
        return;
    // A program slow to redraw at a new size would only queue them up.
    if (!last && drag.resize && drag.sent.cx && now - drag.lastMove < 100) {
        RECT has{};
        if (GetWindowRect(drag.window, &has)
            && (has.right - has.left != drag.sent.cx || has.bottom - has.top != drag.sent.cy))
            return;
    }
    drag.lastMove = now;
    const int dx = point.x - drag.from.x;
    const int dy = point.y - drag.from.y;
    RECT rect = drag.rect;
    if (!drag.resize) {
        OffsetRect(&rect, dx, dy);
    } else {
        constexpr LONG smallest = 200;
        if (drag.left)
            rect.left = std::min(rect.left + dx, rect.right - smallest);
        else
            rect.right = std::max(rect.right + dx, rect.left + smallest);
        if (drag.top)
            rect.top = std::min(rect.top + dy, rect.bottom - smallest);
        else
            rect.bottom = std::max(rect.bottom + dy, rect.top + smallest);
    }
    drag.sent = { rect.right - rect.left, rect.bottom - rect.top };
    SetWindowPos(drag.window, nullptr, rect.left, rect.top, drag.sent.cx, drag.sent.cy,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | (drag.resize ? 0 : SWP_NOSIZE));
}

LRESULT CALLBACK mouseHook(int code, WPARAM message, LPARAM parameter) {
    const auto* event = reinterpret_cast<const MSLLHOOKSTRUCT*>(parameter);
    if (code != HC_ACTION)
        return CallNextHookEx(nullptr, code, message, parameter);
    const POINT point = event->pt;

    // A right click on the desktop, for the shell's menu (desktop.cpp). With
    // Win held it resizes windows instead.
    if (!winHeld() && desktopMouse(message, *event))
        return 1;

    switch (message) {
    case WM_MOUSEMOVE:
        if (drag.window)
            moveDrag(point); // passed on, so the pointer keeps moving
        break;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN: {
        const bool right = message == WM_RBUTTONDOWN;
        if (bindsOn && winHeld()) {
            if (const HWND window = draggable(point); window && beginDrag(window, point, right)) {
                combined = consumed = true;
                swallowButtonUp = right ? WM_RBUTTONUP : WM_LBUTTONUP;
                return 1;
            }
        }
        if (!right && isMinimizeButton(point.x, point.y)) {
            swallowButtonUp = WM_LBUTTONUP;
            return 1;
        }
        break;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        if (swallowButtonUp == message) {
            swallowButtonUp = 0;
            if (const HWND window = drag.window) {
                moveDrag(point, true);
                drag.window = nullptr;
                onGui([window, point] { wm::tiling::dragEnded(window, point); });
            }
            return 1;
        }
        break;
    case WM_MOUSEWHEEL:
        if (bindsOn && winHeld()) {
            combined = consumed = true;
            const int step = static_cast<short>(HIWORD(event->mouseData)) > 0 ? -1 : 1;
            onGui([step] { wm::switchBy(step); });
            return 1;
        }
        break;
    default:
        break;
    }
    return CallNextHookEx(nullptr, code, message, parameter);
}

} // namespace

void installInputHooks(std::function<void()> tapped, InputOptions options) {
    tapOpensLauncher = options.tapOpensLauncher;
    bindsOn = options.binds;
    standingIn = options.replacesExplorer;
    if (hookThread.joinable())
        return;
    openDrawer = std::move(options.openDrawer);
    onTap = std::move(tapped);
    // A thread of its own: Windows drops a hook whose thread is slow to answer,
    // and the GUI thread can be busy.
    const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    hookThread = std::thread([ready] {
        hookThreadId = GetCurrentThreadId();
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        MSG msg{};
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
        const HHOOK keys = SetWindowsHookExW(WH_KEYBOARD_LL, &keyboardHook, GetModuleHandleW(nullptr), 0);
        const HHOOK mouse = SetWindowsHookExW(WH_MOUSE_LL, &mouseHook, GetModuleHandleW(nullptr), 0);
        SetEvent(ready);
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            DispatchMessageW(&msg);
        if (keys)
            UnhookWindowsHookEx(keys);
        if (mouse)
            UnhookWindowsHookEx(mouse);
    });
    WaitForSingleObject(ready, 2000);
    CloseHandle(ready);
}

void removeInputHooks() {
    if (!hookThread.joinable())
        return;
    PostThreadMessageW(hookThreadId, WM_QUIT, 0, 0);
    hookThread.join();
    winDown = false;
    drag.window = nullptr;
}

} // namespace app
