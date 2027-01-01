#include "wm.hpp"

#include "animator.hpp"
#include "cloak.hpp"
#include "focusguard.hpp"
#include "tiling.hpp"
#include "transition.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qrect.h>
#include <qset.h>
#include <qstandardpaths.h>
#include <qtimer.h>

#include <algorithm>
#include <utility>

#include <dwmapi.h>

namespace wm {

using Qt::StringLiterals::operator""_s;

namespace {

int shownWorkspace = 1;
bool special = false;
QHash<HWND, int> home;
QHash<HWND, ULONGLONG> hidden;       // window -> when it was hidden
QHash<HWND, QList<HWND>> ownedHidden; // its popups, hidden with it
// How each was hidden: cloaked as a rule; where Windows will not, hidden, or
// moved off screen for those that must stay shown.
QSet<HWND> cloaked;
QSet<HWND> parked;
QHash<HWND, RECT> frames;             // where hidden windows were
QHash<int, HWND> lastFocused;
std::function<void()> changedCallback;
HWINEVENTHOOK showHook = nullptr;
HWINEVENTHOOK focusHook = nullptr;
QSet<QString> leftovers;
bool leftoversHeld = false; // several changes are coming: write once, after
// A window being dragged to another workspace, held above the slide meanwhile.
HWND lifted = nullptr;
quint64 lifts = 0;

// Windows are being shown and hidden. Each call to Explorer lets waiting events
// in, and those must not take a window that has yet to move for one that is
// where it should not be.
int rearranging = 0;
struct Rearranging {
    Rearranging() { ++rearranging; }
    ~Rearranging() { --rearranging; }
    Q_DISABLE_COPY_MOVE(Rearranging)
};

void changed() {
    tiling::refresh();
    if (changedCallback)
        changedCallback();
}

bool isDesktop(HWND window) {
    wchar_t name[64]{};
    GetClassNameW(window, name, 63);
    const QString value = QString::fromWCharArray(name);
    return value == u"Progman"_s || value == u"WorkerW"_s || value == u"Shell_TrayWnd"_s
        || value == u"Shell_SecondaryTrayWnd"_s;
}

bool isCloaked(HWND window) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked;
}

DWORD processOf(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

// Every top-level window, front first. Hidden ones keep their place.
QList<HWND> allWindows() {
    QList<HWND> windows;
    EnumWindows(
        [](HWND window, LPARAM list) -> BOOL {
            reinterpret_cast<QList<HWND>*>(list)->append(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

bool onScreen(int workspace) {
    return workspace == kSpecial ? special : workspace == shownWorkspace;
}

// Gives windows seen for the first time the workspace being looked at, and
// forgets those that are gone.
void adopt() {
    for (const HWND window : allWindows())
        claim(window);
    for (auto it = home.begin(); it != home.end();) {
        if (IsWindow(it.key())) {
            ++it;
            continue;
        }
        if (hidden.remove(it.key())) {
            cloaked.remove(it.key());
            remember('C', it.key(), false);
            remember('H', it.key(), false);
            remember('P', it.key(), false);
            parked.remove(it.key());
        }
        ownedHidden.remove(it.key());
        frames.remove(it.key());
        it = home.erase(it);
    }
}

// .NET WinForms takes a dialog being hidden as the user cancelling it, so its
// windows stay shown and are moved far below the screen instead.
bool mustStayShown(HWND window) {
    wchar_t name[32]{};
    GetClassNameW(window, name, 31);
    return wcsncmp(name, L"WindowsForms10.", 15) == 0;
}

bool moveBy(HWND window, int dy) {
    RECT rect{};
    return GetWindowRect(window, &rect)
        && SetWindowPos(window, nullptr, rect.left, rect.top + dy, 0, 0,
            SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

void writeLeftovers();

// Takes a window out of sight. Cloaking does it at once, without the program
// taking part; the rest is for windows Windows will not cloak. False if nothing
// works: the window stays visible on every workspace.
bool tuck(HWND window) {
    // Recorded first, so that a crash in between cannot lose a window.
    remember('C', window, true);
    if (setCloaked(window, true)) {
        cloaked.insert(window);
        return true;
    }
    remember('C', window, false);
    const char kind = mustStayShown(window) ? 'P' : 'H';
    remember(kind, window, true);
    writeLeftovers(); // even while other records wait: this one is about to go
    if (kind == 'H' ? ShowWindowAsync(window, SW_HIDE) : moveBy(window, kParkDistance)) {
        if (kind == 'P')
            parked.insert(window);
        return true;
    }
    remember(kind, window, false);
    return false;
}

void untuck(HWND window) {
    if (cloaked.remove(window)) {
        // Left on record, to be tried again, if it could not be brought back.
        if (setCloaked(window, false) || !isCloaked(window))
            remember('C', window, false);
    } else if (parked.remove(window)) {
        RECT rect{};
        // Unless the program has moved it back itself.
        if (GetWindowRect(window, &rect) && rect.top > kParkDistance / 2)
            moveBy(window, -kParkDistance);
        remember('P', window, false);
    } else {
        ShowWindowAsync(window, SW_SHOWNA);
        remember('H', window, false);
    }
}

RECT visibleFrame(HWND window) {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))))
        GetWindowRect(window, &rect);
    return rect;
}

// A window's own dialogs and the like, which go with it.
QList<HWND> popupsOf(HWND window, const QList<HWND>& all) {
    QList<HWND> popups;
    for (const HWND other : all) {
        if (other != window && IsWindowVisible(other) && GetAncestor(other, GA_ROOTOWNER) == window)
            popups.append(other);
    }
    return popups;
}

void hide(HWND window, const QList<HWND>& popups) {
    const RECT frame = visibleFrame(window);
    if (!tuck(window))
        return;
    frames.insert(window, frame);
    for (const HWND popup : popups)
        tuck(popup);
    hidden.insert(window, GetTickCount64());
    ownedHidden.insert(window, popups);
}

void show(HWND window) {
    const Rearranging still;
    hidden.remove(window);
    untuck(window);
    for (const HWND popup : ownedHidden.take(window))
        untuck(popup);
}

void writeLeftovers() {
    QFile file(leftoversFile());
    if (leftovers.isEmpty()) {
        file.remove();
        return;
    }
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(QStringList(leftovers.cbegin(), leftovers.cend()).join(u'\n').toUtf8() + '\n');
}

void hideAll(const QList<HWND>& windows) {
    const Rearranging still;
    const QList<HWND> all = allWindows();
    QList<std::pair<HWND, QList<HWND>>> going;
    for (const HWND window : windows) {
        // One Windows has cloaked itself (on another virtual desktop) is left be.
        if (!hidden.contains(window) && !onScreen(home.value(window, shownWorkspace)) && IsWindowVisible(window)
            && !isCloaked(window))
            going.append({ window, popupsOf(window, all) });
    }
    // All recorded before any is hidden, so that a crash cannot lose one.
    leftoversHeld = true;
    for (const auto& [window, popups] : std::as_const(going)) {
        remember('C', window, true);
        for (const HWND popup : popups)
            remember('C', popup, true);
    }
    writeLeftovers();
    for (const auto& [window, popups] : std::as_const(going))
        hide(window, popups);
    leftoversHeld = false;
    writeLeftovers(); // for any that would not be hidden
}

void showAll(const QList<HWND>& windows) {
    leftoversHeld = true;
    for (const HWND window : windows)
        show(window);
    leftoversHeld = false;
    writeLeftovers();
}

// Whether a window has done as it was told: shown where it was, or out of sight.
bool arrived(HWND window, bool shown) {
    if (!IsWindow(window))
        return true;
    RECT rect{};
    const bool away = !IsWindowVisible(window) || isCloaked(window)
        || (GetWindowRect(window, &rect) && rect.top > kParkDistance / 2);
    return away != shown;
}

// A window wholly behind another that moves with it is never seen in the slide:
// leaving it out saves DWM the work.
void dropCovered(QList<transition::Layer>& layers) {
    for (qsizetype i = layers.size() - 2; i >= 0; --i) {
        const auto& under = layers.at(i);
        for (qsizetype j = i + 1; j < layers.size(); ++j) {
            const auto& over = layers.at(j);
            if (over.from == under.from && over.to == under.to && over.frame.left <= under.frame.left
                && over.frame.top <= under.frame.top && over.frame.right >= under.frame.right
                && over.frame.bottom >= under.frame.bottom
                && !(GetWindowLongPtrW(over.window, GWL_EXSTYLE) & WS_EX_LAYERED)) {
                layers.removeAt(i);
                break;
            }
        }
    }
}

// Shows what belongs on screen and hides the rest. With a `direction` the
// change slides sideways: 1 brings the new windows in from the right, -1 from the
// left, and those leaving carry on the same way. The special workspace lies over
// the others (`overlaid`), so it comes up from below and goes back down.
void apply(int direction = 0, bool overlaid = false) {
    const Rearranging still;
    QList<HWND> incoming;
    QList<HWND> outgoing;
    QList<transition::Layer> layers;
    const QList<HWND> order = allWindows();
    for (auto it = order.crbegin(); it != order.crend(); ++it) { // back to front
        const HWND window = *it;
        const auto workspace = home.constFind(window);
        // The window being carried stays where it is, over the slide.
        if (workspace == home.constEnd() || window == lifted)
            continue;
        const bool away = hidden.contains(window);
        const bool wanted = onScreen(*workspace);
        if ((!away && (!IsWindowVisible(window) || isCloaked(window))) || (away && !wanted))
            continue;
        const RECT frame = away ? frames.value(window) : visibleFrame(window);
        int from = 0;
        int to = 0;
        if (away) {
            incoming.append(window);
            from = direction;
        } else if (!wanted) {
            outgoing.append(window);
            to = overlaid ? direction : -direction;
        }
        if (!IsIconic(window) && !IsRectEmpty(&frame))
            layers.append({ window, frame, from, to });
    }

    const auto appear = [incoming] { showAll(incoming); };
    const auto leave = [outgoing] { hideAll(outgoing); };
    if (direction == 0 || (incoming.isEmpty() && outgoing.isEmpty())) {
        appear();
        leave();
    } else {
        const auto settled = [incoming, outgoing] {
            for (const HWND window : incoming) {
                if (!arrived(window, true))
                    return false;
            }
            for (const HWND window : outgoing) {
                // One that could not be hidden stays where it is.
                if (hidden.contains(window) && !arrived(window, false))
                    return false;
            }
            return true;
        };
        dropCovered(layers);
        animator::finish(); // tiles on their way are there at once
        transition::start(layers, overlaid, appear, leave, settled);
    }
}
// The window last used on a workspace, or else the one in front there. To be
// asked while its windows are where they were left: shown or hidden.
HWND topOf(int workspace) {
    const auto usable = [workspace](HWND window) {
        return home.value(window, -1) == workspace && !IsIconic(window)
            && ((IsWindowVisible(window) && !isCloaked(window)) || hidden.contains(window));
    };
    const HWND last = lastFocused.value(workspace);
    if (usable(last))
        return last;
    for (const HWND window : allWindows()) {
        if (usable(window))
            return window;
    }
    return nullptr;
}

// Notes the window in use before leaving it, whether or not Windows said.
void noteFocus() {
    const HWND window = GetForegroundWindow();
    const int here = special ? kSpecial : shownWorkspace;
    if (manages(window) && home.value(window, -1) == here)
        lastFocused.insert(here, window);
}

quint64 focusRequest = 0; // the latest; earlier ones are dropped

void focusOnceShown(HWND window, quint64 request, int tries) {
    if (request != focusRequest)
        return;
    // A busy program can take a while to put its window back.
    if (window && IsWindow(window) && !IsWindowVisible(window) && tries < 75) {
        QTimer::singleShot(20, qApp, [=] { focusOnceShown(window, request, tries + 1); });
        return;
    }
    activate(window ? window : GetShellWindow());
}

// Showing is asynchronous: focus once the windows are there.
void focusLater(HWND window) {
    const quint64 request = ++focusRequest;
    QTimer::singleShot(40, qApp, [window, request] { focusOnceShown(window, request, 0); });
}

// The windows Alt+Tab and Task View are made of.
bool isSwitcher(HWND window) {
    wchar_t name[64]{};
    GetClassNameW(window, name, 63);
    const QString value = QString::fromWCharArray(name);
    return value == u"XamlExplorerHostIslandWindow"_s || value == u"ForegroundStaging"_s
        || value == u"MultitaskingViewFrame"_s || value == u"TaskSwitcherWnd"_s;
}

// Closed, minimised or put away by its own program.
bool gone(HWND window) {
    return !IsWindow(window) || !IsWindowVisible(window) || IsIconic(window)
        || (!hidden.contains(window) && isCloaked(window));
}

HWND inFocus = nullptr;  // a program's window; none while it is one of the shell's
bool inSwitcher = false; // the user is looking through Alt+Tab or Task View

void CALLBACK windowEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    bool picked = false;   // chosen in Alt+Tab
    bool handedOn = false; // Windows' own choice, as the window in use went
    if (event == EVENT_SYSTEM_FOREGROUND) {
        picked = std::exchange(inSwitcher, isSwitcher(window));
        handedOn = inFocus && gone(inFocus);
        inFocus = processOf(window) == GetCurrentProcessId() && !GetPropW(window, kAppProperty) ? nullptr : window;
    }
    // A program brought one of its hidden windows up: a second launch, a click on
    // its tray icon or notification, or Alt+Tab.
    if (hidden.contains(window)) {
        // A cloaked window counts as shown all along: only its being made the one
        // in use says that somebody wants it.
        const bool wanted = cloaked.contains(window) ? event == EVENT_SYSTEM_FOREGROUND : IsWindowVisible(window);
        if (!wanted || GetTickCount64() - hidden.value(window) < 500)
            return;
        // Those opened here without ever taking the focus stay here.
        adopt();
        const int here = special ? kSpecial : shownWorkspace;
        if (picked) { // go where it lives
            const int target = home.value(window, shownWorkspace);
            if (target == kSpecial) {
                special = true;
            } else {
                shownWorkspace = target;
                special = false;
            }
            apply(); // it is among those coming in
        } else if (handedOn) { // nobody asked for it: the focus stays here
            focusLater(topOf(here));
            return;
        } else {
            // Asked for from here, and one that opens only once (Task Manager,
            // Settings): it comes over, and the user stays put.
            home.insert(window, here);
            lastFocused.insert(here, window);
            show(window);
        }
        changed();
        return;
    }
    if (event == EVENT_SYSTEM_FOREGROUND && manages(window)) {
        if (!home.contains(window))
            home.insert(window, shownWorkspace);
        if (onScreen(home.value(window)))
            lastFocused.insert(home.value(window), window);
    }
}

QRect frameRect(HWND window) {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))))
        GetWindowRect(window, &rect);
    return QRect(QPoint(rect.left, rect.top), QPoint(rect.right - 1, rect.bottom - 1));
}

// Places the visible frame; the window itself has invisible resize borders.
void place(HWND window, int x, int y, int width, int height) {
    RECT outer{};
    GetWindowRect(window, &outer);
    const QRect frame = frameRect(window);
    const int left = frame.left() - outer.left;
    const int top = frame.top() - outer.top;
    const int right = outer.right - 1 - frame.right();
    const int bottom = outer.bottom - 1 - frame.bottom();
    SetWindowPos(window, nullptr, x - left, y - top, width + left + right, height + top + bottom,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

void setOnTop(HWND window, bool on) {
    SetWindowPos(window, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

void putDown() {
    if (const HWND window = std::exchange(lifted, nullptr); window && IsWindow(window))
        setOnTop(window, false);
}

} // namespace

// Always-on-top windows are pinned: they stay wherever the user goes.
bool manages(HWND window) {
    if (!IsWindow(window) || GetAncestor(window, GA_ROOT) != window || GetWindow(window, GW_OWNER))
        return false;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) || ((style & WS_EX_TOPMOST) && window != lifted))
        return false;
    if ((processOf(window) == GetCurrentProcessId() && !GetPropW(window, kAppProperty)) || isDesktop(window))
        return false;
    return hidden.contains(window) || (IsWindowVisible(window) && !isCloaked(window));
}

void claim(HWND window) {
    if (hidden.contains(window) || !manages(window))
        return;
    const auto known = home.find(window);
    if (known == home.end())
        home.insert(window, shownWorkspace);
    // Not while switching, when those leaving are still to be seen.
    else if (!onScreen(*known) && !transition::active() && !rearranging)
        *known = shownWorkspace;
}

QList<HWND> windowsOn(int workspace) {
    adopt();
    QList<HWND> found;
    for (const HWND window : allWindows()) {
        if (home.value(window, -1) == workspace && manages(window))
            found.append(window);
    }
    return found;
}

void start() {
    if (showHook)
        return;
    showHook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, &windowEvent, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    // Its own too: which of the shell's windows had the focus matters.
    focusHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, &windowEvent, 0, 0,
        WINEVENT_OUTOFCONTEXT);
    focusguard::start([] { return topOf(special ? kSpecial : shownWorkspace); });
    adopt();
}

void stop() {
    if (showHook)
        UnhookWinEvent(showHook);
    if (focusHook)
        UnhookWinEvent(focusHook);
    showHook = focusHook = nullptr;
    focusguard::stop();
    tiling::stop();
    transition::finish();
    putDown();
    for (const HWND window : hidden.keys())
        show(window);
    home.clear();
    shownWorkspace = 1;
    special = false;
}

void onChanged(std::function<void()> callback) {
    changedCallback = std::move(callback);
}

int current() {
    return shownWorkspace;
}

bool specialShown() {
    return special;
}

int workspaceOf(HWND window) {
    return home.value(window, shownWorkspace);
}

QList<HWND> hiddenWindows() {
    return hidden.keys();
}

void switchTo(int workspace) {
    workspace = std::clamp(workspace, 1, kWorkspaces);
    transition::finish();
    adopt();
    if (workspace == shownWorkspace && !special)
        return;
    noteFocus();
    const bool closingSpecial = workspace == shownWorkspace;
    const int direction = closingSpecial || workspace > shownWorkspace ? 1 : -1;
    shownWorkspace = workspace;
    special = false;
    const HWND target = topOf(shownWorkspace);
    apply(direction, closingSpecial);
    focusLater(target);
    changed();
}

void switchBy(int step) {
    switchTo(shownWorkspace + step);
}

void moveToWorkspace(HWND window, int workspace) {
    transition::finish();
    adopt();
    if (!manages(window))
        return;
    workspace = std::clamp(workspace, 1, kWorkspaces);
    home.insert(window, workspace);
    lastFocused.insert(workspace, window);
    // As Hyprland does, follow the window.
    const int direction = workspace > shownWorkspace ? 1 : workspace < shownWorkspace ? -1 : 0;
    shownWorkspace = workspace;
    special = false;
    apply(direction);
    focusLater(window);
    changed();
}

void carry(HWND window, int workspace) {
    transition::finish();
    adopt();
    workspace = std::clamp(workspace, 1, kWorkspaces);
    if (!manages(window) || (workspace == shownWorkspace && !special))
        return;
    if (lifted != window)
        putDown();
    lifted = window;
    setOnTop(window, true);
    moveToWorkspace(window, workspace);
    // Back among the others once the slide is over, unless carried further.
    const quint64 lift = ++lifts;
    QTimer::singleShot(700, qApp, [lift] {
        if (lift == lifts)
            putDown();
    });
}

void toggleSpecial() {
    transition::finish();
    adopt();
    noteFocus();
    special = !special;
    const HWND target = topOf(special ? kSpecial : shownWorkspace);
    apply(1, true);
    if (special) {
        for (auto it = home.constBegin(); it != home.constEnd(); ++it) {
            if (it.value() == kSpecial)
                SetWindowPos(it.key(), HWND_TOP, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        }
    }
    focusLater(target);
    changed();
}

void toggleInSpecial(HWND window) {
    adopt();
    if (!manages(window))
        return;
    if (home.value(window) == kSpecial) {
        home.insert(window, shownWorkspace);
        apply();
        focusLater(window);
    } else {
        home.insert(window, kSpecial);
        apply();
        focusLater(special ? window : topOf(shownWorkspace));
    }
    changed();
}

void focusWindow(HWND window) {
    adopt();
    if (!home.contains(window)) {
        // The shell's own Settings window is not arranged into workspaces, but it
        // can still be minimised, and asking for the foreground does not undo that.
        if (IsIconic(window))
            showState(window, SW_RESTORE);
        activate(window);
        return;
    }
    const int target = home.value(window);
    if (!onScreen(target)) {
        transition::finish();
        const bool toSpecial = target == kSpecial;
        const int direction = toSpecial || target >= shownWorkspace ? 1 : -1;
        if (toSpecial) {
            special = true;
        } else {
            shownWorkspace = target;
            special = false;
        }
        apply(direction, toSpecial);
        changed();
    }
    if (IsIconic(window))
        showState(window, SW_RESTORE);
    focusLater(window);
}

void focusBack(HWND preferred) {
    adopt();
    const int here = special ? kSpecial : shownWorkspace;
    const bool usable = IsWindow(preferred) && IsWindowVisible(preferred) && !isCloaked(preferred)
        && !IsIconic(preferred) && home.value(preferred, here) == here;
    if (const HWND target = usable ? preferred : topOf(here))
        activate(target);
}

void focusDirection(int dx, int dy) {
    adopt();
    const HWND from = GetForegroundWindow();
    const QPoint origin = frameRect(from).center();
    HWND best = nullptr;
    int bestScore = INT_MAX;
    for (const HWND window : allWindows()) {
        if (window == from || !home.contains(window) || hidden.contains(window) || !manages(window))
            continue;
        const QPoint offset = frameRect(window).center() - origin;
        const int along = offset.x() * dx + offset.y() * dy;
        if (along <= 0)
            continue;
        const int score = along + 2 * qAbs(offset.x() * dy + offset.y() * dx);
        if (score < bestScore) {
            bestScore = score;
            best = window;
        }
    }
    if (best)
        activate(best);
}

void snap(HWND window, int dx, int dy) {
    if (!manages(window) || !(GetWindowLongPtrW(window, GWL_STYLE) & WS_THICKFRAME))
        return;
    if (dy < 0) {
        showState(window, SW_MAXIMIZE);
        return;
    }
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return;
    const RECT& work = monitor.rcWork;
    const int width = work.right - work.left;
    const int height = work.bottom - work.top;
    const bool maximised = IsZoomed(window);
    if (maximised)
        ShowWindow(window, SW_RESTORE);
    if (dx)
        place(window, work.left + (dx > 0 ? width / 2 : 0), work.top, width / 2, height);
    else if (!maximised)
        place(window, work.left + width / 5, work.top + height / 8, width * 3 / 5, height * 3 / 4);
}

void showState(HWND window, int command) {
    if (ShowWindowAsync(window, command))
        return;
    // Access denied. The same asked as a system command gets through.
    const WPARAM request = command == SW_MINIMIZE ? SC_MINIMIZE : command == SW_MAXIMIZE ? SC_MAXIMIZE : SC_RESTORE;
    PostMessageW(window, WM_SYSCOMMAND, request, 0);
}

void toggleMaximize(HWND window) {
    if (manages(window) && (GetWindowLongPtrW(window, GWL_STYLE) & WS_MAXIMIZEBOX))
        showState(window, IsZoomed(window) ? SW_RESTORE : SW_MAXIMIZE);
}

void close(HWND window) {
    window = GetAncestor(window, GA_ROOT);
    if (!window || isDesktop(window))
        return;
    // The shell's own settings window has a title bar; its panels do not.
    if (processOf(window) == GetCurrentProcessId() && (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) != WS_CAPTION)
        return;
    // Asks, as the close button would: unsaved work gets its prompt.
    if (!PostMessageW(window, WM_CLOSE, 0, 0))
        PostMessageW(window, WM_SYSCOMMAND, SC_CLOSE, 0); // an administrator's window
}

void activate(HWND window) {
    if (!window)
        return;
    // Windows lets the process that sent the last input take the foreground.
    INPUT inputs[2]{};
    for (auto& input : inputs) {
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = kMaskKey;
        input.ki.dwExtraInfo = kOwnInput;
    }
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
    SetForegroundWindow(window);
}

QString leftoversFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + u"/leftovers.txt"_s;
}

void remember(char kind, HWND window, bool on) {
    const QString line = u"%1 %2 %3"_s.arg(QLatin1Char(kind))
                             .arg(reinterpret_cast<quintptr>(window))
                             .arg(processOf(window));
    const qsizetype before = leftovers.size();
    if (on) {
        leftovers.insert(line);
    } else {
        // The process id is unknown once the window is gone.
        const QString start = line.left(line.lastIndexOf(u' ') + 1);
        leftovers.removeIf([&start](const QString& entry) { return entry.startsWith(start); });
    }
    if (!leftoversHeld && leftovers.size() != before)
        writeLeftovers();
}

void tidyLeftovers() {
    QFile file(leftoversFile());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QList<QByteArray> lines = file.readAll().split('\n');
    file.close();
    for (const QByteArray& line : lines) {
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() != 3)
            continue;
        const HWND window = reinterpret_cast<HWND>(static_cast<quintptr>(parts[1].toULongLong()));
        if (!IsWindow(window) || processOf(window) != parts[2].toUInt())
            continue;
        RECT rect{};
        if (parts[0] == "C")
            setCloaked(window, false);
        else if (parts[0] == "H")
            ShowWindowAsync(window, SW_SHOWNA);
        else if (parts[0] == "P" && GetWindowRect(window, &rect) && rect.top > kParkDistance / 2)
            moveBy(window, -kParkDistance);
        else if (parts[0] == "M")
            SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | WS_MINIMIZEBOX);
    }
    file.remove();
}

} // namespace wm
