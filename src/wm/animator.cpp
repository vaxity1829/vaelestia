#include "animator.hpp"

#include <qeasingcurve.h>
#include <qpoint.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dwmapi.h>

namespace wm::animator {

namespace {

// The curves of Caelestia's Hyprland (hypr/hyprland/animations.lua), quicker
// than its own 600 ms for a move and 500 for a new window. In milliseconds.
constexpr double kMoveTime = 320; // on the "standard" curve
constexpr double kOpenTime = 280; // on "emphasizedDecel", as is the next
constexpr double kStowTime = 300;
constexpr double kOpenFrom = 0.8; // of its tile: what a new window grows from
constexpr double kLate = 150;     // ms to wait at the end for a slow window
constexpr std::chrono::milliseconds kMostAtOnce{ 20 }; // see tick
constexpr wchar_t kClass[] = L"VaelestiaTiles";
using Clock = std::chrono::steady_clock;

struct Motion {
    RECT from{};
    RECT to{};
    RECT base{}; // the movement alone, without opening or stowing
    RECT now{};  // as it is drawn
    RECT dock{};
    double alpha = 1;
    double stowFrom = 0;
    double stowTo = 0;
    double stow = 0; // how far into the bar: 0 on screen, 1 gone
    bool opening = false;
    // When the movement, the opening and the stowing each began.
    Clock::time_point moved;
    Clock::time_point opened;
    Clock::time_point stowed;
};

struct Picture {
    HWND window = nullptr;
    HTHUMBNAIL handle = nullptr;
    RECT borders{};       // what the thumbnail takes in around the visible frame
    bool cropped = false; // whether it takes anything in
    SIZE size{};          // the window's own rectangle, as last seen on screen
};

struct Sheet {
    RECT screen{};
    HWND window = nullptr;
    std::vector<Picture> pictures;
};

struct Request {
    std::vector<Step> steps;
    std::vector<Stow> stows;
    HWND held = nullptr;
    bool end = false;
    bool quit = false;
};

// Between the two threads.
std::mutex lock;
Request pending;
bool asked = false;
HANDLE wake = nullptr;
HANDLE answered = nullptr;
std::thread worker;
std::atomic<bool> busy = false;

// The animator thread's alone.
std::unordered_map<HWND, Motion> motions;
std::unordered_map<HWND, RECT> edges; // borders of windows that may be minimised
std::vector<Sheet> sheets;
std::vector<HWND> spare; // sheet windows waiting to be used again

const QEasingCurve& curve(bool decelerating) {
    const auto bezier = [](double x1, double y1, double x2, double y2) {
        QEasingCurve made(QEasingCurve::BezierSpline);
        made.addCubicBezierSegment(QPointF(x1, y1), QPointF(x2, y2), QPointF(1.0, 1.0));
        return made;
    };
    static const QEasingCurve standard = bezier(0.2, 0.0, 0.0, 1.0);
    static const QEasingCurve decel = bezier(0.05, 0.7, 0.1, 1.0);
    return decelerating ? decel : standard;
}

RECT frameOf(HWND window) {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))))
        GetWindowRect(window, &rect);
    return rect;
}

RECT shrunk(const RECT& rect, double to) {
    const LONG dx = std::lround((rect.right - rect.left) * (1.0 - to) / 2);
    const LONG dy = std::lround((rect.bottom - rect.top) * (1.0 - to) / 2);
    return { rect.left + dx, rect.top + dy, rect.right - dx, rect.bottom - dy };
}

bool nearly(const RECT& a, const RECT& b) {
    return std::abs(a.left - b.left) <= 2 && std::abs(a.top - b.top) <= 2 && std::abs(a.right - b.right) <= 2
        && std::abs(a.bottom - b.bottom) <= 2;
}

// The lowest of the shell's panels: the sheets go right under it.
HWND lowestPanel() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND window, LPARAM parameter) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            if (process != GetCurrentProcessId() || !IsWindowVisible(window)
                || !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST))
                return TRUE;
            wchar_t name[32]{};
            GetClassNameW(window, name, 31);
            if (wcscmp(name, kClass) != 0 && wcscmp(name, L"VaelestiaTransition") != 0)
                *reinterpret_cast<HWND*>(parameter) = window; // front first, so the last wins
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

bool pictured(HWND window) {
    if (!IsWindowVisible(window) || IsIconic(window))
        return false;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
        return false;
    wchar_t name[32]{};
    GetClassNameW(window, name, 31);
    if (wcscmp(name, kClass) == 0 || wcscmp(name, L"VaelestiaTransition") == 0)
        return false;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & WS_EX_TRANSPARENT) && (style & WS_EX_LAYERED)) {
        // Click-through sheets: the shell's widgets and their moving parts, but
        // no other program's overlay, which may well picture as solid black.
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        if (process != GetCurrentProcessId() && wcscmp(name, L"VaelestiaVisualiser") != 0)
            return false;
    }
    RECT rect{};
    return GetWindowRect(window, &rect) && !IsRectEmpty(&rect);
}

// What is behind the shell's panels, front first.
std::vector<HWND> scene(HWND under, HWND held) {
    std::vector<HWND> all;
    EnumWindows(
        [](HWND window, LPARAM list) -> BOOL {
            reinterpret_cast<std::vector<HWND>*>(list)->push_back(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&all));
    std::vector<HWND> found;
    bool below = !under;
    for (const HWND window : all) {
        if (window == under)
            below = true;
        else if (below && window != held && pictured(window))
            found.push_back(window);
    }
    return found;
}

HWND sheetWindow() {
    if (!spare.empty()) {
        const HWND window = spare.back();
        spare.pop_back();
        return window;
    }
    static const bool registered = [] {
        WNDCLASSW description{};
        description.lpfnWndProc = DefWindowProcW;
        description.hInstance = GetModuleHandleW(nullptr);
        description.lpszClassName = kClass;
        return RegisterClassW(&description) != 0;
    }();
    if (!registered)
        return nullptr;
    // No surface of its own: only the thumbnails show, and it costs no memory.
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP
            | WS_EX_LAYERED | WS_EX_TRANSPARENT,
        kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (window) {
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        const BOOL off = TRUE;
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
    }
    return window;
}

// Puts a picture where its window is, or where its movement has got to.
void show(const Sheet& sheet, Picture& picture) {
    DWM_THUMBNAIL_PROPERTIES properties{};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
    properties.fVisible = TRUE;
    properties.opacity = 255;
    RECT at{};
    if (const auto motion = motions.find(picture.window); motion != motions.end()) {
        at = motion->second.now;
        properties.opacity = static_cast<BYTE>(std::clamp(motion->second.alpha, 0.0, 1.0) * 255);
    } else {
        at = frameOf(picture.window);
    }
    OffsetRect(&at, -sheet.screen.left, -sheet.screen.top);
    properties.rcDestination = at;
    // The window may be changing size beneath: the part to show goes with it.
    if (picture.cropped) {
        RECT outer{};
        if (!IsIconic(picture.window) && GetWindowRect(picture.window, &outer))
            picture.size = { outer.right - outer.left, outer.bottom - outer.top };
        properties.dwFlags |= DWM_TNP_RECTSOURCE;
        properties.rcSource = { picture.borders.left, picture.borders.top, picture.size.cx - picture.borders.right,
            picture.size.cy - picture.borders.bottom };
    }
    DwmUpdateThumbnailProperties(picture.handle, &properties);
}

void add(Sheet& sheet, HWND window) {
    Picture picture;
    picture.window = window;
    if (FAILED(DwmRegisterThumbnail(sheet.window, window, &picture.handle)))
        return;
    // A thumbnail can take in the invisible resize borders around a window.
    SIZE size{};
    if (FAILED(DwmQueryThumbnailSourceSize(picture.handle, &size)))
        size = {};
    RECT outer{};
    if (IsIconic(window)) {
        // Nothing to measure: what was noted before it went.
        if (const auto known = edges.find(window); known != edges.end() && size.cx > 0) {
            picture.cropped = true;
            picture.borders = known->second;
            picture.size = size;
        }
    } else if (GetWindowRect(window, &outer) && std::abs(size.cx - (outer.right - outer.left)) <= 1
        && std::abs(size.cy - (outer.bottom - outer.top)) <= 1) {
        const RECT frame = frameOf(window);
        picture.cropped = true;
        picture.borders = { std::max<LONG>(frame.left - outer.left, 0), std::max<LONG>(frame.top - outer.top, 0),
            std::max<LONG>(outer.right - frame.right, 0), std::max<LONG>(outer.bottom - frame.bottom, 0) };
        picture.size = { outer.right - outer.left, outer.bottom - outer.top };
    }
    show(sheet, picture);
    sheet.pictures.push_back(picture);
}

bool pictures(const Sheet& sheet, HWND window) {
    return std::any_of(sheet.pictures.cbegin(), sheet.pictures.cend(),
        [window](const Picture& picture) { return picture.window == window; });
}

void drop(std::vector<Sheet>& gone) {
    for (Sheet& sheet : gone) {
        ShowWindow(sheet.window, SW_HIDE);
        for (const Picture& picture : sheet.pictures)
            DwmUnregisterThumbnail(picture.handle);
        spare.push_back(sheet.window);
    }
    gone.clear();
}

// Brings the sheets up to date: one is made for each screen something moves on,
// and those already up only take what is new, so that a change in the middle of
// a movement costs next to nothing.
void update(HWND held) {
    std::vector<RECT> screens;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR, HDC, LPRECT rect, LPARAM list) -> BOOL {
            reinterpret_cast<std::vector<RECT>*>(list)->push_back(*rect);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&screens));
    const HWND under = lowestPanel();
    std::vector<HWND> windows;
    bool made = false;

    for (const RECT& screen : screens) {
        const auto up = std::find_if(sheets.begin(), sheets.end(),
            [&](const Sheet& sheet) { return EqualRect(&sheet.screen, &screen); });
        if (up != sheets.end()) {
            std::erase_if(up->pictures, [held](const Picture& picture) {
                if (picture.window != held && IsWindow(picture.window))
                    return false;
                DwmUnregisterThumbnail(picture.handle);
                return true;
            });
            // The latest goes in front, as a window just opened is.
            for (const auto& [window, motion] : motions) {
                if (!pictures(*up, window))
                    add(*up, window);
            }
            continue;
        }
        const bool wanted = std::any_of(motions.cbegin(), motions.cend(), [&](const auto& entry) {
            const Motion& motion = entry.second;
            RECT seen{};
            return IntersectRect(&seen, &motion.from, &screen) || IntersectRect(&seen, &motion.to, &screen);
        });
        if (!wanted)
            continue;
        Sheet sheet;
        sheet.screen = screen;
        sheet.window = sheetWindow();
        if (!sheet.window)
            continue;
        if (windows.empty())
            windows = scene(under, held);
        for (auto it = windows.crbegin(); it != windows.crend(); ++it) { // back to front
            RECT seen{};
            const RECT frame = frameOf(*it);
            if (motions.contains(*it) || IntersectRect(&seen, &frame, &screen))
                add(sheet, *it);
        }
        // The scene leaves out the minimised and the still cloaked.
        for (const auto& [window, motion] : motions) {
            if (window != held && !pictures(sheet, window))
                add(sheet, window);
        }
        const HWND after = under ? under : held ? held : HWND_TOPMOST;
        SetWindowPos(sheet.window, after, screen.left, screen.top, screen.right - screen.left,
            screen.bottom - screen.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        sheets.push_back(std::move(sheet));
        made = true;
    }
    if (made)
        DwmFlush();
}

// The animations' own clock, which goes no faster than the frames are shown:
// the compositor can stand still for a moment while a program opens, and after
// it everything carries on from where it was instead of jumping ahead.
Clock::time_point tick() {
    static Clock::time_point time{};
    static Clock::time_point last = Clock::now();
    const auto real = Clock::now();
    time += std::min<Clock::duration>(real - last, kMostAtOnce);
    last = real;
    return time;
}

double share(Clock::time_point now, Clock::time_point began, double length) {
    return std::clamp(std::chrono::duration<double, std::milli>(now - began).count() / length, 0.0, 1.0);
}

double eased(bool decelerating, double time) {
    return time >= 1.0 ? 1.0 : curve(decelerating).valueForProgress(time);
}

RECT between(const RECT& from, const RECT& to, double progress) {
    const auto one = [progress](LONG a, LONG b) { return a + std::lround((b - a) * progress); };
    return { one(from.left, to.left), one(from.top, to.top), one(from.right, to.right), one(from.bottom, to.bottom) };
}

// Moves everything to where it should be by now; true once all have arrived.
bool advance(Clock::time_point now) {
    bool done = true;
    for (auto it = motions.begin(); it != motions.end();) {
        Motion& motion = it->second;
        if (!IsWindow(it->first)) {
            it = motions.erase(it);
            continue;
        }
        const double move = share(now, motion.moved, kMoveTime);
        const double open = motion.opening ? share(now, motion.opened, kOpenTime) : 1.0;
        const double stow = share(now, motion.stowed, kStowTime);
        motion.base = between(motion.from, motion.to, eased(false, move));
        const double opened = eased(true, open);
        motion.stow = motion.stowFrom + (motion.stowTo - motion.stowFrom) * eased(true, stow);
        const RECT grown = opened < 1.0 ? shrunk(motion.base, kOpenFrom + (1.0 - kOpenFrom) * opened) : motion.base;
        motion.now = motion.stow > 0.0 ? between(grown, motion.dock, motion.stow) : grown;
        motion.alpha = opened * (1.0 - motion.stow * motion.stow);
        const double since = std::chrono::duration<double, std::milli>(now - motion.moved).count();
        if (move < 1.0 || open < 1.0 || stow < 1.0
            || (motion.stowTo == 0.0 && since < kMoveTime + kLate && !nearly(frameOf(it->first), motion.to)))
            done = false;
        ++it;
    }
    return done;
}

void begin(const Request& request) {
    const auto now = tick();
    advance(now); // so that a new target is set out for from where each has got to
    for (const Stow& stow : request.stows) {
        const auto [entry, fresh] = motions.try_emplace(stow.window);
        Motion& motion = entry->second;
        if (fresh) {
            motion.from = motion.to = motion.base = stow.frame;
            motion.stow = stow.away ? 0.0 : 1.0;
        }
        motion.dock = stow.dock;
        motion.stowFrom = motion.stow; // from wherever it has got to
        motion.stowTo = stow.away ? 1.0 : 0.0;
        motion.stowed = now;
        edges[stow.window] = stow.borders;
    }
    for (const Step& step : request.steps) {
        const auto [entry, fresh] = motions.try_emplace(step.window);
        Motion& motion = entry->second;
        if (step.opening) {
            motion.from = step.to;
            motion.opening = true;
            motion.opened = now;
        } else {
            motion.from = fresh ? step.from : motion.base;
        }
        motion.base = motion.from;
        motion.to = step.to;
        motion.moved = now;
    }
    if (request.held)
        motions.erase(request.held);
    advance(now);
    update(request.held);
}

void pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&message);
}

void run() {
    // Programs just opening keep the processor busy: the frames still come first.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    for (;;) {
        if (sheets.empty())
            MsgWaitForMultipleObjects(1, &wake, FALSE, INFINITE, QS_ALLINPUT);
        pump();

        Request request;
        bool got = false;
        {
            const std::lock_guard guard(lock);
            if (asked) {
                request = std::exchange(pending, {});
                asked = false;
                got = true;
            }
        }
        if (got) {
            if (request.end || request.quit) {
                drop(sheets);
                motions.clear();
                edges.clear();
            } else {
                begin(request);
            }
            busy = !sheets.empty();
            SetEvent(answered);
            if (request.quit)
                break;
        }
        if (sheets.empty()) {
            motions.clear();
            continue;
        }

        const bool done = advance(tick());
        for (Sheet& sheet : sheets) {
            for (Picture& picture : sheet.pictures) {
                if (motions.contains(picture.window))
                    show(sheet, picture);
            }
        }
        if (done) {
            DwmFlush(); // two frames for the windows underneath to be drawn
            DwmFlush();
            drop(sheets);
            motions.clear();
            edges.clear();
            busy = false;
        } else if (FAILED(DwmFlush())) {
            Sleep(7);
        }
    }
    for (const HWND window : spare)
        DestroyWindow(window);
    spare.clear();
}

// Hands a request over and waits for it to be done, answering what Windows sends
// this thread meanwhile, which placing a window under one of ours can need.
void send(Request request) {
    {
        const std::lock_guard guard(lock);
        pending = std::move(request);
        asked = true;
    }
    ResetEvent(answered);
    SetEvent(wake);
    const ULONGLONG until = GetTickCount64() + 1000; // never hang the shell
    while (GetTickCount64() < until) {
        if (MsgWaitForMultipleObjects(1, &answered, FALSE, 100, QS_SENDMESSAGE) == WAIT_OBJECT_0)
            return;
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
}

} // namespace

void play(const QList<Step>& steps, const QList<Stow>& stows, HWND held) {
    if (steps.isEmpty() && stows.isEmpty())
        return;
    if (!worker.joinable()) {
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        answered = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        worker = std::thread(run);
    }
    Request request;
    request.steps.assign(steps.cbegin(), steps.cend());
    request.stows.assign(stows.cbegin(), stows.cend());
    request.held = held;
    send(std::move(request));
}

bool moving() {
    return busy;
}

void finish() {
    if (!worker.joinable() || !busy)
        return;
    Request request;
    request.end = true;
    send(std::move(request));
}

void stop() {
    if (!worker.joinable())
        return;
    Request request;
    request.quit = true;
    send(std::move(request));
    worker.join();
    CloseHandle(wake);
    CloseHandle(answered);
    wake = answered = nullptr;
    busy = false;
}

} // namespace wm::animator
