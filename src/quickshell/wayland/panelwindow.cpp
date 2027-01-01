#include "panelwindow.hpp"

#include <qcoreapplication.h>
#include <qcursor.h>
#include <qguiapplication.h>
#include <qhash.h>
#include <qscreen.h>
#include <qwindow.h>

#include <windows.h>
#include <shellapi.h>
#include <windowsx.h>
#include <dwmapi.h>

#include "../explorer.hpp"
#include "wm/handover.hpp"
#include "wm/wm.hpp"

namespace qs::shim {

using Qt::StringLiterals::operator""_s;

namespace {

// Message the shell posts to an appbar's window (ABN_* notifications).
constexpr UINT kAppBarMessage = WM_APP + 0x4A;

// Windows may reach this many pixels under our border. Two reasons, both seen
// as a thin pale line beside it: the border's inner edge is anti-aliased, so a
// window that only meets it lets the wallpaper show through that last pixel;
// and programs built on Chromium (browsers, Discord, VS Code...) leave two
// pixels of a maximised window undrawn on an edge where Explorer has an
// auto-hiding taskbar, hidden or not.
constexpr LONG kBorderOverlap = 2;

} // namespace

// ── WlrLayershell (attached) ─────────────────────────────────────────────────

WlrLayershell::WlrLayershell(QObject* attachedTo)
    : QObject(attachedTo)
    , m_attachedTo(attachedTo) {}

WlrLayershell* WlrLayershell::qmlAttachedProperties(QObject* object) {
    return new WlrLayershell(object);
}

PanelWindow* WlrLayershell::window() const {
    return qobject_cast<PanelWindow*>(m_attachedTo);
}

void WlrLayershell::setNamespaceName(const QString& value) {
    if (m_namespace == value)
        return;
    m_namespace = value;
    // The window title is the closest thing to a layer-shell namespace.
    if (auto* w = window())
        w->setTitle(value);
    emit namespaceNameChanged();
}

WlrLayer::Enum WlrLayershell::layer() const {
    if (auto* w = window())
        return w->layer();
    return WlrLayer::Top;
}

void WlrLayershell::setLayer(WlrLayer::Enum value) {
    if (auto* w = window())
        w->setLayer(value);
    emit layerChanged();
}

WlrKeyboardFocus::Enum WlrLayershell::keyboardFocus() const {
    if (auto* w = window())
        return w->keyboardFocus();
    return WlrKeyboardFocus::None;
}

void WlrLayershell::setKeyboardFocus(WlrKeyboardFocus::Enum value) {
    if (auto* w = window())
        w->setKeyboardFocus(value);
    emit keyboardFocusChanged();
}

ExclusionMode::Enum WlrLayershell::exclusionMode() const {
    if (auto* w = window())
        return w->exclusionMode();
    return ExclusionMode::Auto;
}

void WlrLayershell::setExclusionMode(ExclusionMode::Enum value) {
    if (auto* w = window())
        w->setExclusionMode(value);
    emit exclusionModeChanged();
}

int WlrLayershell::exclusiveZone() const {
    if (auto* w = window())
        return w->exclusiveZone();
    return -1;
}

void WlrLayershell::setExclusiveZone(int value) {
    if (auto* w = window())
        w->setExclusiveZone(value);
    emit exclusiveZoneChanged();
}

// ── PanelWindow ──────────────────────────────────────────────────────────────

namespace {

// The screen without the Windows taskbar. Not QScreen::availableGeometry():
// that also loses the space this shell reserves for itself.
QRect areaWithoutTaskbar(QScreen* screen) {
    const QRect area = screen->geometry();
    APPBARDATA state{};
    state.cbSize = sizeof(state);
    if (SHAppBarMessage(ABM_GETSTATE, &state) & ABS_AUTOHIDE)
        return area;

    QRect usable = area;
    const qreal scale = screen->devicePixelRatio();
    for (const wchar_t* className : { L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd" }) {
        for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, className, nullptr));) {
            RECT rect{};
            MONITORINFO monitor{};
            monitor.cbSize = sizeof(monitor);
            if (!IsWindowVisible(bar) || !GetWindowRect(bar, &rect)
                || !GetMonitorInfoW(MonitorFromWindow(bar, MONITOR_DEFAULTTONEAREST), &monitor))
                continue;
            // Win32 reports physical pixels; a screen's origin is the same in both.
            if (QPoint(monitor.rcMonitor.left, monitor.rcMonitor.top) != area.topLeft())
                continue;
            const int width = qRound((rect.right - rect.left) / scale);
            const int height = qRound((rect.bottom - rect.top) / scale);
            if (width >= height) { // along the top or the bottom
                if (rect.top <= monitor.rcMonitor.top)
                    usable.setTop(area.top() + height);
                else
                    usable.setBottom(area.bottom() - height);
            } else if (rect.left <= monitor.rcMonitor.left) {
                usable.setLeft(area.left() + width);
            } else {
                usable.setRight(area.right() - width);
            }
        }
    }
    return usable;
}

} // namespace

QRect PanelWindow::layoutArea(QScreen* screen) const {
    // The wallpaper belongs behind the taskbar; panels do not. The desktop's
    // widgets and menu are placed on the whole screen, so that nothing moves
    // when the widgets come to the front to be edited.
    if (title() == u"caelestia-widgets"_s || title() == u"caelestia-desktopmenu"_s)
        return screen->geometry();
    return m_layer >= WlrLayer::Top ? areaWithoutTaskbar(screen) : screen->geometry();
}

PanelWindow::PanelWindow(QWindow* parent)
    : QsWindow(parent)
    , m_anchors(new PanelWindowAnchors(this))
    , m_margins(new PanelWindowMargins(this)) {
    // No title bar, hidden from the taskbar/Alt-Tab, and never stealing focus
    // unless a panel asks for it (WlrKeyboardFocus).
    setFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setColor(Qt::transparent);

    connect(m_anchors, &PanelWindowAnchors::changed, this, &PanelWindow::updateGeometry);
    connect(m_margins, &PanelWindowMargins::changed, this, &PanelWindow::updateGeometry);
    connect(this, &QWindow::widthChanged, this, &PanelWindow::updateGeometry);
    connect(this, &QWindow::heightChanged, this, &PanelWindow::updateGeometry);
    connect(this, &QWindow::screenChanged, this, [this] { updateGeometry(); });

    // A panel without this flag holds the keyboard, or has been lent it.
    static const bool watching = [] {
        wm::handover::setStillWanted([] {
            const auto windows = QGuiApplication::allWindows();
            return std::any_of(windows.cbegin(), windows.cend(), [](QWindow* window) {
                return window->isVisible() && qobject_cast<PanelWindow*>(window)
                    && !window->flags().testFlag(Qt::WindowDoesNotAcceptFocus);
            });
        });
        return true;
    }();
    Q_UNUSED(watching)

    // A window first shown opaque has no alpha to turn see-through with, which
    // the background needs when the Windows wallpaper is switched on: make a
    // new one.
    connect(this, &QQuickWindow::colorChanged, this, [this](const QColor& color) {
        if (color.alpha() != 0 || title() != u"caelestia-background"_s || !handle())
            return;
        QTimer::singleShot(0, this, [this] {
            if (!isVisible())
                return;
            hide();
            destroy();
            show();
        });
    });

    m_pollTimer.setInterval(16); // about a frame: a click can follow the pointer closely
    connect(&m_pollTimer, &QTimer::timeout, this, &PanelWindow::poll);
    m_pollTimer.start();
}

PanelWindow::~PanelWindow() {
    releaseAppBar();
}

QString PanelWindow::name() const {
    return m_name;
}

void PanelWindow::setName(const QString& name) {
    if (m_name == name)
        return;
    m_name = name;
    setTitle(u"caelestia-"_s + name);
    emit nameChanged();
}

PanelWindowAnchors* PanelWindow::anchors() const {
    return m_anchors;
}

PanelWindowMargins* PanelWindow::margins() const {
    return m_margins;
}

int PanelWindow::exclusiveZone() const {
    return m_exclusiveZone;
}

void PanelWindow::setExclusiveZone(int zone) {
    if (m_exclusiveZone == zone)
        return;
    m_exclusiveZone = zone;
    emit exclusiveZoneChanged();
    updateAppBar();
}

ExclusionMode::Enum PanelWindow::exclusionMode() const {
    return m_exclusionMode;
}

void PanelWindow::setExclusionMode(ExclusionMode::Enum mode) {
    if (m_exclusionMode == mode)
        return;
    m_exclusionMode = mode;
    emit exclusionModeChanged();
    updateAppBar();
}

Region* PanelWindow::mask() const {
    return m_mask;
}

void PanelWindow::setMask(Region* mask) {
    if (m_mask == mask)
        return;
    m_mask = mask;
    emit maskChanged();
    updateClickThrough();
}

WlrLayer::Enum PanelWindow::layer() const {
    return m_layer;
}

void PanelWindow::setLayer(WlrLayer::Enum value) {
    if (m_layer == value)
        return;
    m_layer = value;
    const bool onTop = value >= WlrLayer::Top;
    setFlag(Qt::WindowStaysOnTopHint, onTop);
    // The widgets are kept in place by hand: see keepOnDesktop().
    setFlag(Qt::WindowStaysOnBottomHint, !onTop && title() != u"caelestia-widgets"_s);
    updateGeometry();
    keepOnDesktop(true);
    emit layerChanged();
}

WlrKeyboardFocus::Enum PanelWindow::keyboardFocus() const {
    return m_keyboardFocus;
}

void PanelWindow::setKeyboardFocus(WlrKeyboardFocus::Enum value) {
    if (m_keyboardFocus == value)
        return;
    m_keyboardFocus = value;
    if (value != WlrKeyboardFocus::None)
        wm::handover::borrow();
    // Qt refuses to activate a window carrying this flag, whatever its Win32
    // style says.
    setFlag(Qt::WindowDoesNotAcceptFocus, value == WlrKeyboardFocus::None);
    applyWindowStyles();
    updateGeometry(); // before it is focused, not a poll later
    if (value == WlrKeyboardFocus::Exclusive && isVisible())
        requestActivate();
    else if (value == WlrKeyboardFocus::None)
        wm::handover::giveBack();
    emit keyboardFocusChanged();
}

void PanelWindow::stackOnTop() {
    if (isVisible() && m_layer >= WlrLayer::Top)
        SetWindowPos(reinterpret_cast<HWND>(winId()), HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool PanelWindow::aboveWindows() const {
    return m_aboveWindows;
}

void PanelWindow::setAboveWindows(bool value) {
    if (m_aboveWindows == value)
        return;
    m_aboveWindows = value;
    setFlag(Qt::WindowStaysOnTopHint, value);
    emit aboveWindowsChanged();
}

bool PanelWindow::focusable() const {
    return m_keyboardFocus != WlrKeyboardFocus::None;
}

void PanelWindow::setFocusable(bool value) {
    setKeyboardFocus(value ? WlrKeyboardFocus::OnDemand : WlrKeyboardFocus::None);
    emit focusableChanged();
}

bool PanelWindow::clickThrough() const {
    return m_clickThrough;
}

bool PanelWindow::hitTest(const QPointF& windowPoint) const {
    if (!m_mask)
        return true;
    return m_mask->accepts(size(), windowPoint);
}

void PanelWindow::updateGeometry() {
    // QQuickWindowQmlImpl redeclares `screen` as a QML-facing QObject*; the
    // windowing one is QWindow::screen().
    QScreen* target = QWindow::screen();
    if (!target)
        target = QGuiApplication::primaryScreen();
    if (!target)
        return;

    const QRect area = layoutArea(target);
    const bool top = m_anchors->top();
    const bool bottom = m_anchors->bottom();
    const bool left = m_anchors->left();
    const bool right = m_anchors->right();

    // The screen edge this window reserves space on, if any.
    m_appBarEdge = top && !bottom ? ABE_TOP
        : bottom && !top           ? ABE_BOTTOM
        : left && !right           ? ABE_LEFT
        : right && !left           ? ABE_RIGHT
                                   : -1;

    // Axes not stretched between two edges take the implicit size; an axis
    // with no anchor at all is centred, as layer-shell does.
    QRect targetRect = geometry();
    // No implicit size means as small as a window can be, not Qt's default 160.
    if (!(left && right))
        targetRect.setWidth(qMax(1, implicitWidth()));
    if (!(top && bottom))
        targetRect.setHeight(qMax(1, implicitHeight()));
    if (!left && !right)
        targetRect.moveLeft(area.left() + (area.width() - targetRect.width()) / 2);
    if (!top && !bottom)
        targetRect.moveTop(area.top() + (area.height() - targetRect.height()) / 2);

    if (left && right) {
        targetRect.moveLeft(area.left() + m_margins->left());
        targetRect.setWidth(qMax(1, area.width() - m_margins->left() - m_margins->right()));
    } else if (left) {
        targetRect.moveLeft(area.left() + m_margins->left());
    } else if (right) {
        targetRect.moveLeft(area.right() - m_margins->right() - targetRect.width() + 1);
    }

    if (top && bottom) {
        targetRect.moveTop(area.top() + m_margins->top());
        targetRect.setHeight(qMax(1, area.height() - m_margins->top() - m_margins->bottom()));
    } else if (top) {
        targetRect.moveTop(area.top() + m_margins->top());
    } else if (bottom) {
        targetRect.moveTop(area.bottom() - m_margins->bottom() - targetRect.height() + 1);
    }

    // Wallpaper Engine stops playing under a focused window as big as the
    // screen (the launcher would freeze the wallpaper), so one that takes the
    // keyboard gives up its last column. Just moving it is not enough.
    m_holdsKeyboard = holdsKeyboard();
    if (m_holdsKeyboard && targetRect == area)
        targetRect.setWidth(area.width() - 1);

    if (targetRect != geometry())
        setGeometry(targetRect);
    m_lastScreenGeometry = area;
    updateAppBar();
}

bool PanelWindow::holdsKeyboard() const {
    if (!flags().testFlag(Qt::WindowDoesNotAcceptFocus))
        return true;
    return handle() && GetForegroundWindow() == reinterpret_cast<HWND>(winId());
}

void PanelWindow::applyImplicitSize() {
    updateGeometry();
}

void PanelWindow::updateClickThrough() {
    if (!isVisible())
        return;
    // A see-through background window means the Windows wallpaper (or Wallpaper
    // Engine) is showing: the desktop underneath has to stay clickable.
    const bool overDesktop = title() == u"caelestia-background"_s && color().alpha() == 0;
    if (!m_mask && !overDesktop && !m_clickThrough)
        return;
    const bool through = overDesktop || !hitTest(QPointF(mapFromGlobal(QCursor::pos())));
    if (through == m_clickThrough)
        return;
    m_clickThrough = through;
    applyWindowStyles();
    emit clickThroughChanged();
}

void PanelWindow::applyWindowStyles() {
    if (!isVisible())
        return;
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd)
        return;

    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    LONG_PTR wanted = style | WS_EX_TOOLWINDOW | WS_EX_LAYERED;
    // WS_EX_NOACTIVATE: clicks reach the window without pulling focus from the
    // user's app. WS_EX_TRANSPARENT (with layered): hit-testing passes through.
    if (m_keyboardFocus == WlrKeyboardFocus::None)
        wanted |= WS_EX_NOACTIVATE;
    else
        wanted &= ~static_cast<LONG_PTR>(WS_EX_NOACTIVATE);
    if (m_clickThrough)
        wanted |= WS_EX_TRANSPARENT;
    else
        wanted &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);

    if (wanted == style)
        return;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, wanted);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// The background lives inside the desktop, over Windows' wallpaper (Wallpaper
// Engine's included) and under the icons, so that nothing it draws covers an
// icon: the shell's own picture or, see-through, only what it adds to Windows'.
void PanelWindow::placeOnDesktop() {
    if (!handle() || title() != u"caelestia-background"_s)
        return;
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!IsWindow(hwnd)) { // Explorer restarted and took its desktop, with us in it
        hide();
        destroy();
        show();
        return;
    }
    const HWND desktop = FindWindowW(L"Progman", nullptr);
    const HWND icons = desktop ? FindWindowExW(desktop, nullptr, L"SHELLDLL_DefView", nullptr) : nullptr;
    const bool wanted = icons != nullptr;
    const bool inside = desktop && GetAncestor(hwnd, GA_PARENT) == desktop;
    // Qt answers every reordering of a stays-on-bottom window with "bottom",
    // which in the desktop is underneath the wallpaper.
    if (flags().testFlag(Qt::WindowStaysOnBottomHint) == wanted)
        setFlag(Qt::WindowStaysOnBottomHint, !wanted && m_layer < WlrLayer::Top);
    const auto style = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));
    const DWORD child = (style & ~static_cast<DWORD>(WS_POPUP)) | WS_CHILD;
    const DWORD popup = (style & ~static_cast<DWORD>(WS_CHILD)) | WS_POPUP;

    if (!wanted) {
        if (inside) {
            SetParent(hwnd, nullptr);
            SetWindowLongW(hwnd, GWL_STYLE, static_cast<LONG>(popup));
            SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        return;
    }

    if (style != child)
        SetWindowLongW(hwnd, GWL_STYLE, static_cast<LONG>(child));
    if (!inside) {
        RECT area{};
        GetWindowRect(hwnd, &area);
        SetParent(hwnd, desktop);
        POINT corner{ area.left, area.top };
        ScreenToClient(desktop, &corner);
        SetWindowPos(hwnd, icons, corner.x, corner.y, area.right - area.left, area.bottom - area.top,
            SWP_NOACTIVATE | SWP_FRAMECHANGED);
        return;
    }
    // Still between the icons and the wallpaper?
    for (HWND next = GetWindow(icons, GW_HWNDNEXT); next; next = GetWindow(next, GW_HWNDNEXT)) {
        if (next == hwnd)
            return;
        wchar_t name[16]{};
        GetClassNameW(next, name, 15);
        if (wcscmp(name, L"WorkerW") == 0)
            break;
    }
    SetWindowPos(hwnd, icons, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

namespace {

// What the widgets lie on: the Windows desktop, or the shell's own wallpaper.
bool underWidgets(HWND window) {
    if (!IsWindowVisible(window))
        return false;
    wchar_t name[32]{};
    GetClassNameW(window, name, 31);
    if (wcscmp(name, L"Progman") == 0)
        return true;
    if (wcscmp(name, L"WorkerW") == 0)
        return FindWindowExW(window, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId())
        return false;
    wchar_t title[32]{};
    InternalGetWindowText(window, title, 31);
    return wcscmp(title, L"caelestia-background") == 0;
}

bool topmost(HWND window) {
    return (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}

// A window the widgets must not cover: an app's (the shell's settings window
// included), not a panel, a tool window or one that only says it is visible.
bool appWindow(HWND window) {
    if (!IsWindowVisible(window) || IsIconic(window) || (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        return false;
    RECT rect{};
    if (!GetWindowRect(window, &rect) || IsRectEmpty(&rect))
        return false;
    BOOL cloaked = FALSE;
    return !(SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked);
}

} // namespace

// Games and some players pin themselves above everything, and do it again as
// soon as the keyboard leaves them: a panel called up over one is put back over.
void PanelWindow::stayOnTop() {
    if (!isVisible() || m_layer < WlrLayer::Top)
        return;
    const HWND own = reinterpret_cast<HWND>(winId());
    MONITORINFO screen{};
    screen.cbSize = sizeof(screen);
    if (!GetMonitorInfoW(MonitorFromWindow(own, MONITOR_DEFAULTTONEAREST), &screen))
        return;
    for (HWND above = GetWindow(own, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
        DWORD process = 0;
        GetWindowThreadProcessId(above, &process);
        RECT rect{};
        // Only for what covers the screen: menus, IMEs and overlays stay put.
        if (process != GetCurrentProcessId() && appWindow(above) && GetWindowRect(above, &rect)
            && rect.left <= screen.rcMonitor.left && rect.top <= screen.rcMonitor.top
            && rect.right >= screen.rcMonitor.right && rect.bottom >= screen.rcMonitor.bottom) {
            stackOnTop();
            return;
        }
    }
}

// The widgets sit on the desktop: over it and under every app. Nothing in
// Windows keeps a window there (showing the desktop brings the desktop over
// everything), so this looks a few times a second and puts them back.
void PanelWindow::keepOnDesktop(bool now) {
    if (title() != u"caelestia-widgets"_s || m_layer >= WlrLayer::Top || !isVisible() || !handle())
        return;
    if (!now && ++m_sinceOrdered < 12)
        return;
    m_sinceOrdered = 0;
    if (flags().testFlag(Qt::WindowStaysOnBottomHint))
        setFlag(Qt::WindowStaysOnBottomHint, false);

    const HWND own = reinterpret_cast<HWND>(winId());
    HWND floor = nullptr; // the highest of what must be under the widgets
    bool passed = false; // the widgets, on the way down from the top
    bool overApp = false;
    for (HWND window = GetTopWindow(nullptr); window; window = GetWindow(window, GW_HWNDNEXT)) {
        if (window == own) {
            passed = true;
        } else if (underWidgets(window)) {
            floor = window;
            break;
        } else if (passed && !overApp) {
            overApp = appWindow(window);
        }
    }
    // Fine where it is: above the desktop, and over no app.
    if (!floor || (passed && !overApp && !topmost(own)))
        return;

    HWND above = GetWindow(floor, GW_HWNDPREV);
    if (above == own)
        above = GetWindow(above, GW_HWNDPREV);
    constexpr UINT only = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    if (above && !topmost(above)) {
        SetWindowPos(own, above, 0, 0, 0, 0, only);
    } else { // to the top of the ordinary windows: only the desktop is there
        SetWindowPos(own, HWND_TOPMOST, 0, 0, 0, 0, only);
        SetWindowPos(own, HWND_NOTOPMOST, 0, 0, 0, 0, only);
    }
}

namespace {

struct Reservation {
    HMONITOR monitor;
    int edge;
    LONG thickness;
};

// Space held by our windows while no appbar service is running.
QHash<quintptr, Reservation>& reservations() {
    static QHash<quintptr, Reservation> held;
    return held;
}

void applyWorkArea(HMONITOR monitor) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
        return;
    RECT area = info.rcMonitor;
    for (const auto& held : std::as_const(reservations())) {
        if (held.monitor != monitor)
            continue;
        if (held.edge == ABE_TOP)
            area.top = qMax(area.top, info.rcMonitor.top + held.thickness);
        else if (held.edge == ABE_BOTTOM)
            area.bottom = qMin(area.bottom, info.rcMonitor.bottom - held.thickness);
        else if (held.edge == ABE_LEFT)
            area.left = qMax(area.left, info.rcMonitor.left + held.thickness);
        else
            area.right = qMin(area.right, info.rcMonitor.right - held.thickness);
    }
    if (!EqualRect(&area, &info.rcWork))
        SystemParametersInfoW(SPI_SETWORKAREA, 0, &area, SPIF_SENDCHANGE);
}

} // namespace

void PanelWindow::releaseAppBar() {
    if (const auto held = reservations().constFind(reinterpret_cast<quintptr>(this)); held != reservations().constEnd()) {
        const HMONITOR monitor = held->monitor;
        reservations().erase(held);
        applyWorkArea(monitor);
    }
    if (!m_appBarWindow)
        return;
    const DirectToExplorer direct;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = reinterpret_cast<HWND>(m_appBarWindow);
    SHAppBarMessage(ABM_REMOVE, &data);
    m_appBarWindow = 0;
}

void PanelWindow::updateAppBar() {
    const bool wanted = isVisible() && m_appBarEdge >= 0 && m_exclusionMode != ExclusionMode::Ignore && m_exclusiveZone != 0
        && !qEnvironmentVariableIsSet("CAELESTIA_NO_APPBAR");
    if (!wanted) {
        releaseAppBar();
        return;
    }

    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd)
        return;
    if (!qs::shim::explorerTaskbar()) {
        RECT own{};
        GetWindowRect(hwnd, &own);
        const qreal ratio = QWindow::screen() ? QWindow::screen()->devicePixelRatio() : 1.0;
        LONG thickness = m_exclusiveZone > 0 ? qRound(m_exclusiveZone * ratio) : 0;
        if (!thickness)
            thickness = m_appBarEdge == ABE_TOP || m_appBarEdge == ABE_BOTTOM ? own.bottom - own.top : own.right - own.left;
        if (thickness > kBorderOverlap)
            thickness -= kBorderOverlap;
        const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        reservations().insert(reinterpret_cast<quintptr>(this), { monitor, m_appBarEdge, thickness });
        applyWorkArea(monitor);
        return;
    }
    const DirectToExplorer direct;
    if (m_appBarWindow != reinterpret_cast<quintptr>(hwnd)) {
        releaseAppBar();
        APPBARDATA data{};
        data.cbSize = sizeof(data);
        data.hWnd = hwnd;
        data.uCallbackMessage = kAppBarMessage;
        if (!SHAppBarMessage(ABM_NEW, &data))
            return;
        m_appBarWindow = reinterpret_cast<quintptr>(hwnd);
    }

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
    RECT window{};
    GetWindowRect(hwnd, &window);

    // Reserve from the screen edge up to this window's inner edge.
    RECT reserved = monitor.rcMonitor;
    const qreal scale = QWindow::screen() ? QWindow::screen()->devicePixelRatio() : 1.0;
    const int zone = m_exclusiveZone > 0 ? qRound(m_exclusiveZone * scale) : 0;
    switch (m_appBarEdge) {
    case ABE_TOP:
        reserved.bottom = zone ? reserved.top + zone : window.bottom;
        break;
    case ABE_BOTTOM:
        reserved.top = zone ? reserved.bottom - zone : window.top;
        break;
    case ABE_LEFT:
        reserved.right = zone ? reserved.left + zone : window.right;
        break;
    case ABE_RIGHT:
        reserved.left = zone ? reserved.right - zone : window.left;
        break;
    default:
        return;
    }

    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = hwnd;
    data.uEdge = static_cast<UINT>(m_appBarEdge);
    data.rc = reserved;
    SHAppBarMessage(ABM_QUERYPOS, &data); // let the shell resolve conflicts with other appbars
    // The query moves the screen-side edge past the taskbar; keep the thickness.
    LONG thickness = m_appBarEdge == ABE_TOP || m_appBarEdge == ABE_BOTTOM ? reserved.bottom - reserved.top
                                                                         : reserved.right - reserved.left;
    // Let windows reach that far under our border, so no gap can show.
    if (thickness > kBorderOverlap)
        thickness -= kBorderOverlap;
    switch (m_appBarEdge) {
    case ABE_TOP:
        data.rc.bottom = data.rc.top + thickness;
        break;
    case ABE_BOTTOM:
        data.rc.top = data.rc.bottom - thickness;
        break;
    case ABE_LEFT:
        data.rc.right = data.rc.left + thickness;
        break;
    default:
        data.rc.left = data.rc.right - thickness;
        break;
    }
    SHAppBarMessage(ABM_SETPOS, &data);
}

void PanelWindow::componentComplete() {
    // Position before the base class shows the window so it never flashes at
    // the platform's default position.
    updateGeometry();
    QQuickWindowQmlImpl::componentComplete();
}

void PanelWindow::showEvent(QShowEvent* event) {
    QQuickWindowQmlImpl::showEvent(event);
    applyWindowStyles();
    updateGeometry();
    updateClickThrough();
    keepOnDesktop(true);
}

void PanelWindow::hideEvent(QHideEvent* event) {
    releaseAppBar();
    QQuickWindowQmlImpl::hideEvent(event);
}

void PanelWindow::poll() {
    if (!isVisible())
        return;
    if ((QWindow::screen() && layoutArea(QWindow::screen()) != m_lastScreenGeometry)
        || holdsKeyboard() != m_holdsKeyboard)
        updateGeometry();
    updateClickThrough();
    // Changing any Qt window flag (a focus grab does) rewrites the Win32 styles
    // and would leave a see-through area swallowing clicks.
    applyWindowStyles();
    placeOnDesktop();
    keepOnDesktop();
}

// ── FloatingWindow ───────────────────────────────────────────────────────────

FloatingWindow::FloatingWindow(QWindow* parent)
    : QsWindow(parent) {
    setFlags(Qt::Window | Qt::FramelessWindowHint);
}

// To Windows it stays an ordinary window (snapping, animations, rounded
// corners, minimising); only the title bar is never given any room.
void FloatingWindow::showEvent(QShowEvent* event) {
    QsWindow::showEvent(event);
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    SetWindowLongW(hwnd, GWL_STYLE,
        GetWindowLongW(hwnd, GWL_STYLE) | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    // An app of the shell's: on a workspace, and in a tile or over them.
    SetPropW(hwnd, wm::kAppProperty, reinterpret_cast<HANDLE>(1));
    if (!m_tiled)
        SetPropW(hwnd, wm::kFloatProperty, reinterpret_cast<HANDLE>(1));

    // In front of the apps. Windows lets a program do that only when it has just
    // had input, which a click on a panel or a command from elsewhere does not
    // always count as. Looked at again a moment later, once a panel that was
    // open has let go of the keyboard.
    for (const int delay : { 0, 200 }) {
        QTimer::singleShot(delay, this, [this] {
            const HWND own = reinterpret_cast<HWND>(winId());
            if (!isVisible() || GetForegroundWindow() == own)
                return;
            // Raised even where the focus is refused (over an administrator's app).
            SetWindowPos(own, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetWindowPos(own, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            wm::activate(own);
        });
    }
}

bool FloatingWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
    const auto* msg = static_cast<const MSG*>(message);
    if (msg->message == WM_DESTROY) {
        RemovePropW(msg->hwnd, wm::kAppProperty);
        RemovePropW(msg->hwnd, wm::kFloatProperty);
    }
    if (msg->message == WM_NCCALCSIZE && msg->wParam) {
        if (IsZoomed(msg->hwnd)) { // a maximised window overhangs the screen by its frame
            const UINT dpi = GetDpiForWindow(msg->hwnd);
            const int frame = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
            InflateRect(&reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam)->rgrc[0], -frame, -frame);
        }
        *result = 0;
        return true;
    }
    // With no frame left to grab, the outermost pixels resize.
    if (msg->message == WM_NCHITTEST && !IsZoomed(msg->hwnd)) {
        RECT area{};
        GetWindowRect(msg->hwnd, &area);
        const int x = GET_X_LPARAM(msg->lParam);
        const int y = GET_Y_LPARAM(msg->lParam);
        const int grip = MulDiv(6, static_cast<int>(GetDpiForWindow(msg->hwnd)), 96);
        const bool left = x < area.left + grip;
        const bool right = x >= area.right - grip;
        const LRESULT hit = y < area.top + grip  ? (left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP)
            : y >= area.bottom - grip            ? (left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM)
            : left                               ? HTLEFT
            : right                              ? HTRIGHT
                                                 : HTNOWHERE;
        if (hit != HTNOWHERE) {
            *result = hit;
            return true;
        }
    }
    return QsWindow::nativeEvent(type, message, result);
}
QString FloatingWindow::name() const {
    return m_name;
}

void FloatingWindow::setName(const QString& name) {
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
}

} // namespace qs::shim
