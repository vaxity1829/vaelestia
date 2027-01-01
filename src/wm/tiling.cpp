#include "tiling.hpp"

#include "animator.hpp"
#include "scheme.hpp"
#include "transition.hpp"
#include "wm.hpp"

#include <qcoreapplication.h>
#include <qhash.h>
#include <qlist.h>
#include <qset.h>
#include <qtimer.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

#include <dwmapi.h>
#include <shellscalingapi.h>

namespace wm::tiling {

namespace {

// What Caelestia sets Hyprland to (hypr/variables.lua): windowGapsIn 5 and
// windowGapsOut 10, in pixels at 100% scaling. The inner gap is on each side of
// a window; the outer one starts at the screen's border, which the work area
// reaches 2 under. A lone window keeps the same, so no edge moves as others
// come and go.
constexpr int kGapInside = 5 * 2;
constexpr int kGapOutside = 10 + 2;
constexpr int kGapSpecial = 48;    // the special workspace floats over the rest
constexpr double kResizeStep = 0.05;
constexpr DWORD kBorderColour = 34; // DWMWA_BORDER_COLOR, Windows 11
constexpr COLORREF kSystemColour = 0xFFFFFFFF;
constexpr COLORREF kNoBorder = 0xFFFFFFFE;
// A title bar held this long, or moved this far, has its window in the hand;
// less is a click.
constexpr ULONGLONG kHoldTime = 220;
constexpr long kHoldDistance = 6;
// How long a new window is watched for putting itself somewhere else, and how
// long one that shows cloaked is waited for.
constexpr ULONGLONG kSettling = 1500;
constexpr int kLeft = 1;
constexpr int kRight = 2;
constexpr int kTop = 4;
constexpr int kBottom = 8;

struct Node {
    HWND window = nullptr; // a leaf; otherwise a and b are both set
    std::unique_ptr<Node> a;
    std::unique_ptr<Node> b;
    Node* parent = nullptr;
    bool sideBySide = true;
    double ratio = 0.5;
    RECT area{}; // where it was last laid out

    [[nodiscard]] bool leaf() const { return !a; }
};

using Key = std::pair<int, HMONITOR>; // workspace, screen
using Trees = std::map<Key, std::unique_ptr<Node>>;

// Where a dragged window goes if it is let go now.
struct Slot {
    HMONITOR screen = nullptr;
    HWND target = nullptr; // the window whose tile it would share
    bool sideBySide = true;
    bool first = false;
    bool back = true; // where it came from
};

enum class Hold { Undecided, Move, Resize };

struct Drag {
    Hold hold = Hold::Undecided;
    bool lifted = false;   // out of the layout: the others have its room
    bool own = false;      // done here, Windows' own loop called off
    bool external = false; // held with Win: the release is told to us
    bool native = false;   // Windows is moving or sizing it
    int edges = 0;         // those in the hand: kLeft and the like
    POINT grab{};          // the pointer as it was taken hold of
    ULONGLONG since = 0;
    Key home{};
    RECT start{};  // the window then
    RECT origin{}; // and its tile
    Trees before;  // the workspace's layouts
};

// The button going down, watched for a title bar held still.
struct Press {
    HWND window = nullptr; // the tile whose title bar it went down on
    POINT at{};
    ULONGLONG since = 0;
    bool onTile = false;   // it went down somewhere on a tile
};

struct Placement {
    HWND window;
    RECT tile; // what its visible frame is to fill
    bool opening;
};

// A window asked to change size while another is held: not asked again until it
// has, or a slow program would only queue them up.
struct Asked {
    RECT rect;
    ULONGLONG at;
};

std::atomic<bool> on = false;
Trees trees;
QSet<HWND> floating;
QHash<HWND, ULONGLONG> newcomers; // shown in the last moments, and when
QSet<HWND> returning;             // coming back from being minimised
QSet<HWND> quiet;                 // with Windows' own animations turned off
QHash<HWND, bool> movability;
QHash<HWND, RECT> borders;        // the invisible edge each was last seen with
QList<animator::Stow> stowing;
std::mutex tiledLock;             // the mouse hook asks from its own thread
QSet<HWND> tiledNow;
QHash<HWND, RECT> targets;  // where each tiled window was last sent
QHash<HWND, RECT> original; // where it was before that
QHash<HWND, SIZE> smallest; // the least each one's visible frame can be
QHash<HWND, int> insisted;  // times sent back to the tile it has
QHash<HWND, Asked> asked;
QList<Placement> queued;
HWND dragged = nullptr;
Drag drag;
Press press;
HWND anchor = nullptr; // the tiled window in use last
HWND opened = nullptr; // just opened: it keeps the focus, see greet
HWND active = nullptr; // has the accent border
QHash<HWND, COLORREF> painted;
BOOL arranging = FALSE; // Windows' own snapping, as it was
POINT cursor{};
QTimer* soon = nullptr;
QTimer* safety = nullptr;
QTimer* dragTicker = nullptr;
QTimer* pointerTicker = nullptr;
QTimer* settle = nullptr;
HWINEVENTHOOK hooks[5]{};

void arrangeAll();
void unmaximize(HWND window);

// ── Windows ─────────────────────────────────────────────────────────────────

RECT outerRect(HWND window) {
    RECT rect{};
    GetWindowRect(window, &rect);
    return rect;
}

RECT visibleFrame(HWND window) {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))))
        GetWindowRect(window, &rect);
    return rect;
}

// The invisible resize borders around a window's visible frame.
RECT bordersOf(HWND window) {
    const RECT outer = outerRect(window);
    const RECT frame = visibleFrame(window);
    return { std::clamp<LONG>(frame.left - outer.left, 0, 32), std::clamp<LONG>(frame.top - outer.top, 0, 32),
        std::clamp<LONG>(outer.right - frame.right, 0, 32), std::clamp<LONG>(outer.bottom - frame.bottom, 0, 32) };
}

// The window's own rectangle for its visible frame to fill `inner`.
RECT outerFor(HWND window, const RECT& inner) {
    const RECT edge = bordersOf(window);
    return { inner.left - edge.left, inner.top - edge.top, inner.right + edge.right, inner.bottom + edge.bottom };
}

int scaled(HMONITOR screen, int value) {
    UINT x = 96;
    UINT y = 96;
    if (FAILED(GetDpiForMonitor(screen, MDT_EFFECTIVE_DPI, &x, &y)))
        return value;
    return MulDiv(value, static_cast<int>(x), 96);
}

bool coversScreen(HWND window) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info))
        return false;
    const RECT frame = visibleFrame(window);
    return frame.left <= info.rcMonitor.left && frame.top <= info.rcMonitor.top
        && frame.right >= info.rcMonitor.right && frame.bottom >= info.rcMonitor.bottom;
}

// The least a program says its window can be; many say nothing. One still busy
// starting is not waited for: what it insists on is seen soon enough.
SIZE leastOf(HWND window) {
    MINMAXINFO info{};
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(window, WM_GETMINMAXINFO, 0, reinterpret_cast<LPARAM>(&info), SMTO_ABORTIFHUNG, 16,
            &result))
        return {};
    const RECT edge = bordersOf(window);
    return { std::max<LONG>(info.ptMinTrackSize.x - edge.left - edge.right, 0),
        std::max<LONG>(info.ptMinTrackSize.y - edge.top - edge.bottom, 0) };
}

const wchar_t* onlyClass = nullptr; // see restrictTo

bool classIsAllowed(HWND window) {
    wchar_t name[64]{};
    return !onlyClass || (GetClassNameW(window, name, 63) && wcscmp(name, onlyClass) == 0);
}

bool allowed(HWND window) {
    return manages(window) && classIsAllowed(window);
}

// An administrator's window (Task Manager) is not ours to move: asked to stay
// as it is, Windows already says no.
bool movable(HWND window) {
    // Asked once: each asking is a message to the program, and they add up.
    const auto known = movability.constFind(window);
    if (known != movability.constEnd())
        return *known;
    const bool can = SetWindowPos(window, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS)
        || GetLastError() != ERROR_ACCESS_DENIED;
    movability.insert(window, can);
    return can;
}

// Windows' own open and minimise animations would play over ours.
void setQuiet(HWND window, bool on) {
    if (on == quiet.contains(window))
        return;
    const BOOL off = on;
    if (IsWindow(window))
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
    if (on)
        quiet.insert(window);
    else
        quiet.remove(window);
}

// Where a window goes when minimised, and comes back from: the foot of its
// screen, or the icon under the pointer when the mini taskbar was clicked.
RECT dockFor(HMONITOR screen, const RECT& from) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(screen, &info);
    POINT at{};
    GetCursorPos(&at);
    const LONG bottom = info.rcMonitor.bottom;
    const LONG middle = PtInRect(&info.rcMonitor, at) && at.y > bottom - scaled(screen, 100)
        ? at.x
        : (info.rcMonitor.left + info.rcMonitor.right) / 2;
    const LONG width = scaled(screen, 96);
    const LONG height = width * (from.bottom - from.top) / std::max<LONG>(from.right - from.left, 1);
    return { middle - width / 2, bottom - std::max<LONG>(height, 1), middle + width / 2, bottom };
}

// Something with a frame to size, and no dialog, splash screen or tool.
bool fits(HWND window) {
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    if (!(style & WS_THICKFRAME) || (style & WS_CHILD))
        return false;
    wchar_t name[64]{};
    GetClassNameW(window, name, 63);
    if (wcscmp(name, L"#32770") == 0 || GetPropW(window, kFloatProperty)) // a dialog
        return false;
    if (IsZoomed(window))
        return true;
    if (coversScreen(window))
        return false; // a game or a video, full screen
    if (!targets.contains(window)) {
        const RECT rect = outerRect(window);
        const int dpi = static_cast<int>(GetDpiForWindow(window));
        // Smaller is a popup of some kind. Calculator opens 320 wide.
        if (rect.right - rect.left < MulDiv(300, dpi, 96) || rect.bottom - rect.top < MulDiv(200, dpi, 96))
            return false;
    }
    return true;
}

bool tileable(HWND window) {
    return !floating.contains(window) && !IsIconic(window) && allowed(window) && fits(window) && movable(window);
}

bool isCloaked(HWND window) {
    DWORD cloak = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloak, sizeof(cloak));
    return cloak != 0;
}

// ── The accent border ───────────────────────────────────────────────────────

void setBorder(HWND window, COLORREF colour) {
    if (window && IsWindow(window))
        DwmSetWindowAttribute(window, kBorderColour, &colour, sizeof(colour));
}

// ── The tree ────────────────────────────────────────────────────────────────

void collect(Node* node, QList<Node*>& leaves) {
    if (!node)
        return;
    if (node->leaf()) {
        leaves.append(node);
        return;
    }
    collect(node->a.get(), leaves);
    collect(node->b.get(), leaves);
}

QList<Node*> leavesOf(Node* root) {
    QList<Node*> leaves;
    collect(root, leaves);
    return leaves;
}

std::unique_ptr<Node> clone(const Node* node, Node* parent = nullptr) {
    if (!node)
        return nullptr;
    auto copy = std::make_unique<Node>();
    copy->window = node->window;
    copy->parent = parent;
    copy->sideBySide = node->sideBySide;
    copy->ratio = node->ratio;
    copy->area = node->area;
    copy->a = clone(node->a.get(), copy.get());
    copy->b = clone(node->b.get(), copy.get());
    return copy;
}

Node* leafFor(HWND window, Key* key = nullptr) {
    // The showing workspace's copy first: a window moved away can still be
    // noted in the layout it left, until that one is next looked at.
    const int here = specialShown() ? kSpecial : current();
    for (const bool showing : { true, false }) {
        for (auto& [at, root] : trees) {
            if ((at.first == here) != showing)
                continue;
            for (Node* node : leavesOf(root.get())) {
                if (node->window == window) {
                    if (key)
                        *key = at;
                    return node;
                }
            }
        }
    }
    return nullptr;
}

constexpr UINT kRestack = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS;

bool isAbove(HWND window, HWND other) {
    for (HWND next = GetWindow(other, GW_HWNDPREV); next; next = GetWindow(next, GW_HWNDPREV)) {
        if (next == window)
            return true;
    }
    return false;
}

// Puts the tiles that are over a window just under it. Naming an
// administrator's window as the place is refused, so one lower down is named.
void putTilesUnder(HWND floater, const QList<HWND>& here) {
    for (const HWND tile : here) {
        if (!targets.contains(tile) || !isAbove(tile, floater))
            continue;
        for (HWND under = GetWindow(floater, GW_HWNDNEXT); under; under = GetWindow(under, GW_HWNDNEXT)) {
            wchar_t name[16]{};
            GetClassNameW(under, name, 15);
            if (wcscmp(name, L"Progman") == 0 || wcscmp(name, L"WorkerW") == 0)
                break; // the desktop: nothing goes behind that
            if (SetWindowPos(tile, under, 0, 0, 0, 0, kRestack))
                break;
        }
    }
}

// The floating windows, dialogs and the like stay above the tiles, whichever
// tile is in use. An administrator's window (Task Manager) is not ours to
// raise, so for one of those the tiles go under instead.
void raiseFloating() {
    const QList<HWND> here = windowsOn(specialShown() ? kSpecial : current());
    for (auto it = here.crbegin(); it != here.crend(); ++it) { // back to front
        const HWND window = *it;
        if (!targets.contains(window) && !IsIconic(window) && classIsAllowed(window) && !coversScreen(window)
            && !SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, kRestack))
            putTilesUnder(window, here);
    }
}

// One thin border each, as Caelestia has it: the accent colour around the window
// in use, and around the others one too faint to see, so none. Windows draws it
// along its own rounded corner.
void highlight(HWND front) {
    if (!on)
        return;
    // A panel of the shell's leaves the window it opened over marked.
    DWORD process = 0;
    GetWindowThreadProcessId(front, &process);
    if (process != GetCurrentProcessId())
        active = front;
    const COLORREF accent = scheme::colour("primary", RGB(0xc2, 0xc1, 0xff));
    QHash<HWND, COLORREF> now;
    const auto add = [&](HWND window) {
        if (IsWindow(window))
            now.insert(window, window == active ? accent : kNoBorder);
    };
    for (auto& [key, root] : trees) {
        for (Node* leaf : leavesOf(root.get()))
            add(leaf->window);
    }
    for (const HWND window : std::as_const(floating))
        add(window);
    for (auto it = painted.cbegin(); it != painted.cend(); ++it) {
        if (!now.contains(it.key()))
            setBorder(it.key(), kSystemColour);
    }
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        const auto before = painted.constFind(it.key());
        if (before == painted.cend() || *before != it.value())
            setBorder(it.key(), it.value());
    }
    painted = now;
}

// The least a part of the layout can be, its windows side by side or stacked.
SIZE need(const Node* node, int gap) {
    if (node->leaf())
        return smallest.value(node->window, SIZE{});
    const SIZE a = need(node->a.get(), gap);
    const SIZE b = need(node->b.get(), gap);
    if (node->sideBySide)
        return { a.cx + gap + b.cx, std::max(a.cy, b.cy) };
    return { std::max(a.cx, b.cx), a.cy + gap + b.cy };
}

// The first half's share of `room`, neither half less than it can be.
LONG share(LONG room, double ratio, LONG least, LONG other) {
    const LONG wanted = std::lround(room * ratio);
    if (least + other <= room)
        return std::clamp(wanted, least, room - other);
    return std::lround(room * (static_cast<double>(least) / (least + other)));
}

void layout(Node* node, const RECT& area, int gap) {
    node->area = area;
    if (node->leaf())
        return;
    const SIZE a = need(node->a.get(), gap);
    const SIZE b = need(node->b.get(), gap);
    RECT first = area;
    RECT second = area;
    if (node->sideBySide) {
        first.right = area.left + share(area.right - area.left - gap, node->ratio, a.cx, b.cx);
        second.left = first.right + gap;
    } else {
        first.bottom = area.top + share(area.bottom - area.top - gap, node->ratio, a.cy, b.cy);
        second.top = first.bottom + gap;
    }
    layout(node->a.get(), first, gap);
    layout(node->b.get(), second, gap);
}

bool areaFor(const Key& key, RECT& area, int& gap) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(key.second, &info))
        return false;
    gap = scaled(key.second, kGapInside);
    const int edge = scaled(key.second, key.first == kSpecial ? kGapSpecial : kGapOutside);
    area = info.rcWork;
    InflateRect(&area, -edge, -edge);
    return true;
}

void layout(const Key& key, Node* root) {
    RECT area{};
    int gap = 0;
    if (root && areaFor(key, area, gap))
        layout(root, area, gap);
}

// Gives half of a tile to a newcomer.
void split(Node* target, HWND window, bool sideBySide, bool first) {
    target->sideBySide = sideBySide;
    target->ratio = 0.5;
    target->a = std::make_unique<Node>();
    target->b = std::make_unique<Node>();
    (first ? target->a : target->b)->window = window;
    (first ? target->b : target->a)->window = target->window;
    target->a->parent = target->b->parent = target;
    target->window = nullptr;
}

bool wider(const RECT& area) {
    return area.right - area.left >= area.bottom - area.top;
}

void insert(const Key& key, HWND window) {
    auto& root = trees[key];
    if (!root) {
        root = std::make_unique<Node>();
        root->window = window;
        return;
    }
    layout(key, root.get()); // the split goes along the longer side of the target
    const QList<Node*> leaves = leavesOf(root.get());
    Node* target = leaves.constLast();
    for (Node* leaf : leaves) {
        if (leaf->window == anchor)
            target = leaf;
    }
    // As Hyprland does with force_split off: the newcomer takes the half the
    // pointer is on, and the far one if the pointer is elsewhere.
    const RECT& area = target->area;
    const bool side = wider(area);
    POINT point{};
    GetCursorPos(&point);
    const bool first = PtInRect(&area, point)
        && (side ? point.x < (area.left + area.right) / 2 : point.y < (area.top + area.bottom) / 2);
    split(target, window, side, first);
}

void remove(std::unique_ptr<Node>& root, HWND window) {
    for (Node* leaf : leavesOf(root.get())) {
        if (leaf->window != window)
            continue;
        Node* parent = leaf->parent;
        if (!parent) {
            root.reset();
            return;
        }
        // The other half takes over the whole.
        std::unique_ptr<Node> other = std::move(parent->a.get() == leaf ? parent->b : parent->a);
        parent->a.reset();
        parent->b.reset();
        parent->window = other->window;
        parent->sideBySide = other->sideBySide;
        parent->ratio = other->ratio;
        parent->a = std::move(other->a);
        parent->b = std::move(other->b);
        if (parent->a)
            parent->a->parent = parent->b->parent = parent;
        return;
    }
}

// ── Moving ──────────────────────────────────────────────────────────────────

void put(HWND window, const RECT& rect) {
    if (!SetWindowPos(window, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS)
        && GetLastError() == ERROR_ACCESS_DENIED) {
        floating.insert(window);
        refresh();
    }
}

// Which windows are tiled, for the mouse hook.
void noteTiled() {
    QSet<HWND> now;
    for (auto& [key, root] : trees) {
        for (Node* leaf : leavesOf(root.get()))
            now.insert(leaf->window);
    }
    const std::lock_guard guard(tiledLock);
    tiledNow = now;
}

// Notes where a window is to be; commit() then takes it there.
void place(HWND window, const RECT& tile, bool opening = false) {
    setQuiet(window, true);
    if (IsZoomed(window) || IsIconic(window) || window == dragged)
        return;
    borders.insert(window, bordersOf(window));
    const RECT to = outerFor(window, tile);
    const auto last = targets.constFind(window);
    if (!opening && last != targets.constEnd() && EqualRect(&*last, &to))
        return;
    targets.insert(window, to);
    insisted.remove(window);
    const RECT now = outerRect(window);
    if (opening || !EqualRect(&now, &to))
        queued.append({ window, tile, opening });
}

// Sends every window placed since the last time: the pictures lead, and the
// windows follow once those cover them.
void commit() {
    if (queued.isEmpty() && stowing.isEmpty())
        return;
    const QList<Placement> going = std::exchange(queued, {});
    const QList<animator::Stow> stows = std::exchange(stowing, {});
    QList<animator::Step> steps;
    for (const Placement& placement : going)
        steps.append({ placement.window, visibleFrame(placement.window), placement.tile, placement.opening });
    animator::play(steps, stows, drag.lifted ? dragged : nullptr);
    for (const Placement& placement : going)
        put(placement.window, targets.value(placement.window));
}

// Lays a workspace out again and sends every window to its tile.
void placeAll(int workspace) {
    for (auto& [key, root] : trees) {
        if (key.first != workspace || !root)
            continue;
        layout(key, root.get());
        for (Node* leaf : leavesOf(root.get()))
            place(leaf->window, leaf->area);
    }
    commit();
}

// While a window's edge is in the user's hand the others keep up with it, for
// real and without animation (Caelestia: animate_manual_resizes off).
void putLive(HWND window, const RECT& tile) {
    if (IsZoomed(window) || IsIconic(window) || (window == dragged && !drag.own))
        return;
    const RECT to = outerFor(window, tile);
    const RECT now = outerRect(window);
    if (EqualRect(&now, &to)) {
        targets.insert(window, to);
        return;
    }
    const auto before = asked.constFind(window);
    if (before != asked.constEnd() && !EqualRect(&before->rect, &now) && GetTickCount64() - before->at < 100)
        return; // still drawing the last size
    targets.insert(window, to);
    asked.insert(window, { to, GetTickCount64() });
    put(window, to);
}

// A program that puts itself elsewhere, or will not go as small as its tile, is
// seen here: what it insists on is noted and the others make way, and one that
// merely moved is sent back, a few times at most.
void enforce() {
    if (!on || dragged || animator::moving() || transition::active())
        return;
    bool again = false;
    for (auto it = targets.cbegin(); it != targets.cend(); ++it) {
        const HWND window = it.key();
        const RECT to = it.value();
        if (!IsWindow(window) || !IsWindowVisible(window) || IsIconic(window) || IsZoomed(window) || isCloaked(window)
            || IsHungAppWindow(window) || floating.contains(window))
            continue;
        const RECT now = outerRect(window);
        if (EqualRect(&now, &to))
            continue;
        const RECT frame = visibleFrame(window);
        const RECT edge = bordersOf(window);
        const LONG width = frame.right - frame.left;
        const LONG height = frame.bottom - frame.top;
        SIZE least = smallest.value(window, SIZE{});
        const bool wide = width > to.right - to.left - edge.left - edge.right + 2 && width > least.cx;
        const bool tall = height > to.bottom - to.top - edge.top - edge.bottom + 2 && height > least.cy;
        // Once sent back and still too big: that is as small as it goes.
        if ((wide || tall) && insisted.value(window) > 0) {
            if (wide)
                least.cx = width;
            if (tall)
                least.cy = height;
            smallest.insert(window, least);
            again = true;
        } else if (++insisted[window] <= 3) {
            put(window, to);
        }
    }
    if (again) {
        placeAll(current());
        if (specialShown())
            placeAll(kSpecial);
    }
}

// A window just opened is the one in use, as in Hyprland, and stays so: the
// pointer does not take the focus from it until a click, or until it has come to
// that window (followPointer). A full screen game or video is not interrupted.
void greet(HWND window) {
    const HWND front = GetForegroundWindow();
    if (front != window && manages(front) && !IsZoomed(front) && coversScreen(front))
        return;
    opened = window;
    if (front != window)
        activate(window);
}

// Shown a moment ago, and still finding its place: maximised now, it is the
// program remembering, not the user asking.
void newcomer(HWND window) {
    newcomers.insert(window, GetTickCount64());
    QTimer::singleShot(2500, qApp, [window] {
        if (GetTickCount64() - newcomers.value(window) >= 2400)
            newcomers.remove(window);
    });
    for (const int after : { 500, 900, 1600, 2400 })
        QTimer::singleShot(after, qApp, &enforce);
    if (settle)
        settle->start();
}

bool recent(HWND window) {
    const auto when = newcomers.constFind(window);
    return when != newcomers.constEnd() && GetTickCount64() - *when < kSettling;
}

// A program starting up may put itself where it last was, after being given its
// tile: sent back at once, under the pictures, it is not seen to have gone.
void settleTick() {
    bool watching = false;
    for (auto it = newcomers.cbegin(); it != newcomers.cend(); ++it) {
        const HWND window = it.key();
        if (GetTickCount64() - it.value() >= kSettling)
            continue;
        watching = true;
        const auto to = targets.constFind(window);
        if (to == targets.constEnd() || window == dragged || IsZoomed(window) || IsIconic(window)
            || IsHungAppWindow(window))
            continue;
        const RECT now = outerRect(window);
        const auto before = asked.constFind(window);
        if (!EqualRect(&now, &*to) && (before == asked.constEnd() || GetTickCount64() - before->at >= 120)) {
            asked.insert(window, { *to, GetTickCount64() });
            put(window, *to);
        }
    }
    if (!watching)
        settle->stop();
}

// A new window some programs and add-ons show cloaked while it loads. It has its
// tile all the same, as long as it does not stay that way.
bool loading(HWND window) {
    DWORD cloak = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloak, sizeof(cloak));
    return cloak == DWM_CLOAKED_APP && recent(window) && IsWindowVisible(window) && !IsIconic(window)
        && !floating.contains(window) && workspaceOf(window) == current() && classIsAllowed(window) && fits(window)
        && movable(window);
}

// Programs that remember being maximised still open into a tile.
void unmaximize(HWND window) {
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    if (!original.contains(window) && GetWindowPlacement(window, &placement))
        original.insert(window, placement.rcNormalPosition);
    showState(window, SW_RESTORE);
    QTimer::singleShot(150, qApp, &arrangeAll);
}

// ── Keeping up ──────────────────────────────────────────────────────────────

void forget(HWND window) {
    targets.remove(window);
    original.remove(window);
    smallest.remove(window);
    insisted.remove(window);
    asked.remove(window);
    floating.remove(window);
    newcomers.remove(window);
    returning.remove(window);
    quiet.remove(window);
    movability.remove(window);
    borders.remove(window);
}

void arrange(int workspace) {
    QList<HWND> present;
    for (const HWND window : windowsOn(workspace)) {
        if (tileable(window))
            present.append(window);
    }
    for (auto it = newcomers.cbegin(); it != newcomers.cend(); ++it) {
        if (workspace == current() && loading(it.key()) && !present.contains(it.key()))
            present.prepend(it.key());
    }

    // Those that left, and layouts of screens that are gone.
    for (auto it = trees.begin(); it != trees.end();) {
        if (it->first.first != workspace) {
            ++it;
            continue;
        }
        RECT area{};
        int gap = 0;
        if (!areaFor(it->first, area, gap)) {
            it = trees.erase(it);
            continue;
        }
        // One at a time: removing a leaf reshapes the tree.
        for (;;) {
            HWND gone = nullptr;
            for (Node* leaf : leavesOf(it->second.get())) {
                if (!present.contains(leaf->window))
                    gone = leaf->window;
            }
            if (!gone)
                break;
            remove(it->second, gone);
            targets.remove(gone);
        }
        ++it;
    }

    QSet<HWND> placed;
    for (auto& [key, root] : trees) {
        if (key.first != workspace)
            continue;
        for (Node* leaf : leavesOf(root.get()))
            placed.insert(leaf->window);
    }
    for (const HWND window : std::as_const(present)) {
        if (newcomers.contains(window) && IsZoomed(window))
            unmaximize(window);
    }
    // Back to front, so that the latest splits last.
    QSet<HWND> fresh;
    for (auto it = present.crbegin(); it != present.crend(); ++it) {
        const HWND window = *it;
        if (placed.contains(window))
            continue;
        if (!original.contains(window) && !IsZoomed(window))
            original.insert(window, outerRect(window));
        if (!smallest.contains(window))
            smallest.insert(window, leastOf(window));
        if (newcomers.contains(window) && !returning.contains(window))
            fresh.insert(window);
        insert({ workspace, MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) }, window);
    }
    for (const HWND window : std::as_const(fresh))
        greet(window);
    // The window in use, new ones included: the next to open splits it.
    if (const HWND front = GetForegroundWindow(); leafFor(front))
        anchor = front;

    for (auto& [key, root] : trees) {
        if (key.first != workspace || !root)
            continue;
        layout(key, root.get());
        for (Node* leaf : leavesOf(root.get())) {
            const HWND window = leaf->window;
            place(window, leaf->area, fresh.contains(window));
            // Out of the bar it went into, beside whatever else it is doing.
            if (returning.remove(window) && !IsZoomed(window))
                stowing.append({ window, leaf->area, dockFor(key.second, leaf->area), borders.value(window), false });
        }
    }
    commit();
    noteTiled();
}

void arrangeAll() {
    if (!on)
        return;
    // Not while windows are sliding between workspaces, or held.
    if (transition::active() || dragged) {
        soon->start(120);
        return;
    }
    for (const HWND window : targets.keys() + floating.values()) {
        if (!IsWindow(window))
            forget(window);
    }
    arrange(current());
    if (specialShown())
        arrange(kSpecial);
    highlight(GetForegroundWindow());
}

// A window just shown that may be one to tile, and has no tile yet.
bool arriving(HWND window) {
    if (dragged || transition::active() || targets.contains(window) || floating.contains(window) || leafFor(window)
        || GetAncestor(window, GA_ROOT) != window || GetWindow(window, GW_OWNER) || !IsWindowVisible(window)
        || IsIconic(window) || workspaceOf(window) != current() || !classIsAllowed(window))
        return false;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return (process != GetCurrentProcessId() || GetPropW(window, kAppProperty))
        && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST));
}

// A new window gets its tile as it is shown, still loading or not: it opens at
// that size while the others make room.
void welcome(HWND window) {
    claim(window);
    if (!arriving(window) || !(GetWindowLongPtrW(window, GWL_STYLE) & (WS_THICKFRAME | WS_CAPTION)))
        return;
    newcomer(window);
    if (!fits(window)) {
        // Some are shown before they have their frame or their size.
        for (const int after : { 60, 150, 300, 600 })
            QTimer::singleShot(after, qApp, &arrangeAll);
        return;
    }
    if (IsZoomed(window)) {
        unmaximize(window);
        return;
    }
    if (!(isCloaked(window) ? loading(window) : manages(window) && movable(window)))
        return;
    original.insert(window, outerRect(window));
    smallest.insert(window, leastOf(window));
    setQuiet(window, true);
    greet(window);
    const Key key{ current(), MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) };
    insert(key, window);
    layout(key, trees[key].get());
    for (Node* leaf : leavesOf(trees[key].get()))
        place(leaf->window, leaf->area, leaf->window == window);
    commit();
    noteTiled();
    highlight(GetForegroundWindow());
}

// Minimised: it shrinks away into the bar, from wherever it had got to, while
// the others close up.
void minimised(HWND window) {
    if (window == dragged)
        return;
    Key key;
    Node* leaf = leafFor(window, &key);
    if (!leaf) {
        refresh();
        return;
    }
    stowing.append({ window, leaf->area, dockFor(key.second, leaf->area), borders.value(window), true });
    remove(trees[key], window);
    targets.remove(window);
    newcomers.remove(window);
    if (anchor == window)
        anchor = nullptr;
    for (auto& [at, root] : trees) {
        if (at.first != key.first || !root)
            continue;
        layout(at, root.get());
        for (Node* other : leavesOf(root.get()))
            place(other->window, other->area);
    }
    commit();
    noteTiled();
}

// The focus follows the pointer, as in Hyprland (input.follow_mouse).
void followPointer() {
    // A window just opened has the focus until the user takes it elsewhere.
    if (opened && (GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0
                      || GetAsyncKeyState(VK_MBUTTON) < 0 || !IsWindowVisible(opened) || IsIconic(opened)
                      || workspaceOf(opened) != current()))
        opened = nullptr;
    POINT point{};
    if (!GetCursorPos(&point) || (point.x == cursor.x && point.y == cursor.y))
        return;
    cursor = point;
    if (dragged || GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0
        || GetAsyncKeyState(VK_MBUTTON) < 0)
        return;
    const HWND under = GetAncestor(WindowFromPoint(point), GA_ROOT);
    const HWND front = GetForegroundWindow();
    if (opened) {
        // Come to: from here the pointer leads again.
        if (under == opened && !recent(opened))
            opened = nullptr;
        return;
    }
    if (!under || under == front || (!targets.contains(under) && !floating.contains(under)))
        return;
    // Not from a window's own dialog, an open menu, or a panel of the shell's
    // that is being typed into.
    if (front && GetAncestor(front, GA_ROOTOWNER) == under)
        return;
    DWORD process = 0;
    GetWindowThreadProcessId(front, &process);
    if (process == GetCurrentProcessId() && (GetWindowLongPtrW(front, GWL_STYLE) & WS_CAPTION) != WS_CAPTION)
        return;
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    if (GetGUIThreadInfo(0, &info)
        && (info.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE)))
        return;
    activate(under);
}

// ── Dragging ────────────────────────────────────────────────────────────────

long distance(const RECT& area, POINT point) {
    const long dx = std::max({ area.left - point.x, point.x - area.right, 0L });
    const long dy = std::max({ area.top - point.y, point.y - area.bottom, 0L });
    return dx * dx + dy * dy;
}

// The layouts as they were, with the dragged window taken to `slot`.
void rearrange(const Slot& slot) {
    for (auto it = trees.begin(); it != trees.end();)
        it = it->first.first == drag.home.first ? trees.erase(it) : std::next(it);
    for (const auto& [key, root] : drag.before)
        trees[key] = clone(root.get());
    if (slot.back)
        return;
    remove(trees[drag.home], dragged);
    auto& root = trees[{ drag.home.first, slot.screen }];
    if (!root) {
        root = std::make_unique<Node>();
        root->window = dragged;
        return;
    }
    for (Node* leaf : leavesOf(root.get())) {
        if (leaf->window == slot.target) {
            split(leaf, dragged, slot.sideBySide, slot.first);
            return;
        }
    }
}

// As Hyprland's dwindle: the window under the pointer gives up the half the
// pointer is on. Worked out from the layout without the dragged window, which is
// the one on screen while it is held.
Slot slotAt(POINT pointer) {
    Slot slot;
    slot.screen = MonitorFromPoint(pointer, MONITOR_DEFAULTTONEAREST);
    if (slot.screen == drag.home.second && PtInRect(&drag.origin, pointer))
        return slot; // back where it came from
    slot.back = false;
    const Key key{ drag.home.first, slot.screen };
    const auto found = drag.before.find(key);
    std::unique_ptr<Node> others = found == drag.before.end() ? nullptr : clone(found->second.get());
    if (others)
        remove(others, dragged);
    if (!others)
        return slot; // an empty screen
    layout(key, others.get());
    Node* under = nullptr;
    for (Node* leaf : leavesOf(others.get())) {
        if (!under || distance(leaf->area, pointer) < distance(under->area, pointer))
            under = leaf;
    }
    slot.target = under->window;
    slot.sideBySide = wider(under->area);
    slot.first = slot.sideBySide ? pointer.x < (under->area.left + under->area.right) / 2
                                 : pointer.y < (under->area.top + under->area.bottom) / 2;
    return slot;
}

// Out of the layout while it is in the hand, as Hyprland floats a tile being
// dragged: the others have its room at once.
void lift() {
    drag.lifted = true;
    // Above the pictures of the others moving.
    SetWindowPos(dragged, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    remove(trees[drag.home], dragged);
    targets.remove(dragged);
    placeAll(drag.home.first);
}

void lower() {
    if (!drag.lifted || !IsWindow(dragged))
        return;
    drag.lifted = false;
    // Waited for, unless hung: a window still on top would not be tiled.
    SetWindowPos(dragged, HWND_NOTOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (IsHungAppWindow(dragged) ? SWP_ASYNCWINDOWPOS : 0));
}

// Each edge of a window is the edge of some split above it: that split goes to
// where the edge is wanted. The screen's own edges have none and stay put.
void moveSplit(const Key& key, Node* leaf, bool sideBySide, bool farEdge, LONG edge) {
    const int gap = scaled(key.second, kGapInside);
    for (Node* node = leaf; node->parent; node = node->parent) {
        Node* parent = node->parent;
        if (parent->sideBySide != sideBySide || (parent->a.get() == node) != farEdge)
            continue;
        const LONG start = sideBySide ? parent->area.left : parent->area.top;
        const LONG length = (sideBySide ? parent->area.right : parent->area.bottom) - start - gap;
        if (length > 0)
            parent->ratio = std::clamp(double(edge - start - (farEdge ? 0 : gap)) / length, 0.1, 0.9);
        layout(key, trees[key].get());
        return;
    }
}

// The neighbours go with a split as it moves, for real and without animation.
void keepUp() {
    for (auto& [at, tree] : trees) {
        if (at.first != drag.home.first || !tree)
            continue;
        layout(at, tree.get());
        for (Node* other : leavesOf(tree.get()))
            putLive(other->window, other->area);
    }
}

// A resize done here: the edges in the hand follow the pointer.
void stretch(POINT pointer) {
    Key key;
    Node* leaf = leafFor(dragged, &key);
    if (!leaf)
        return;
    const long dx = pointer.x - drag.grab.x;
    const long dy = pointer.y - drag.grab.y;
    if (drag.edges & kRight)
        moveSplit(key, leaf, true, true, drag.origin.right + dx);
    if (drag.edges & kLeft)
        moveSplit(key, leaf, true, false, drag.origin.left + dx);
    if (drag.edges & kBottom)
        moveSplit(key, leaf, false, true, drag.origin.bottom + dy);
    if (drag.edges & kTop)
        moveSplit(key, leaf, false, false, drag.origin.top + dy);
    keepUp();
}

// A resize Windows is doing itself, when the frame could not be asked what was
// in the hand: the splits follow the window.
void follow() {
    Key key;
    Node* leaf = leafFor(dragged, &key);
    if (!leaf)
        return;
    const RECT frame = visibleFrame(dragged);
    if (std::abs(frame.right - leaf->area.right) > 2)
        moveSplit(key, leaf, true, true, frame.right);
    if (std::abs(frame.left - leaf->area.left) > 2)
        moveSplit(key, leaf, true, false, frame.left);
    if (std::abs(frame.bottom - leaf->area.bottom) > 2)
        moveSplit(key, leaf, false, true, frame.bottom);
    if (std::abs(frame.top - leaf->area.top) > 2)
        moveSplit(key, leaf, false, false, frame.top);
    keepUp();
}

void finishDrag(POINT pointer) {
    dragTicker->stop();
    const HWND window = dragged;
    if (drag.own && drag.hold == Hold::Resize) {
        stretch(pointer);
    } else if (drag.hold == Hold::Resize) {
        follow();
    } else if (drag.hold == Hold::Move) {
        // Not moved, or put back by Escape: everything as it was.
        const RECT now = outerRect(window);
        rearrange(!drag.external && !drag.own && EqualRect(&now, &drag.start) ? Slot{} : slotAt(pointer));
    }
    lower();
    dragged = nullptr;
    drag = Drag{};
    targets.remove(window); // wherever it was left, it goes to a tile again
    anchor = window;
    arrangeAll();
    raiseFloating(); // it was held above them while carried
}

// The button a drag is made with, wherever the mouse's buttons are set.
bool buttonHeld() {
    return GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) < 0;
}

void dragTick() {
    if (!dragged || !IsWindow(dragged)) {
        dragTicker->stop();
        dragged = nullptr;
        drag = Drag{};
        refresh();
        return;
    }
    POINT pointer{};
    GetCursorPos(&pointer);
    // Held still and let go again: Windows never began a move to end.
    if (!drag.own && !drag.external && !drag.native && !buttonHeld()) {
        finishDrag(pointer);
        return;
    }
    if (drag.own) {
        // Windows' own loop was called off, so the release is watched for here.
        if (!drag.external && !buttonHeld()) {
            finishDrag(pointer);
        } else if (drag.hold == Hold::Resize) {
            stretch(pointer);
        } else {
            if (!drag.lifted)
                lift();
            SetWindowPos(dragged, nullptr, drag.start.left + pointer.x - drag.grab.x,
                drag.start.top + pointer.y - drag.grab.y, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        }
        return;
    }
    if (drag.hold == Hold::Undecided) {
        const RECT now = outerRect(dragged);
        if (std::abs((now.right - now.left) - (drag.start.right - drag.start.left)) > 3
            || std::abs((now.bottom - now.top) - (drag.start.bottom - drag.start.top)) > 3)
            drag.hold = Hold::Resize;
        else if (std::abs(now.left - drag.start.left) > 8 || std::abs(now.top - drag.start.top) > 8)
            drag.hold = Hold::Move;
        else
            return;
    }
    if (drag.hold == Hold::Resize)
        follow();
    else if (!drag.lifted
        && (GetTickCount64() - drag.since >= kHoldTime || std::abs(pointer.x - drag.grab.x) > kHoldDistance
            || std::abs(pointer.y - drag.grab.y) > kHoldDistance))
        lift();
}

// What of a window the pointer is on: HTCAPTION, an edge, and so on.
DWORD_PTR hitTest(HWND window, POINT point) {
    DWORD_PTR hit = HTNOWHERE;
    SendMessageTimeoutW(window, WM_NCHITTEST, 0, MAKELPARAM(point.x, point.y), SMTO_ABORTIFHUNG, 50, &hit);
    return hit;
}

// Whether another tile is drawn by the same thread as this one.
bool sharesThread(HWND window) {
    const DWORD thread = GetWindowThreadProcessId(window, nullptr);
    for (auto it = targets.cbegin(); it != targets.cend(); ++it) {
        if (it.key() != window && GetWindowThreadProcessId(it.key(), nullptr) == thread)
            return true;
    }
    return false;
}

// Windows begins a move only once the pointer moves, so a title bar held still
// is seen here.
void watchPress() {
    if (!buttonHeld()) {
        // Clicking the tile already in use lifts it over the floating windows,
        // and Windows tells nobody.
        if (press.onTile && !dragged)
            raiseFloating();
        press = {};
        return;
    }
    if (dragged)
        return;
    POINT point{};
    GetCursorPos(&point);
    if (!press.since) {
        press.since = GetTickCount64();
        press.at = point;
        const HWND under = GetAncestor(WindowFromPoint(point), GA_ROOT);
        press.onTile = under && targets.contains(under);
        if (press.onTile && hitTest(under, point) == HTCAPTION)
            press.window = under;
        return;
    }
    if (!press.window)
        return;
    if (std::abs(point.x - press.at.x) > kHoldDistance || std::abs(point.y - press.at.y) > kHoldDistance) {
        press.window = nullptr; // a move, which Windows reports itself
    } else if (GetTickCount64() - press.since >= kHoldTime) {
        const HWND window = std::exchange(press.window, nullptr);
        dragStarted(window);
        if (dragged != window)
            return;
        drag.since = press.since;
        // While Windows waits for a drag, the program draws nothing: a second
        // window of its own would fill the screen unpainted. So the wait is
        // called off, and the window carried from here.
        if (sharesThread(window)) {
            drag.own = true;
            SendNotifyMessageW(window, WM_CANCELMODE, 0, 0);
        }
    }
}

int edgesFor(DWORD_PTR hit) {
    switch (hit) {
    case HTLEFT:
        return kLeft;
    case HTRIGHT:
        return kRight;
    case HTTOP:
        return kTop;
    case HTBOTTOM:
        return kBottom;
    case HTTOPLEFT:
        return kTop | kLeft;
    case HTTOPRIGHT:
        return kTop | kRight;
    case HTBOTTOMLEFT:
        return kBottom | kLeft;
    case HTBOTTOMRIGHT:
    case HTGROWBOX:
        return kBottom | kRight;
    default:
        return 0;
    }
}

void CALLBACK onEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!on || !window || object != OBJID_WINDOW || child != CHILDID_SELF
        || (event != EVENT_OBJECT_DESTROY && GetAncestor(window, GA_ROOT) != window))
        return;
    // Of the shell's own windows only the app ones (Settings) concern the tiles.
    DWORD process = 0;
    if (GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId()
        && !GetPropW(window, kAppProperty))
        return;
    switch (event) {
    case EVENT_SYSTEM_FOREGROUND:
        if (leafFor(window)) {
            anchor = window;
            raiseFloating();
        }
        highlight(window);
        refresh();
        break;
    case EVENT_SYSTEM_MOVESIZESTART:
        if (window != dragged)
            dragStarted(window);
        if (window == dragged)
            drag.native = true;
        break;
    case EVENT_SYSTEM_MOVESIZEEND: {
        if (drag.own)
            break; // the one we called off
        POINT pointer{};
        GetCursorPos(&pointer);
        dragEnded(window, pointer);
        break;
    }
    case EVENT_SYSTEM_MINIMIZESTART:
        minimised(window);
        break;
    case EVENT_SYSTEM_MINIMIZEEND:
        // Back again, out of the bar it went into.
        if (quiet.contains(window))
            returning.insert(window);
        newcomer(window);
        arrangeAll();
        if (leafFor(GetForegroundWindow()))
            raiseFloating(); // it had the focus before it had its tile back
        refresh();
        break;
    case EVENT_OBJECT_SHOW:
        welcome(window);
        refresh();
        break;
    case EVENT_OBJECT_UNCLOAKED: // a Store app reopened is only uncloaked
        claim(window);
        if (window == opened && GetForegroundWindow() != window)
            activate(window); // it could not take the focus while cloaked
        if (arriving(window)) {
            if (!newcomers.contains(window))
                newcomer(window);
            arrangeAll(); // at once: it is on screen now
        }
        refresh();
        break;
    default:
        refresh();
    }
}

void begin() {
    soon = new QTimer(qApp);
    soon->setSingleShot(true);
    QObject::connect(soon, &QTimer::timeout, qApp, &arrangeAll);
    safety = new QTimer(qApp);
    safety->setInterval(700);
    QObject::connect(safety, &QTimer::timeout, qApp, [] {
        arrangeAll();
        enforce();
    });
    safety->start();
    dragTicker = new QTimer(qApp);
    dragTicker->setTimerType(Qt::PreciseTimer);
    dragTicker->setInterval(7);
    QObject::connect(dragTicker, &QTimer::timeout, qApp, &dragTick);
    settle = new QTimer(qApp);
    settle->setInterval(30);
    QObject::connect(settle, &QTimer::timeout, qApp, &settleTick);
    pointerTicker = new QTimer(qApp);
    pointerTicker->setInterval(30);
    QObject::connect(pointerTicker, &QTimer::timeout, qApp, [] {
        watchPress();
        followPointer();
    });
    GetCursorPos(&cursor);
    pointerTicker->start();

    constexpr DWORD flags = WINEVENT_OUTOFCONTEXT; // the shell's Settings window too
    hooks[0] = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, &onEvent, 0, 0, flags);
    hooks[1] = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, &onEvent, 0, 0, flags);
    hooks[2] = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, nullptr, &onEvent, 0, 0, flags);
    hooks[3] = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE, nullptr, &onEvent, 0, 0, flags);
    // A new window can be shown still cloaked, and so not yet one to manage.
    hooks[4] = SetWinEventHook(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED, nullptr, &onEvent, 0, 0, flags);

    // Windows' own snapping would fight the tiles. Not written to the registry:
    // signing out brings it back whatever happens to us.
    if (SystemParametersInfoW(SPI_GETWINARRANGING, 0, &arranging, 0) && arranging)
        SystemParametersInfoW(SPI_SETWINARRANGING, FALSE, nullptr, 0);
}
} // namespace

bool enabled() {
    return on;
}

void restrictTo(const wchar_t* windowClass) {
    onlyClass = windowClass;
}

void stop() {
    if (!on)
        return;
    on = false;
    for (auto& hook : hooks) {
        if (hook)
            UnhookWinEvent(hook);
        hook = nullptr;
    }
    delete soon;
    delete safety;
    delete dragTicker;
    delete pointerTicker;
    delete settle;
    soon = safety = dragTicker = pointerTicker = settle = nullptr;
    animator::stop();
    lower();
    for (auto it = painted.cbegin(); it != painted.cend(); ++it)
        setBorder(it.key(), kSystemColour);
    painted.clear();
    active = dragged = anchor = opened = nullptr;
    drag = Drag{};
    press = {};
    queued.clear();
    targets.clear();
    smallest.clear();
    insisted.clear();
    asked.clear();
    trees.clear();
    floating.clear();
    newcomers.clear();
    returning.clear();
    movability.clear();
    borders.clear();
    stowing.clear();
    for (const HWND window : QSet<HWND>(quiet))
        setQuiet(window, false);
    noteTiled();
    if (arranging)
        SystemParametersInfoW(SPI_SETWINARRANGING, TRUE, reinterpret_cast<PVOID>(TRUE), 0);
}

void setEnabled(bool enable) {
    if (enable == on) {
        if (enable)
            refresh();
        return;
    }
    if (enable) {
        on = true;
        begin();
        anchor = GetForegroundWindow();
        refresh();
        return;
    }
    const QHash<HWND, RECT> before = std::exchange(original, {});
    const QList<HWND> tiled = targets.keys();
    stop();
    for (const HWND window : tiled) {
        const auto rect = before.constFind(window);
        if (rect != before.constEnd() && IsWindow(window) && !IsZoomed(window) && !IsIconic(window))
            SetWindowPos(window, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top,
                SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
}

void refresh() {
    if (on && soon && !soon->isActive())
        soon->start(30);
}

void swap(HWND window, int dx, int dy) {
    Key key;
    Node* from = on ? leafFor(window, &key) : nullptr;
    if (!from)
        return;
    const auto centre = [](const RECT& r) { return POINT{ (r.left + r.right) / 2, (r.top + r.bottom) / 2 }; };
    const POINT origin = centre(from->area);
    Node* best = nullptr;
    long bestScore = LONG_MAX;
    for (auto& [at, root] : trees) {
        if (at.first != key.first)
            continue;
        for (Node* other : leavesOf(root.get())) {
            const POINT there = centre(other->area);
            const long along = (there.x - origin.x) * dx + (there.y - origin.y) * dy;
            const long across = std::abs((there.x - origin.x) * dy + (there.y - origin.y) * dx);
            if (other != from && along > 0 && along + 2 * across < bestScore) {
                bestScore = along + 2 * across;
                best = other;
            }
        }
    }
    if (best) {
        std::swap(from->window, best->window);
    } else {
        // Over the edge, to the screen beyond.
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        GetMonitorInfoW(key.second, &info);
        const POINT beyond{ dx > 0 ? info.rcMonitor.right + 8 : dx < 0 ? info.rcMonitor.left - 8 : origin.x,
            dy > 0 ? info.rcMonitor.bottom + 8 : dy < 0 ? info.rcMonitor.top - 8 : origin.y };
        const HMONITOR screen = MonitorFromPoint(beyond, MONITOR_DEFAULTTONULL);
        if (!screen || screen == key.second)
            return;
        remove(trees[key], window);
        insert({ key.first, screen }, window);
    }
    anchor = window;
    arrangeAll();
}

void toggleFloating(HWND window) {
    if (!on || !allowed(window))
        return;
    if (floating.remove(window)) {
        anchor = nullptr;
        arrangeAll();
        return;
    }
    Key key;
    if (!leafFor(window, &key))
        return;
    floating.insert(window);
    remove(trees[key], window);
    targets.remove(window);
    setQuiet(window, false);
    // Back to its own size, in the middle of the screen, in front.
    RECT area{};
    int gap = 0;
    if (areaFor(key, area, gap) && !IsZoomed(window)) {
        const RECT before = original.value(window, outerRect(window));
        const LONG width = std::min<LONG>(before.right - before.left, (area.right - area.left) * 4 / 5);
        const LONG height = std::min<LONG>(before.bottom - before.top, (area.bottom - area.top) * 4 / 5);
        const LONG left = (area.left + area.right - width) / 2;
        const LONG top = (area.top + area.bottom - height) / 2;
        const RECT centred{ left, top, left + width, top + height };
        animator::play({ { window, visibleFrame(window), centred, false } }, {}, nullptr);
        put(window, outerFor(window, centred));
        SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
    arrangeAll();
}

void toggleSplit(HWND window) {
    Node* leaf = on ? leafFor(window) : nullptr;
    if (!leaf || !leaf->parent)
        return;
    leaf->parent->sideBySide = !leaf->parent->sideBySide;
    arrangeAll();
}

void resize(HWND window, int dx, int dy) {
    Node* leaf = on ? leafFor(window) : nullptr;
    // The nearest split along that way takes the step.
    for (Node* node = leaf; node && node->parent; node = node->parent) {
        Node* parent = node->parent;
        if (parent->sideBySide != (dx != 0))
            continue;
        const int step = (dx ? dx : dy) * (parent->a.get() == node ? 1 : -1);
        parent->ratio = std::clamp(parent->ratio + step * kResizeStep, 0.1, 0.9);
        arrangeAll();
        return;
    }
}

bool tiled(HWND window) {
    const std::lock_guard guard(tiledLock);
    return on && tiledNow.contains(window);
}

bool floats(HWND window) {
    return on && floating.contains(window);
}

void dragStarted(HWND window, Grip grip) {
    if (!on || dragged)
        return;
    Key key;
    Node* leaf = leafFor(window, &key);
    if (!leaf)
        return;
    drag = Drag{};
    drag.home = key;
    drag.start = outerRect(window);
    drag.origin = leaf->area;
    drag.since = GetTickCount64();
    drag.external = grip != Grip::Frame;
    GetCursorPos(&drag.grab);
    if (grip == Grip::Resize) {
        // With Win held: the corner nearest the pointer.
        drag.hold = Hold::Resize;
        drag.own = true;
        drag.edges = (drag.grab.x < (drag.start.left + drag.start.right) / 2 ? kLeft : kRight)
            | (drag.grab.y < (drag.start.top + drag.start.bottom) / 2 ? kTop : kBottom);
    } else if (grip == Grip::Move || IsZoomed(window)) {
        // Being dragged out of being maximised is a move, though the size changes.
        drag.hold = Hold::Move;
    } else {
        // What the pointer is on says what the frame is about to do.
        const DWORD_PTR hit = hitTest(window, drag.grab);
        if (hit == HTCAPTION) {
            drag.hold = Hold::Move;
        } else if (const int edges = edgesFor(hit)) {
            // Windows would drag any edge anywhere. A tile's can only go where
            // tiles meet, so its resize is called off and done here.
            drag.hold = Hold::Resize;
            drag.own = true;
            drag.edges = edges;
            SendNotifyMessageW(window, WM_CANCELMODE, 0, 0);
        }
    }
    if (drag.own)
        animator::finish();
    for (const auto& [at, root] : trees) {
        if (at.first == key.first)
            drag.before[at] = clone(root.get());
    }
    dragged = window;
    asked.clear();
    dragTicker->start();
}

void dragEnded(HWND window, POINT pointer) {
    if (window == dragged)
        finishDrag(pointer);
}
} // namespace wm::tiling
