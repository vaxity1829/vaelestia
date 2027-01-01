#include "hyprland.hpp"

#include <qdir.h>
#include <qcoreapplication.h>
#include <qcursor.h>
#include <qguiapplication.h>
#include <qloggingcategory.h>
#include <qregularexpression.h>
#include <qscopedvaluerollback.h>
#include <qscreen.h>
#include <qset.h>
#include <qwindow.h>

#include <algorithm>
#include <thread>
#include <windows.h>
#include <appmodel.h>
#include <dwmapi.h>
#include <propkey.h>
#include <propsys.h>
#include <shellapi.h>

#include "wm/handover.hpp"
#include "wm/tiling.hpp"
#include "wm/wm.hpp"

Q_LOGGING_CATEGORY(lcHyprShim, "caelestia.hyprland")

namespace qs::hyprland::shim {

using Qt::StringLiterals::operator""_s;

namespace {

// Hyprland numbers its special workspaces below zero.
constexpr int kSpecialId = -99;
struct WindowInfo {
    HWND hwnd = nullptr;
    quintptr key = 0;
    QString title;
    QString className;
    int workspace = 1;
    QString monitor; // display device name
    bool fullscreen = false;
    bool minimized = false;
    QString exe; // full path of the program
};

QString windowText(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    QString text(length + 1, u'\0');
    GetWindowTextW(hwnd, reinterpret_cast<wchar_t*>(text.data()), length + 1);
    text.resize(length);
    return text;
}

// The class of windows the Windows taskbar lists: visible, unowned top-level
// windows that accept focus and belong to another process.
bool isAppWindow(HWND hwnd) {
    if (!IsWindow(hwnd))
        return false;
    if (GetWindow(hwnd, GW_OWNER) != nullptr)
        return false;
    const LONG_PTR extended = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (extended & WS_EX_TOOLWINDOW)
        return false;
    if (extended & WS_EX_NOACTIVATE)
        return false;
    DWORD process = 0;
    GetWindowThreadProcessId(hwnd, &process);
    // Of the shell's own windows only Settings has a caption; its panels do not.
    return process != GetCurrentProcessId() || (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
}

// DWM "cloaked": the window exists but the shell is not showing it (suspended
// UWP apps, windows on other virtual desktops).
bool isCloaked(HWND hwnd) {
    DWORD cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))))
        return false;
    return cloaked != 0;
}

QString monitorName(HWND hwnd) {
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor))
        return {};
    return QString::fromWCharArray(monitor.szDevice);
}

// QScreen::name() and MONITORINFOEXW::szDevice are both `\\.\DISPLAYn`; this
// key links the two worlds.
QString displayKey(const QString& name) {
    const qsizetype slash = name.lastIndexOf(u'\\');
    return name.mid(slash + 1).toLower();
}

QString displayKey(HWND hwnd) {
    return displayKey(monitorName(hwnd));
}

QList<HWND> visibleWindows() {
    QList<HWND> windows;
    EnumWindows(
        [](HWND hwnd, LPARAM parameter) -> BOOL {
            if (IsWindowVisible(hwnd))
                reinterpret_cast<QList<HWND>*>(parameter)->append(hwnd);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

QString programOf(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle)
        return {};
    wchar_t path[MAX_PATH]{};
    DWORD size = MAX_PATH;
    const bool found = QueryFullProcessImageNameW(handle, 0, path, &size) != FALSE;
    CloseHandle(handle);
    return found ? QDir::fromNativeSeparators(QString::fromWCharArray(path, static_cast<qsizetype>(size))) : QString();
}

// The name an app goes by in the apps folder, where it has one: a packaged app's
// window is otherwise only its frame's host program.
QString appIdOf(HWND window) {
    QString id;
    IPropertyStore* store = nullptr;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store)))) {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
            id = QString::fromWCharArray(value.pwszVal);
        PropVariantClear(&value);
        store->Release();
    }
    if (!id.isEmpty())
        return id;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process)) {
        wchar_t name[APPLICATION_USER_MODEL_ID_MAX_LENGTH]{};
        UINT32 length = ARRAYSIZE(name);
        if (GetApplicationUserModelId(handle, &length, name) == ERROR_SUCCESS)
            id = QString::fromWCharArray(name);
        CloseHandle(handle);
    }
    return id;
}

// The program's own description of itself ("Google Chrome"), or its file's name.
QString appNameOf(const QString& exe) {
    const std::wstring path = QDir::toNativeSeparators(exe).toStdWString();
    DWORD ignored = 0;
    if (const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored)) {
        QByteArray data(static_cast<qsizetype>(size), 0);
        struct Translation {
            WORD language;
            WORD page;
        }* translation = nullptr;
        UINT length = 0;
        if (GetFileVersionInfoW(path.c_str(), 0, size, data.data())
            && VerQueryValueW(data.constData(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&translation),
                &length)
            && length >= sizeof(Translation)) {
            const QString key = u"\\StringFileInfo\\%1%2\\FileDescription"_s.arg(translation->language, 4, 16, QChar(u'0'))
                                    .arg(translation->page, 4, 16, QChar(u'0'));
            wchar_t* text = nullptr;
            if (VerQueryValueW(data.constData(), reinterpret_cast<const wchar_t*>(key.utf16()),
                    reinterpret_cast<void**>(&text), &length)
                && length > 1) {
                const QString name = QString::fromWCharArray(text).trimmed();
                if (!name.isEmpty())
                    return name;
            }
        }
    }
    QString name = exe.section(u'/', -1);
    if (name.endsWith(u".exe"_s, Qt::CaseInsensitive))
        name.chop(4);
    if (!name.isEmpty())
        name[0] = name.at(0).toUpper();
    return name;
}

bool openItem(const QString& item) {
    const std::wstring file = item.toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_FLAG_NO_UI;
    info.lpFile = file.c_str();
    info.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&info) != FALSE;
}

HWND windowAt(const QString& address) {
    return reinterpret_cast<HWND>(static_cast<quintptr>(address.toULongLong(nullptr, 16)));
}

// Windows of one app, for closing them together.
QString appKeyOf(HWND window) {
    const QString id = appIdOf(window);
    return id.isEmpty() ? programOf(window) : id;
}

QVariantMap workspaceMap(HyprlandWorkspace* workspace) {
    QVariantMap map;
    if (workspace) {
        map.insert(u"id"_s, workspace->id());
        map.insert(u"name"_s, workspace->name());
    }
    return map;
}

QVariantMap toplevelObject(const WindowInfo& info, HyprlandWorkspace* workspace) {
    QVariantMap object;
    object.insert(u"address"_s, u"0x%1"_s.arg(info.key, 0, 16));
    object.insert(u"title"_s, info.title);
    object.insert(u"class"_s, info.className);
    object.insert(u"exe"_s, info.exe);
    object.insert(u"mapped"_s, true);
    object.insert(u"hidden"_s, info.minimized);
    // Hyprland's scale: 2 is true fullscreen, which is what the shell tests for.
    object.insert(u"fullscreen"_s, info.fullscreen ? 2 : 0);
    // Windows does not tile: every window is floating.
    object.insert(u"floating"_s, !info.fullscreen);
    object.insert(u"monitor"_s, info.monitor);
    object.insert(u"workspace"_s, workspaceMap(workspace));
    // Hyprland "tags" have no Windows counterpart; genuinely empty.
    object.insert(u"tags"_s, QStringList{});
    object.insert(u"at"_s, QList<QVariant>{});
    object.insert(u"size"_s, QList<QVariant>{});
    return object;
}

} // namespace

// ── HyprlandToplevel ─────────────────────────────────────────────────────────

HyprlandToplevel::HyprlandToplevel(QObject* parent)
    : QObject(parent) {}

HyprlandWorkspace* HyprlandToplevel::workspace() const {
    return m_workspace;
}

QVariantMap HyprlandToplevel::lastIpcObject() const {
    return m_lastIpcObject;
}

void HyprlandToplevel::update(HyprlandWorkspace* workspace, const QVariantMap& object) {
    if (m_workspace != workspace) {
        m_workspace = workspace;
        emit workspaceChanged();
    }
    if (m_lastIpcObject != object) {
        m_lastIpcObject = object;
        emit lastIpcObjectChanged();
    }
}

// ── HyprlandWorkspace ────────────────────────────────────────────────────────

HyprlandWorkspace::HyprlandWorkspace(QObject* parent)
    : QObject(parent)
    , m_toplevels(new qs::shim::ObjectModel(this)) {}

int HyprlandWorkspace::id() const {
    return m_id;
}

QString HyprlandWorkspace::name() const {
    return m_name;
}

HyprlandMonitor* HyprlandWorkspace::monitor() const {
    return m_monitor;
}

qs::shim::ObjectModel* HyprlandWorkspace::toplevels() const {
    return m_toplevels;
}

QVariantMap HyprlandWorkspace::lastIpcObject() const {
    return m_lastIpcObject;
}

void HyprlandWorkspace::setIdentity(int id, const QString& name) {
    if (m_id != id) {
        m_id = id;
        emit idChanged();
    }
    if (m_name != name) {
        m_name = name;
        emit nameChanged();
    }
}

void HyprlandWorkspace::setMonitor(HyprlandMonitor* monitor) {
    if (m_monitor == monitor)
        return;
    m_monitor = monitor;
    emit monitorChanged();
}

void HyprlandWorkspace::setLastIpcObject(const QVariantMap& object) {
    if (m_lastIpcObject == object)
        return;
    m_lastIpcObject = object;
    emit lastIpcObjectChanged();
}

// ── HyprlandMonitor ──────────────────────────────────────────────────────────

HyprlandMonitor::HyprlandMonitor(QObject* parent)
    : QObject(parent) {}

int HyprlandMonitor::id() const {
    return m_id;
}

QString HyprlandMonitor::name() const {
    return m_name;
}

QString HyprlandMonitor::description() const {
    return m_description;
}

HyprlandWorkspace* HyprlandMonitor::activeWorkspace() const {
    return m_activeWorkspace;
}

bool HyprlandMonitor::focused() const {
    return m_focused;
}

QVariantMap HyprlandMonitor::lastIpcObject() const {
    return m_lastIpcObject;
}

void HyprlandMonitor::update(int id, const QString& name, const QString& description, HyprlandWorkspace* activeWorkspace,
    bool focused, const QVariantMap& object) {
    if (m_id != id) {
        m_id = id;
        emit idChanged();
    }
    if (m_name != name) {
        m_name = name;
        emit nameChanged();
    }
    if (m_description != description) {
        m_description = description;
        emit descriptionChanged();
    }
    if (m_activeWorkspace != activeWorkspace) {
        m_activeWorkspace = activeWorkspace;
        emit activeWorkspaceChanged();
    }
    if (m_focused != focused) {
        m_focused = focused;
        emit focusedChanged();
    }
    if (m_lastIpcObject != object) {
        m_lastIpcObject = object;
        emit lastIpcObjectChanged();
    }
}

// ── HyprlandEvent ────────────────────────────────────────────────────────────

HyprlandEvent::HyprlandEvent(const QString& name, const QVariantMap& data, QObject* parent)
    : QObject(parent)
    , m_name(name)
    , m_data(data) {}

QString HyprlandEvent::name() const {
    return m_name;
}

QVariantMap HyprlandEvent::data() const {
    return m_data;
}

// ── Hyprland ─────────────────────────────────────────────────────────────────

namespace {

Hyprland* listening = nullptr;
QList<HWINEVENTHOOK> eventHooks;

// Whether a window covers the whole of its screen as a fullscreen one does.
bool coversScreen(HWND window) {
    RECT rect{};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetWindowRect(window, &rect)
        || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return false;
    // A maximised window with a title bar covers the monitor too when the
    // taskbar hides itself; that is not fullscreen.
    if (IsZoomed(window) && (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
        return false;
    wchar_t name[16]{};
    GetClassNameW(window, name, 15);
    if (wcscmp(name, L"Progman") == 0 || wcscmp(name, L"WorkerW") == 0)
        return false;
    return rect.left <= monitor.rcMonitor.left && rect.top <= monitor.rcMonitor.top
        && rect.right >= monitor.rcMonitor.right && rect.bottom >= monitor.rcMonitor.bottom;
}

HWINEVENTHOOK sizeHook = nullptr;
DWORD sizeHookProcess = 0;

// Going fullscreen (F11, a video, a game) only changes the size of the window in
// use, so that is watched. Only news when it starts or stops covering the screen.
void CALLBACK windowMoved(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    static HWND measured = nullptr;
    static bool covering = false;
    if (!listening || !window || object != OBJID_WINDOW || child != CHILDID_SELF || window != GetForegroundWindow())
        return;
    const bool covers = coversScreen(window);
    if (window == measured && covers == covering)
        return;
    measured = window;
    covering = covers;
    listening->pollSoon();
}

// Size changes are reported for the program in front alone: the pointer and
// every animation on screen would report them too.
void followForeground(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (!process || process == sizeHookProcess)
        return;
    if (sizeHook)
        UnhookWinEvent(sizeHook);
    sizeHookProcess = process;
    sizeHook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, &windowMoved, process, 0,
        WINEVENT_OUTOFCONTEXT);
}

void CALLBACK windowStateEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!listening || !window || object != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    if ((event == EVENT_OBJECT_DESTROY || event == EVENT_OBJECT_HIDE)
        && !listening->knows(reinterpret_cast<quintptr>(window)))
        return;
    if (event == EVENT_OBJECT_SHOW && GetAncestor(window, GA_ROOT) != window)
        return;
    // The window of the notice: GetForegroundWindow() can still name the one
    // before it at this moment.
    if (event == EVENT_SYSTEM_FOREGROUND)
        followForeground(window);
    listening->pollSoon();
}

} // namespace
Hyprland::Hyprland(QObject* parent)
    : QObject(parent)
    , m_toplevels(new qs::shim::ObjectModel(this))
    , m_workspaces(new qs::shim::ObjectModel(this))
    , m_monitors(new qs::shim::ObjectModel(this)) {
    m_pollTimer.setInterval(1000);
    connect(&m_pollTimer, &QTimer::timeout, this, &Hyprland::poll);
    m_pollTimer.start();
    // A workspace switch shows at once, not at the next poll.
    wm::onChanged([this] { QTimer::singleShot(0, this, &Hyprland::poll); });
    m_soonTimer.setSingleShot(true);
    m_soonTimer.setInterval(15);
    connect(&m_soonTimer, &QTimer::timeout, this, &Hyprland::poll);
    listening = this;
    const std::pair<DWORD, DWORD> ranges[] = { { EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND },
        { EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND }, { EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE } };
    for (const auto& [first, last] : ranges)
        eventHooks.append(SetWinEventHook(first, last, nullptr, &windowStateEvent, 0, 0, WINEVENT_OUTOFCONTEXT));
    followForeground(GetForegroundWindow());
    // Scan now: monitorFor() is a method call, so bindings made before the first
    // scan would keep its null result.
    rebuild();
}

Hyprland::~Hyprland() {
    wm::onChanged({});
    for (const HWINEVENTHOOK hook : std::as_const(eventHooks))
        UnhookWinEvent(hook);
    eventHooks.clear();
    if (sizeHook)
        UnhookWinEvent(sizeHook);
    sizeHook = nullptr;
    sizeHookProcess = 0;
    listening = nullptr;
}

void Hyprland::pollSoon() {
    if (!m_soonTimer.isActive())
        m_soonTimer.start();
}

qs::shim::ObjectModel* Hyprland::toplevels() const {
    return m_toplevels;
}

qs::shim::ObjectModel* Hyprland::workspaces() const {
    return m_workspaces;
}

qs::shim::ObjectModel* Hyprland::monitors() const {
    return m_monitors;
}

HyprlandToplevel* Hyprland::activeToplevel() const {
    return m_activeToplevel;
}

HyprlandWorkspace* Hyprland::focusedWorkspace() const {
    return m_focusedWorkspace;
}

HyprlandMonitor* Hyprland::focusedMonitor() const {
    return m_focusedMonitor;
}

bool Hyprland::usingLua() const {
    return false;
}

void Hyprland::dispatch(const QString& request) {
    // Both spellings upstream uses: "workspace r+1" and the Lua
    // `hl.dsp.focus({ workspace = "3" })`.
    static const QRegularExpression workspace(uR"(workspace\D*?(r?[+-]?\d+))"_s);
    static const QRegularExpression window(uR"(^(focuswindow|closewindow|minimizewindow) address:0x([0-9a-f]+)$)"_s);
    if (const auto match = window.match(request); match.hasMatch()) {
        const HWND target = reinterpret_cast<HWND>(static_cast<quintptr>(match.captured(2).toULongLong(nullptr, 16)));
        if (!m_toplevelByWindow.contains(reinterpret_cast<quintptr>(target)) || !IsWindow(target))
            return;
        if (match.captured(1) == u"closewindow")
            wm::close(target);
        else if (match.captured(1) == u"minimizewindow")
            wm::showState(target, SW_MINIMIZE);
        else
            wm::focusWindow(target);
        return;
    }
    if (request.contains(u"special"_s)) {
        // "togglespecialworkspace x", or focusing "special:x" by name.
        if (request.contains(u"toggle"_s) || !wm::specialShown())
            wm::toggleSpecial();
        return;
    }
    if (const auto match = workspace.match(request); match.hasMatch()) {
        QString target = match.captured(1);
        const bool relative = target.startsWith(u'r') || target.startsWith(u'+') || target.startsWith(u'-');
        if (target.startsWith(u'r'))
            target.remove(0, 1);
        if (relative)
            wm::switchBy(target.toInt());
        else
            wm::switchTo(target.toInt());
        return;
    }

    // Pretending the request succeeded would leave the UI describing a
    // desktop the user is not looking at, so it is refused out loud instead.
    if (!m_warnedDispatch) {
        qCWarning(lcHyprShim) << "Hyprland.dispatch has no Windows equivalent; ignoring requests such as" << request;
        m_warnedDispatch = true;
    } else {
        qCDebug(lcHyprShim) << "dispatch ignored:" << request;
    }
}
QVariantMap Hyprland::describeWindow(const QString& address) const {
    const HWND window = windowAt(address);
    if (!m_toplevelByWindow.contains(reinterpret_cast<quintptr>(window)) || !IsWindow(window))
        return {};
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    const bool own = process == GetCurrentProcessId();
    const QString exe = programOf(window);
    const bool hosted = exe.endsWith(u"/ApplicationFrameHost.exe"_s, Qt::CaseInsensitive);
    const QString key = appKeyOf(window);
    int count = 0;
    for (auto it = m_toplevelByWindow.cbegin(); it != m_toplevelByWindow.cend(); ++it)
        count += appKeyOf(reinterpret_cast<HWND>(it.key())) == key ? 1 : 0;

    QVariantMap map;
    // A packaged app's frame belongs to a host program: its title says more.
    map.insert(u"appName"_s, own ? u"Vaelestia"_s : hosted || exe.isEmpty() ? windowText(window) : appNameOf(exe));
    map.insert(u"canLaunch"_s, !own && (!exe.isEmpty()));
    map.insert(u"canReveal"_s, !own && !exe.isEmpty() && !hosted && !exe.contains(u"/WindowsApps/"_s, Qt::CaseInsensitive));
    map.insert(u"canMaximize"_s, (GetWindowLongPtrW(window, GWL_STYLE) & WS_MAXIMIZEBOX) != 0);
    map.insert(u"maximized"_s, IsZoomed(window) != FALSE);
    map.insert(u"tiled"_s, wm::tiling::tiled(window));
    map.insert(u"floating"_s, wm::tiling::floats(window));
    map.insert(u"count"_s, count);
    return map;
}

void Hyprland::windowAction(const QString& address, const QString& action, int argument) {
    const HWND window = windowAt(address);
    if (!m_toplevelByWindow.contains(reinterpret_cast<quintptr>(window)) || !IsWindow(window))
        return;
    if (action == u"new"_s) {
        // By its name in the apps folder where it has one, else by its file.
        const QString id = appIdOf(window);
        // File Explorer's entry there only brings an open window forward.
        if (id.isEmpty() || id == u"Microsoft.Windows.Explorer"_s || !openItem(u"shell:AppsFolder\\"_s + id))
            openItem(QDir::toNativeSeparators(programOf(window)));
    } else if (action == u"reveal"_s) {
        const std::wstring select = u"/select,\"%1\""_s.arg(QDir::toNativeSeparators(programOf(window))).toStdWString();
        ShellExecuteW(nullptr, nullptr, L"explorer.exe", select.c_str(), nullptr, SW_SHOWNORMAL);
    } else if (action == u"maximize"_s) {
        if (IsIconic(window))
            wm::focusWindow(window);
        wm::toggleMaximize(window);
    } else if (action == u"float"_s) {
        wm::tiling::toggleFloating(window);
    } else if (action == u"workspace"_s) {
        wm::moveToWorkspace(window, argument);
    } else if (action == u"closeall"_s) {
        const QString key = appKeyOf(window);
        const QList<quintptr> all = m_toplevelByWindow.keys();
        for (const quintptr other : all) {
            if (appKeyOf(reinterpret_cast<HWND>(other)) == key)
                wm::close(reinterpret_cast<HWND>(other));
        }
    }
    pollSoon();
}

void Hyprland::refreshToplevels() {
    rebuild();
}

void Hyprland::refreshWorkspaces() {
    rebuild();
}

void Hyprland::refreshMonitors() {
    rebuild();
}

HyprlandMonitor* Hyprland::monitorFor(QObject* screen) {
    if (!screen)
        return nullptr;
    // A ShellScreen; only its name is needed here.
    const QString key = displayKey(screen->property("name").toString());
    if (!m_monitorByName.contains(key) && !m_rebuilding)
        rebuild(); // a display that appeared since the last scan
    return m_monitorByName.value(key, nullptr);
}

void Hyprland::poll() {
    followForeground(GetForegroundWindow()); // in case a change went unannounced
    rebuild();
}

void Hyprland::rebuild() {
    const QScopedValueRollback guard(m_rebuilding, true);

    const int current = wm::current();
    const bool workspaceChanged = current != m_currentWorkspace || wm::specialShown() != m_specialShown;
    m_currentWorkspace = current;
    m_specialShown = wm::specialShown();
    HWND foreground = GetForegroundWindow();
    // Focusing one of the shell's own panels leaves the window under it active,
    // as focusing a layer surface does on Hyprland.
    DWORD owner = 0;
    GetWindowThreadProcessId(foreground, &owner);
    if (!isAppWindow(foreground)) {
        // A panel of the shell taking focus leaves the active window as it was.
        foreground = owner == GetCurrentProcessId()
            ? reinterpret_cast<HWND>(m_toplevelByWindow.key(m_activeToplevel, 0))
            : nullptr;
    }

    QList<WindowInfo> infos;
    QSet<QString> covered;
    // Windows of other workspaces are hidden; they are still open.
    const QList<HWND> away = wm::hiddenWindows();
    QList<HWND> windows = visibleWindows();
    for (const HWND window : away) { // parked ones are already listed
        if (!windows.contains(window))
            windows.append(window);
    }
    for (HWND hwnd : std::as_const(windows)) {
        if (!isAppWindow(hwnd))
            continue;
        const bool hidden = away.contains(hwnd);
        // Cloaked: suspended Store apps and other virtual desktops.
        if (!hidden && isCloaked(hwnd))
            continue;
        WindowInfo info;
        info.hwnd = hwnd;
        info.key = reinterpret_cast<quintptr>(hwnd);
        info.title = windowText(hwnd);
        wchar_t className[256]{};
        GetClassNameW(hwnd, className, 256);
        info.className = QString::fromWCharArray(className);
        info.monitor = monitorName(hwnd);
        info.minimized = IsIconic(hwnd) != FALSE;
        info.exe = programOf(hwnd);
        info.workspace = wm::workspaceOf(hwnd);
        if (info.workspace == wm::kSpecial)
            info.workspace = kSpecialId;
        info.fullscreen = coversScreen(hwnd);
        if (info.monitor.isEmpty())
            continue;
        // The list is in z-order: a window under another one on the same screen
        // is not what the user is looking at.
        if (!info.minimized && !hidden && !(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
            if (covered.contains(info.monitor))
                info.fullscreen = false;
            covered.insert(info.monitor);
        }
        infos.append(info);
    }

    // Listed in the order they appeared, as Hyprland does. The stacking order
    // changes with every focus or minimise, and the bar's icons would shuffle.
    static QHash<quintptr, quint64> appeared;
    static quint64 latest = 0;
    appeared.removeIf([](QHash<quintptr, quint64>::iterator it) { return !IsWindow(reinterpret_cast<HWND>(it.key())); });
    for (const auto& info : std::as_const(infos)) {
        if (!appeared.contains(info.key))
            appeared.insert(info.key, ++latest);
    }
    std::stable_sort(infos.begin(), infos.end(),
        [](const WindowInfo& a, const WindowInfo& b) { return appeared.value(a.key) < appeared.value(b.key); });

    // Workspaces: those with a window on them, plus the one being looked at.
    QSet<int> ids{ current };
    for (const auto& info : infos)
        ids << info.workspace;
    if (m_specialShown)
        ids << kSpecialId;

    bool workspacesDirty = false;
    for (auto it = m_workspaceById.begin(); it != m_workspaceById.end();) {
        if (ids.contains(it.key())) {
            ++it;
            continue;
        }
        it.value()->deleteLater();
        it = m_workspaceById.erase(it);
        workspacesDirty = true;
    }
    for (const int id : std::as_const(ids)) {
        if (m_workspaceById.contains(id))
            continue;
        auto* workspace = new HyprlandWorkspace(this);
        workspace->setIdentity(id, id == kSpecialId ? u"special:special"_s : QString::number(id));
        m_workspaceById.insert(id, workspace);
        workspacesDirty = true;
    }
    // Toplevel objects are kept stable across polls so bound QML survives.
    QSet<quintptr> seen;
    QList<QObject*> toplevelObjects;
    bool toplevelsDirty = false;
    bool toplevelsUpdated = false;
    for (const auto& info : infos) {
        seen << info.key;
        auto* toplevel = m_toplevelByWindow.value(info.key, nullptr);
        if (!toplevel) {
            toplevel = new HyprlandToplevel(this);
            m_toplevelByWindow.insert(info.key, toplevel);
            toplevelsDirty = true;
        }
        auto* workspace = m_workspaceById.value(info.workspace, nullptr);
        const QVariantMap object = toplevelObject(info, workspace);
        toplevelsUpdated = toplevelsUpdated || toplevel->lastIpcObject() != object;
        toplevel->update(workspace, object);
        toplevelObjects << toplevel;
    }
    for (auto it = m_toplevelByWindow.begin(); it != m_toplevelByWindow.end();) {
        if (seen.contains(it.key())) {
            ++it;
            continue;
        }
        it.value()->deleteLater();
        it = m_toplevelByWindow.erase(it);
        toplevelsDirty = true;
    }

    // Monitors: one per screen. Workspaces span every screen, so each monitor's
    // active workspace is the one being looked at.
    QString focusedName = foreground ? monitorName(foreground) : QString();
    if (focusedName.isEmpty()) {
        if (auto* cursorScreen = QGuiApplication::screenAt(QCursor::pos()))
            focusedName = cursorScreen->name();
    }
    const QString focusedKey = displayKey(focusedName);
    auto* currentWorkspace = m_workspaceById.value(current, nullptr);

    QList<QObject*> monitorObjects;
    bool monitorsDirty = false;
    QSet<QString> screenKeys;
    int monitorId = 0;
    for (QScreen* screen : QGuiApplication::screens()) {
        const QString key = displayKey(screen->name());
        screenKeys << key;
        auto* monitor = m_monitorByName.value(key, nullptr);
        if (!monitor) {
            monitor = new HyprlandMonitor(this);
            m_monitorByName.insert(key, monitor);
            monitorsDirty = true;
        }
        QString description = screen->model();
        if (!screen->manufacturer().isEmpty())
            description = description.isEmpty() ? screen->manufacturer()
                                                : u"%1 (%2)"_s.arg(screen->model(), screen->manufacturer());
        const QRect geometry = screen->geometry();
        const QSize size = screen->size();
        QVariantMap object;
        object.insert(u"id"_s, monitorId);
        object.insert(u"name"_s, screen->name());
        object.insert(u"description"_s, description);
        object.insert(u"focused"_s, key == focusedKey);
        object.insert(u"specialWorkspace"_s,
            QVariantMap{ { u"name"_s, m_specialShown ? u"special:special"_s : QString() } });
        object.insert(u"activeWorkspace"_s, workspaceMap(currentWorkspace));
        object.insert(u"x"_s, geometry.x());
        object.insert(u"y"_s, geometry.y());
        object.insert(u"width"_s, size.width());
        object.insert(u"height"_s, size.height());
        object.insert(u"scale"_s, screen->devicePixelRatio());
        object.insert(u"refreshRate"_s, screen->refreshRate());
        // Hyprland transform: 0 normal, 1 90°, 2 180°, 3 270°.
        const int orientation = static_cast<int>(screen->orientation());
        object.insert(u"transform"_s, orientation == 0 ? 0 : orientation - 1);
        monitor->update(monitorId, screen->name(), description, currentWorkspace, key == focusedKey, object);
        ++monitorId;
        monitorObjects << monitor;
    }
    for (auto it = m_monitorByName.begin(); it != m_monitorByName.end();) {
        if (screenKeys.contains(it.key())) {
            ++it;
            continue;
        }
        it.value()->deleteLater();
        it = m_monitorByName.erase(it);
        monitorsDirty = true;
    }

    // Workspace details: window list, occupancy and owning monitor.
    for (auto it = m_workspaceById.begin(); it != m_workspaceById.end(); ++it) {
        QList<QObject*> list;
        int windows = 0;
        bool fullscreen = false;
        QHash<QString, int> monitorCounts;
        for (const auto& info : infos) {
            if (info.workspace != it.key())
                continue;
            if (auto* toplevel = m_toplevelByWindow.value(info.key, nullptr))
                list << toplevel;
            ++windows;
            fullscreen = fullscreen || info.fullscreen;
            monitorCounts[displayKey(info.monitor)] += foreground == info.hwnd ? 1000 : 1;
        }
        QString ownerKey = focusedKey;
        int best = 0;
        for (auto count = monitorCounts.constBegin(); count != monitorCounts.constEnd(); ++count) {
            if (count.value() > best) {
                best = count.value();
                ownerKey = count.key();
            }
        }
        it.value()->setMonitor(m_monitorByName.value(ownerKey, nullptr));
        it.value()->m_toplevels->setObjects(list);
        QVariantMap object;
        object.insert(u"id"_s, it.value()->id());
        object.insert(u"name"_s, it.value()->name());
        object.insert(u"windows"_s, windows);
        object.insert(u"hasfullscreen"_s, fullscreen);
        it.value()->setLastIpcObject(object);
    }

    QList<QObject*> workspaceObjects;
    for (auto* workspace : std::as_const(m_workspaceById))
        workspaceObjects << workspace;
    std::sort(workspaceObjects.begin(), workspaceObjects.end(), [](const QObject* a, const QObject* b) {
        return qobject_cast<const HyprlandWorkspace*>(a)->id() < qobject_cast<const HyprlandWorkspace*>(b)->id();
    });
    m_workspaces->setObjects(workspaceObjects);
    m_monitors->setObjects(monitorObjects);
    m_toplevels->setObjects(toplevelObjects);

    // Focused state.
    auto* active = foreground ? m_toplevelByWindow.value(reinterpret_cast<quintptr>(foreground), nullptr) : nullptr;
    auto* focusedWorkspace = active ? active->workspace() : currentWorkspace;
    auto* focusedMonitor = m_monitorByName.value(focusedKey, nullptr);
    if (!focusedMonitor && !monitorObjects.isEmpty())
        focusedMonitor = qobject_cast<HyprlandMonitor*>(monitorObjects.first());
    if (active != m_activeToplevel) {
        m_activeToplevel = active;
        emit activeToplevelChanged();
    }
    if (focusedWorkspace != m_focusedWorkspace) {
        m_focusedWorkspace = focusedWorkspace;
        emit focusedWorkspaceChanged();
    }
    if (focusedMonitor != m_focusedMonitor) {
        m_focusedMonitor = focusedMonitor;
        emit focusedMonitorChanged();
    }
    if (toplevelsDirty)
        emit toplevelsChanged();
    if (workspacesDirty)
        emit workspacesChanged();
    if (monitorsDirty)
        emit monitorsChanged();

    // Upstream reacts to Hyprland's IPC events; report the same names for the
    // changes actually observed.
    const bool foregroundChanged = reinterpret_cast<quintptr>(foreground) != m_lastForeground;
    m_lastForeground = reinterpret_cast<quintptr>(foreground);
    QList<QPair<QString, QVariantMap>> events;
    if (workspaceChanged)
        events << qMakePair(u"workspace"_s, QVariantMap{});
    if (toplevelsDirty)
        events << qMakePair(infos.size() > m_lastToplevelCount ? u"openwindow"_s : u"closewindow"_s, QVariantMap{});
    else if (toplevelsUpdated)
        events << qMakePair(u"movewindow"_s, QVariantMap{});
    if (foregroundChanged)
        events << qMakePair(u"activewindow"_s, QVariantMap{});
    m_lastToplevelCount = infos.size();
    for (const auto& entry : std::as_const(events)) {
        auto* event = new HyprlandEvent(entry.first, entry.second, this);
        emit rawEvent(event);
        event->deleteLater();
    }
}

// ── HyprlandFocusGrab ────────────────────────────────────────────────────────

namespace {

// Watching the foreground alone misses clicks on windows that never take it,
// the shell's own wallpaper among them. While a grab is active, mouse presses
// are watched too.
QList<HyprlandFocusGrab*>& activeGrabs() { // GUI thread only
    static QList<HyprlandFocusGrab*> grabs;
    return grabs;
}

std::thread mouseThread;
DWORD mouseThreadId = 0;

LRESULT CALLBACK mouseHook(int code, WPARAM message, LPARAM parameter) {
    if (code == HC_ACTION && (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN)) {
        const POINT point = reinterpret_cast<const MSLLHOOKSTRUCT*>(parameter)->pt;
        QMetaObject::invokeMethod(
            qApp,
            [point] {
                const HWND hit = GetAncestor(WindowFromPoint(point), GA_ROOT);
                for (auto* grab : QList<HyprlandFocusGrab*>(activeGrabs()))
                    grab->pressedOn(hit);
            },
            Qt::QueuedConnection);
    }
    return CallNextHookEx(nullptr, code, message, parameter);
}

// A thread of its own, so a busy GUI thread cannot stall the pointer.
void watchMouse(HyprlandFocusGrab* grab, bool watch) {
    auto& grabs = activeGrabs();
    if (watch && !grabs.contains(grab))
        grabs.append(grab);
    else if (!watch)
        grabs.removeAll(grab);

    if (!grabs.isEmpty() && !mouseThread.joinable()) {
        const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        mouseThread = std::thread([ready] {
            mouseThreadId = GetCurrentThreadId();
            MSG msg{};
            PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
            const HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, &mouseHook, GetModuleHandleW(nullptr), 0);
            SetEvent(ready);
            while (GetMessageW(&msg, nullptr, 0, 0) > 0)
                DispatchMessageW(&msg);
            if (hook)
                UnhookWindowsHookEx(hook);
        });
        WaitForSingleObject(ready, 2000);
        CloseHandle(ready);
    } else if (grabs.isEmpty() && mouseThread.joinable()) {
        PostThreadMessageW(mouseThreadId, WM_QUIT, 0, 0);
        mouseThread.join();
    }
}

} // namespace

HyprlandFocusGrab::HyprlandFocusGrab(QObject* parent) {
    m_watchTimer.setInterval(100);
    connect(&m_watchTimer, &QTimer::timeout, this, &HyprlandFocusGrab::checkForeground);
}

HyprlandFocusGrab::~HyprlandFocusGrab() {
    watchMouse(this, false);
}

void HyprlandFocusGrab::pressedOn(void* target) {
    if (!m_active)
        return;
    const HWND hit = static_cast<HWND>(target);
    const HWND owner = GetAncestor(hit, GA_ROOTOWNER);
    for (const auto& entry : std::as_const(m_windows)) {
        auto* window = qobject_cast<QWindow*>(entry.value<QObject*>());
        if (!window)
            continue;
        const HWND own = reinterpret_cast<HWND>(window->winId());
        if (hit == own || owner == own)
            return;
    }
    m_watchTimer.stop();
    emit cleared();
}

bool HyprlandFocusGrab::active() const {
    return m_active;
}

void HyprlandFocusGrab::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    watchMouse(this, active);
    if (active) {
        wm::handover::borrow();
        const HWND front = GetForegroundWindow();
        m_fullscreen = front && coversScreen(front) ? front : nullptr;
        // Later in the event loop: the binding that lets the window take focus
        // may not have run yet.
        QTimer::singleShot(0, this, [this] {
            if (!m_active)
                return;
            for (const auto& entry : std::as_const(m_windows)) {
                auto* window = qobject_cast<QWindow*>(entry.value<QObject*>());
                if (!window)
                    continue;
                // A grab gives its windows the keyboard even if they ask for
                // none (the sidebar), as Hyprland's does.
                if (window->flags().testFlag(Qt::WindowDoesNotAcceptFocus)) {
                    window->setFlag(Qt::WindowDoesNotAcceptFocus, false);
                    m_borrowed.append(window);
                }
                window->requestActivate();
            }
        });
        m_activation.restart();
        m_watchTimer.start();
    } else {
        m_watchTimer.stop();
        for (const auto& window : std::as_const(m_borrowed)) {
            if (window)
                window->setFlag(Qt::WindowDoesNotAcceptFocus, true);
        }
        m_borrowed.clear();
        wm::handover::giveBack();
    }
}

QVariantList HyprlandFocusGrab::windows() const {
    return m_windows;
}

void HyprlandFocusGrab::setWindows(const QVariantList& windows) {
    if (m_windows == windows)
        return;
    m_windows = windows;
    emit windowsChanged();
}

bool HyprlandFocusGrab::ownsForeground() const {
    const HWND root = GetAncestor(GetForegroundWindow(), GA_ROOTOWNER);
    for (const auto& entry : std::as_const(m_windows)) {
        auto* window = qobject_cast<QWindow*>(entry.value<QObject*>());
        if (window && root == reinterpret_cast<HWND>(window->winId()))
            return true;
    }
    return false;
}

void HyprlandFocusGrab::checkForeground() {
    if (!m_active)
        return;
    // A game with the screen to itself minimises the moment the keyboard leaves
    // it, and Windows then hands the keyboard to whatever is next. That is no
    // click elsewhere: it is taken back, once.
    const HWND game = static_cast<HWND>(m_fullscreen);
    if (game && IsIconic(game) && m_activation.elapsed() < 3000) {
        m_fullscreen = nullptr;
        wm::handover::steppedAside(game);
        for (const auto& entry : std::as_const(m_windows)) {
            if (auto* window = qobject_cast<QWindow*>(entry.value<QObject*>())) {
                wm::activate(reinterpret_cast<HWND>(window->winId()));
                break;
            }
        }
        m_activation.restart();
        return;
    }
    // Activation is asynchronous: do not judge until one of the windows has
    // had a fair chance to come to the front.
    if (m_activation.elapsed() < 500 && !ownsForeground())
        return;
    if (!ownsForeground()) {
        m_watchTimer.stop();
        emit cleared();
    }
}

} // namespace qs::hyprland::shim
