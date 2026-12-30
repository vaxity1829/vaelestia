// The right click on the desktop.
//
// The mouse hook holds back a right click that lands on the desktop and, where
// there are icons, asks Windows' accessibility interface what is under the
// pointer (nothing is read from or written into Explorer's memory). An icon gets
// its click after all, played again; anything else opens the shell's menu. The
// question goes to a thread of its own: Windows drops a hook that is slow.
#include "desktop.hpp"

#include <qcoreapplication.h>
#include <qguiapplication.h>
#include <qscreen.h>
#include <qtimer.h>

#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <uiautomation.h>

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "wm/wm.hpp"

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

enum class State {
    Idle,
    Asking,    // held back, waiting to hear what is under the pointer
    Ours,      // nothing there: the menu opens on release
    Replaying, // an icon: its click is being played again
};

std::atomic<bool> enabled = true;

std::mutex mutex;
std::condition_variable wake;
std::thread asker;
bool stopping = false;
State state = State::Idle;
POINT pressed{};
DWORD pressedAt = 0;
bool released = false; // the button came up while still asking or replaying
unsigned question = 0; // which press is being asked about
unsigned answered = 0;

bool secondarySwapped() {
    return GetSystemMetrics(SM_SWAPBUTTON) != 0;
}

// The hook and SendInput both deal in physical buttons.
void sendSecondary(bool down, bool up) {
    const DWORD press = secondarySwapped() ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN;
    const DWORD release = secondarySwapped() ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP;
    INPUT inputs[2]{};
    UINT count = 0;
    for (const DWORD flags : { down ? press : 0u, up ? release : 0u }) {
        if (!flags)
            continue;
        inputs[count].type = INPUT_MOUSE;
        inputs[count].mi.dwFlags = flags;
        inputs[count].mi.dwExtraInfo = wm::kOwnInput;
        ++count;
    }
    SendInput(count, inputs, sizeof(INPUT));
}

void click(POINT at, bool down, bool up) {
    POINT now{};
    GetCursorPos(&now);
    const bool moved = now.x != at.x || now.y != at.y;
    if (moved)
        SetCursorPos(at.x, at.y);
    sendSecondary(down, up);
    // A press still held goes on from where the pointer had got to.
    if (moved && !up)
        SetCursorPos(now.x, now.y);
}

bool isClass(HWND window, const wchar_t* name) {
    wchar_t found[64]{};
    return window && GetClassNameW(window, found, 63) && wcscmp(found, name) == 0;
}

enum class Surface {
    NotDesktop,
    Bare,  // desktop with no icons to ask about
    Icons, // over the desktop's icon view
};

Surface surfaceAt(POINT point) {
    const HWND under = WindowFromPoint(point);
    if (!under || under == GetDesktopWindow())
        return Surface::Bare;
    const HWND root = GetAncestor(under, GA_ROOT);
    DWORD process = 0;
    GetWindowThreadProcessId(root, &process);
    // The shell's own wallpaper lies over the desktop, icons and all.
    if (process == GetCurrentProcessId()) {
        wchar_t title[32]{};
        InternalGetWindowText(root, title, 31);
        return wcscmp(title, L"caelestia-background") == 0 ? Surface::Bare : Surface::NotDesktop;
    }
    if (!isClass(root, L"Progman") && !isClass(root, L"WorkerW"))
        return Surface::NotDesktop;
    if (isClass(under, L"SysListView32") && isClass(GetParent(under), L"SHELLDLL_DefView"))
        return Surface::Icons;
    return Surface::Bare;
}

// Whether there is an icon (or its name) at the point. In doubt, yes: the click
// then goes to Windows as it always did.
bool iconAt(IUIAutomation* automation, POINT point) {
    if (!automation)
        return true;
    IUIAutomationElement* element = nullptr;
    if (FAILED(automation->ElementFromPoint(point, &element)) || !element)
        return true;
    CONTROLTYPEID type = 0;
    element->get_CurrentControlType(&type);
    element->Release();
    return type != UIA_ListControlTypeId && type != UIA_PaneControlTypeId && type != UIA_WindowControlTypeId;
}

void showMenu(POINT point) {
    QMetaObject::invokeMethod(
        qApp, [point] { Desktop::instance()->request(point); }, Qt::QueuedConnection);
}

// The thread that asks, and plays clicks on icons again.
void ask() {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    IUIAutomation* automation = nullptr;
    if (com)
        CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation),
            reinterpret_cast<void**>(&automation));

    std::unique_lock lock(mutex);
    for (;;) {
        wake.wait(lock, [] { return stopping || (state == State::Asking && answered != question); });
        if (stopping)
            break;
        const unsigned asked = question;
        const POINT point = pressed;
        answered = asked;
        lock.unlock();
        const bool icon = iconAt(automation, point);
        lock.lock();
        if (state != State::Asking || question != asked)
            continue; // given up on
        if (!icon) {
            if (released) {
                state = State::Idle;
                showMenu(point);
            } else {
                state = State::Ours;
            }
            continue;
        }
        const bool whole = released;
        released = false;
        state = State::Replaying;
        lock.unlock();
        click(point, true, whole);
        lock.lock();
        const bool finish = !whole && released; // let go while it was being played
        state = State::Idle;
        lock.unlock();
        if (finish)
            sendSecondary(false, true);
        lock.lock();
    }
    lock.unlock();

    if (automation)
        automation->Release();
    if (com)
        CoUninitialize();
}

} // namespace

bool desktopMouse(WPARAM message, const MSLLHOOKSTRUCT& event) {
    if (event.dwExtraInfo == wm::kOwnInput)
        return false;
    const bool swapped = secondarySwapped();
    const WPARAM down = swapped ? WM_LBUTTONDOWN : WM_RBUTTONDOWN;
    const WPARAM up = swapped ? WM_LBUTTONUP : WM_RBUTTONUP;

    if (message == down) {
        if (!enabled || GetAsyncKeyState(VK_SHIFT) < 0)
            return false;
        const Surface surface = surfaceAt(event.pt);
        std::scoped_lock lock(mutex);
        // No answer for this long, and Explorer is hanging: stop waiting. A new
        // press while one is held also means its release went astray (an
        // administrator's window or a secure prompt took it).
        if (state == State::Ours || (state == State::Asking && GetTickCount() - pressedAt > 1500))
            state = State::Idle;
        if (state != State::Idle || surface == Surface::NotDesktop)
            return false;
        pressed = event.pt;
        pressedAt = GetTickCount();
        released = false;
        if (surface == Surface::Bare) {
            state = State::Ours;
            return true;
        }
        state = State::Asking;
        ++question;
        if (!asker.joinable()) {
            stopping = false;
            asker = std::thread(&ask);
        }
        wake.notify_one();
        return true;
    }

    if (message == up) {
        std::scoped_lock lock(mutex);
        switch (state) {
        case State::Ours:
            state = State::Idle;
            showMenu(pressed);
            return true;
        case State::Asking:
        case State::Replaying:
            released = true;
            return true;
        case State::Idle:
            return false;
        }
    }
    return false;
}

void setDesktopMenu(bool on) {
    enabled = on;
}

void stopDesktopMenu() {
    {
        std::scoped_lock lock(mutex);
        stopping = true;
        state = State::Idle;
    }
    wake.notify_one();
    if (asker.joinable())
        asker.join();
}

// ── For QML ──────────────────────────────────────────────────────────────────

Desktop* Desktop::instance() {
    static Desktop desktop;
    return &desktop;
}

void Desktop::request(POINT point) {
    m_point = point;
    // A screen's corner is the same in both coordinates; its size is not.
    for (const QScreen* screen : QGuiApplication::screens()) {
        const QRect area = screen->geometry();
        const qreal ratio = screen->devicePixelRatio();
        const QRect physical(area.topLeft(), area.size() * ratio);
        if (!physical.contains(point.x, point.y))
            continue;
        emit menuRequested(area.x() + (point.x - area.x()) / ratio, area.y() + (point.y - area.y()) / ratio);
        return;
    }
}

void Desktop::showWindowsMenu() {
    const POINT point = m_point;
    // Once the shell's menu has gone from under the pointer.
    QTimer::singleShot(120, this, [point] {
        SetCursorPos(point.x, point.y);
        sendSecondary(true, true);
    });
}

void Desktop::open(const QString& target, const QString& arguments) {
    const QString folder = qEnvironmentVariable("USERPROFILE");
    ShellExecuteW(nullptr, nullptr, reinterpret_cast<const wchar_t*>(target.utf16()),
        arguments.isEmpty() ? nullptr : reinterpret_cast<const wchar_t*>(arguments.utf16()),
        reinterpret_cast<const wchar_t*>(folder.utf16()), SW_SHOWNORMAL);
}

bool Desktop::covered(int x, int y) const {
    struct Look {
        HMONITOR monitor;
        bool covered = false;
    } look{ MonitorFromPoint({ x + 1, y + 1 }, MONITOR_DEFAULTTONEAREST) };

    EnumWindows(
        [](HWND window, LPARAM parameter) -> BOOL {
            auto& found = *reinterpret_cast<Look*>(parameter);
            if (!IsWindowVisible(window) || IsIconic(window)
                || MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != found.monitor
                || (GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)))
                return TRUE;
            if (isClass(window, L"Progman") || isClass(window, L"WorkerW"))
                return TRUE;
            // Hidden on another workspace, or a suspended app's.
            BOOL cloaked = FALSE;
            if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
                return TRUE;
            bool covers = IsZoomed(window);
            if (!covers) {
                RECT rect{};
                MONITORINFO info{};
                info.cbSize = sizeof(info);
                covers = GetWindowRect(window, &rect) && GetMonitorInfoW(found.monitor, &info)
                    && rect.left <= info.rcMonitor.left && rect.top <= info.rcMonitor.top
                    && rect.right >= info.rcMonitor.right && rect.bottom >= info.rcMonitor.bottom;
            }
            found.covered = covers;
            return covers ? FALSE : TRUE;
        },
        reinterpret_cast<LPARAM>(&look));
    return look.covered;
}

bool Desktop::hasWindowsDesktop() const {
    return FindWindowW(L"Progman", nullptr) != nullptr;
}

} // namespace app
