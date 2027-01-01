#include "transition.hpp"

#include <qcoreapplication.h>
#include <qeasingcurve.h>
#include <qelapsedtimer.h>
#include <qpoint.h>
#include <qtimer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dwmapi.h>

// Each call into DWM can wait for the frame it is composing, so a slide that
// moves every window's thumbnail by itself stutters as windows add up. Instead
// the windows that leave share one see-through sheet and those that arrive
// another, and only the sheets move: two calls a frame, however many windows.
// The sheets belong to a thread of their own, as the shell's interface is busy
// redrawing for the new workspace just then.

namespace wm::transition {

namespace {

constexpr int kDuration = 500; // Caelestia's workspaces animation
constexpr int kSettle = 30;    // for windows just shown to draw themselves
constexpr int kMaxWait = 2000; // for busy programs to show or hide theirs
constexpr wchar_t kClass[] = L"VaelestiaTransition";
int cornerRadius = 8; // of the windows, as Windows draws them

struct Window {
    HWND window = nullptr;
    RECT frame{}; // on the sheet's screen
    int corner = 0;
};

// One overlay the size of a screen, and what is on it.
struct Sheet {
    RECT screen{};
    int from = 0; // offset at the start, in screen widths, or heights if vertical
    int to = 0;   // and at the end
    std::vector<Window> windows;
    HWND overlay = nullptr;
    std::vector<HTHUMBNAIL> thumbnails;
};

struct Slide {
    std::vector<Sheet> sheets; // bottom first; the thread's alone once it runs
    std::vector<HWND> backdrops;
    HWND under = nullptr; // the shell's lowest panel, which stays in front
    bool vertical = false;
    std::function<void()> finished;
    std::function<bool()> settled;
    std::thread thread;
    HANDLE shown = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hurry = CreateEventW(nullptr, TRUE, FALSE, nullptr);  // go to the end now
    HANDLE placed = CreateEventW(nullptr, TRUE, FALSE, nullptr); // the sheets are there
    HANDLE close = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    quint64 number = 0;
    QTimer* uncover = nullptr;

    ~Slide() {
        for (const HANDLE event : { shown, hurry, placed, close })
            CloseHandle(event);
    }
};

Slide* slide = nullptr;
QList<Slide*> lingering; // finished, still covering until their windows catch up

// Waits for the other thread while answering what Windows sends this one, which
// making or moving a window over ours can need.
void await(HANDLE what) {
    const ULONGLONG until = GetTickCount64() + 1500; // never hang the shell
    while (GetTickCount64() < until) {
        if (MsgWaitForMultipleObjects(1, &what, FALSE, 100, QS_SENDMESSAGE) == WAIT_OBJECT_0)
            return;
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
}

void pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&message);
}

// Waits on the sheets' thread, keeping its windows answering.
void rest(HANDLE until) {
    while (MsgWaitForMultipleObjects(1, &until, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        pump();
}

HWND createOverlay(const RECT& screen) {
    static const bool registered = [] {
        WNDCLASSW description{};
        description.lpfnWndProc = DefWindowProcW;
        description.hInstance = GetModuleHandleW(nullptr);
        description.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        description.lpszClassName = kClass;
        return RegisterClassW(&description) != 0;
    }();
    if (!registered)
        return nullptr;
    const HWND overlay = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOPMOST, kClass, L"", WS_POPUP,
        screen.left, screen.top, screen.right - screen.left, screen.bottom - screen.top, nullptr, nullptr,
        GetModuleHandleW(nullptr), nullptr);
    if (overlay)
        SetLayeredWindowAttributes(overlay, 0, 255, LWA_ALPHA);
    return overlay;
}

// The part of `source` (Progman, or one of the shell's windows lying on it) on a
// screen.
void addBackdrop(Sheet& sheet, HWND source) {
    HTHUMBNAIL handle = nullptr;
    RECT outer{};
    const RECT& screen = sheet.screen;
    RECT shared{};
    if (!GetWindowRect(source, &outer) || !IntersectRect(&shared, &outer, &screen)
        || FAILED(DwmRegisterThumbnail(sheet.overlay, source, &handle)))
        return;
    DWM_THUMBNAIL_PROPERTIES properties{};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_VISIBLE;
    properties.fVisible = TRUE;
    properties.rcDestination = { 0, 0, screen.right - screen.left, screen.bottom - screen.top };
    properties.rcSource = { screen.left - outer.left, screen.top - outer.top, screen.right - outer.left,
        screen.bottom - outer.top };
    DwmUpdateThumbnailProperties(handle, &properties);
    sheet.thumbnails.push_back(handle);
}

// Whether DWM's picture of a window takes in its invisible resize borders. Asked
// once for each: every question can wait for a frame. Only the thread building
// sheets comes here, and there is one of those at a time.
bool withBorders(HTHUMBNAIL handle, HWND window, const RECT& outer) {
    static std::unordered_map<HWND, bool> known;
    if (const auto found = known.find(window); found != known.end())
        return found->second;
    SIZE size{};
    if (FAILED(DwmQueryThumbnailSourceSize(handle, &size)) || size.cx <= 0)
        return false;
    const bool with = std::abs(size.cx - (outer.right - outer.left)) <= 1
        && std::abs(size.cy - (outer.bottom - outer.top)) <= 1;
    known.emplace(window, with);
    return with;
}

void addWindow(Sheet& sheet, const Window& window) {
    HTHUMBNAIL handle = nullptr;
    if (FAILED(DwmRegisterThumbnail(sheet.overlay, window.window, &handle)))
        return;
    const RECT& frame = window.frame;
    DWM_THUMBNAIL_PROPERTIES properties{};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
    properties.fVisible = TRUE;
    properties.rcDestination = { frame.left - sheet.screen.left, frame.top - sheet.screen.top,
        frame.right - sheet.screen.left, frame.bottom - sheet.screen.top };
    // A thumbnail can take in the invisible resize borders around a window.
    RECT outer{};
    if (GetWindowRect(window.window, &outer) && withBorders(handle, window.window, outer)) {
        const LONG left = std::max<LONG>(frame.left - outer.left, 0);
        const LONG top = std::max<LONG>(frame.top - outer.top, 0);
        properties.dwFlags |= DWM_TNP_RECTSOURCE;
        properties.rcSource = { left, top, left + frame.right - frame.left, top + frame.bottom - frame.top };
    }
    DwmUpdateThumbnailProperties(handle, &properties);
    sheet.thumbnails.push_back(handle);
}

// Cuts a moving sheet down to its windows, so that the rest is see-through.
void shape(const Sheet& sheet) {
    const HRGN all = CreateRectRgn(0, 0, 0, 0);
    for (const auto& window : sheet.windows) {
        const int left = window.frame.left - sheet.screen.left;
        const int top = window.frame.top - sheet.screen.top;
        const int right = window.frame.right - sheet.screen.left;
        const int bottom = window.frame.bottom - sheet.screen.top;
        const HRGN one = window.corner
            ? CreateRoundRectRgn(left, top, right + 1, bottom + 1, 2 * window.corner + 2, 2 * window.corner + 2)
            : CreateRectRgn(left, top, right, bottom);
        CombineRgn(all, all, one, RGN_OR);
        DeleteObject(one);
    }
    SetWindowRgn(sheet.overlay, all, FALSE); // the window owns it from here
}

POINT position(const Sheet& sheet, bool vertical, double progress) {
    const int length = vertical ? sheet.screen.bottom - sheet.screen.top : sheet.screen.right - sheet.screen.left;
    const LONG shift = std::lround((sheet.from + (sheet.to - sheet.from) * progress) * length);
    return { sheet.screen.left + (vertical ? 0 : shift), sheet.screen.top + (vertical ? shift : 0) };
}

void move(const Slide& current, double progress) {
    HDWP batch = BeginDeferWindowPos(static_cast<int>(current.sheets.size()));
    for (const auto& sheet : current.sheets) {
        if (!batch || sheet.from == sheet.to || !sheet.overlay)
            continue;
        const POINT at = position(sheet, current.vertical, progress);
        batch = DeferWindowPos(batch, sheet.overlay, nullptr, at.x, at.y, 0, 0,
            SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (batch)
        EndDeferWindowPos(batch);
}

// The sheets' thread: builds them, slides them, holds them until told to close.
void run(Slide* current) {
    for (auto& sheet : current->sheets) {
        sheet.overlay = createOverlay(sheet.screen);
        if (!sheet.overlay)
            continue;
        const bool still = sheet.from == sheet.to;
        if (still) {
            for (const HWND backdrop : current->backdrops)
                addBackdrop(sheet, backdrop);
        }
        for (const auto& window : sheet.windows)
            addWindow(sheet, window);
        if (!still)
            shape(sheet);
    }
    // Bottom first: each goes right under the panel, above the one before.
    for (const auto& sheet : current->sheets) {
        if (!sheet.overlay)
            continue;
        const POINT at = position(sheet, current->vertical, 0.0);
        SetWindowPos(sheet.overlay, current->under ? current->under : HWND_TOPMOST, at.x, at.y, 0, 0,
            SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        UpdateWindow(sheet.overlay);
    }
    pump();
    DwmFlush();
    SetEvent(current->shown);

    // Caelestia's "standard" curve.
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(0.2, 0.0), QPointF(0.0, 1.0), QPointF(1.0, 1.0));
    const auto began = std::chrono::steady_clock::now();
    while (WaitForSingleObject(current->hurry, 0) != WAIT_OBJECT_0) {
        const double elapsed
            = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        const double time = std::clamp((elapsed - kSettle) / double(kDuration), 0.0, 1.0);
        move(*current, curve.valueForProgress(time));
        pump();
        if (time >= 1.0)
            break;
        if (FAILED(DwmFlush())) // one step for each frame the screen shows
            Sleep(7);
    }
    move(*current, 1.0);
    SetEvent(current->placed);
    if (WaitForSingleObject(current->hurry, 0) != WAIT_OBJECT_0) {
        QMetaObject::invokeMethod(
            qApp,
            [number = current->number] {
                if (slide && slide->number == number)
                    finish();
            },
            Qt::QueuedConnection);
    }
    rest(current->close);
    for (auto& sheet : current->sheets) {
        for (const HTHUMBNAIL thumbnail : sheet.thumbnails)
            DwmUnregisterThumbnail(thumbnail);
        if (sheet.overlay)
            DestroyWindow(sheet.overlay);
    }
}

void destroy(Slide* done) {
    if (done->uncover) {
        done->uncover->stop();
        done->uncover->deleteLater();
    }
    SetEvent(done->close);
    if (done->thread.joinable()) {
        await(reinterpret_cast<HANDLE>(done->thread.native_handle()));
        done->thread.join();
    }
    delete done;
}

// The shell's windows: its wallpaper and its widgets, which the sheet that stays
// has to show again since it covers them, and the lowest of those it keeps on
// top, which the sheets go right under so that the bar stays in front.
void findOwn(Slide& current) {
    EnumWindows(
        [](HWND window, LPARAM parameter) -> BOOL {
            auto& current = *reinterpret_cast<Slide*>(parameter);
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            if (process != GetCurrentProcessId() || !IsWindowVisible(window))
                return TRUE;
            wchar_t name[32]{};
            GetClassNameW(window, name, 31);
            if (wcscmp(name, kClass) == 0)
                return TRUE;
            wchar_t text[64]{};
            GetWindowTextW(window, text, 63);
            if (wcscmp(text, L"caelestia-background") == 0)
                current.backdrops.push_back(window);
            else if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST)
                current.under = window; // front first, so the last wins
            else if (wcscmp(text, L"caelestia-widgets") == 0)
                current.backdrops.push_back(window); // in edit mode they are on top instead
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&current));
    // Found front first, drawn back first: the wallpaper, then the widgets on it.
    std::reverse(current.backdrops.begin(), current.backdrops.end());
}

// Takes the cover off once the windows underneath look as it does.
void uncoverWhenSettled(Slide* done) {
    lingering.append(done);
    done->uncover = new QTimer(qApp);
    done->uncover->setInterval(5);
    QElapsedTimer waited;
    waited.start();
    QObject::connect(done->uncover, &QTimer::timeout, qApp, [done, waited] {
        if (!done->settled() && waited.elapsed() < kMaxWait)
            return;
        // A window just hidden can stay for one more composed frame.
        DwmFlush();
        DwmFlush();
        lingering.removeOne(done);
        destroy(done);
    });
    done->uncover->start();
}

} // namespace

void start(QList<Layer> layers, bool vertical, std::function<void()> covered, std::function<void()> finished,
    std::function<bool()> settled) {
    finish();
    // Screens with something moving on them.
    QList<RECT> screens;
    for (const Layer& layer : layers) {
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (layer.from == layer.to
            || !GetMonitorInfoW(MonitorFromRect(&layer.frame, MONITOR_DEFAULTTONEAREST), &monitor))
            continue;
        const RECT& screen = monitor.rcMonitor;
        if (std::none_of(screens.cbegin(), screens.cend(), [&](const RECT& other) { return EqualRect(&other, &screen); }))
            screens.append(screen);
    }
    if (screens.isEmpty()) {
        covered();
        finished();
        return;
    }

    static quint64 slides = 0;
    auto* next = new Slide;
    next->number = ++slides;
    next->finished = std::move(finished);
    next->settled = std::move(settled);
    next->vertical = vertical;
    findOwn(*next);
    if (const HWND desktop = FindWindowW(L"Progman", nullptr))
        next->backdrops.insert(next->backdrops.begin(), desktop);
    for (const RECT& screen : std::as_const(screens)) {
        // Those that stay (with the backdrop), those that leave, those that come.
        Sheet still{ screen };
        Sheet leaving{ screen };
        Sheet arriving{ screen };
        for (const Layer& layer : std::as_const(layers)) {
            RECT seen{};
            if (!IntersectRect(&seen, &layer.frame, &screen))
                continue;
            Sheet& sheet = layer.from == layer.to ? still : layer.to ? leaving : arriving;
            sheet.from = layer.from;
            sheet.to = layer.to;
            const int corner = IsZoomed(layer.window) ? 0 : MulDiv(cornerRadius, GetDpiForWindow(layer.window), 96);
            sheet.windows.push_back({ layer.window, layer.frame, corner });
        }
        next->sheets.push_back(std::move(still));
        if (!leaving.windows.empty())
            next->sheets.push_back(std::move(leaving));
        if (!arriving.windows.empty())
            next->sheets.push_back(std::move(arriving));
    }

    next->thread = std::thread(run, next);
    await(next->shown);
    covered();
    // Covers still waiting from the slide before are under this one now.
    for (Slide* old : std::exchange(lingering, {}))
        destroy(old);
    slide = next;
}

void setCornerRadius(int radius) {
    cornerRadius = radius;
}

bool active() {
    return slide != nullptr;
}

void finish() {
    if (!slide)
        return;
    Slide* done = std::exchange(slide, nullptr);
    SetEvent(done->hurry);
    await(done->placed);
    done->finished();
    uncoverWhenSettled(done);
}

} // namespace wm::transition
