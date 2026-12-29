#include "systemtray.hpp"

#include <qcoreapplication.h>
#include <qdatetime.h>
#include <qfileinfo.h>
#include <qhash.h>
#include <qloggingcategory.h>
#include <qmutex.h>
#include <qqmlengine.h>
#include <qquickimageprovider.h>
#include <qtimer.h>

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include "../explorer.hpp"

Q_LOGGING_CATEGORY(lcTray, "caelestia.systemtray")

namespace qs::services::shim {

using Qt::StringLiterals::operator""_s;

// Serves the icons to QML as image://caelestia-tray/<item>/<serial>.
class TrayImages : public QQuickImageProvider {
public:
    TrayImages()
        : QQuickImageProvider(QQuickImageProvider::Image) {}

    void set(const QString& key, const QImage& image) {
        const QMutexLocker lock(&m_mutex);
        m_images.insert(key, image);
    }

    void remove(const QString& key) {
        const QMutexLocker lock(&m_mutex);
        m_images.remove(key);
    }

    QImage requestImage(const QString& id, QSize* size, const QSize&) override {
        const QMutexLocker lock(&m_mutex);
        const QImage image = m_images.value(id.section(u'/', 0, -2));
        if (size)
            *size = image.size();
        return image;
    }

private:
    QMutex m_mutex;
    QHash<QString, QImage> m_images;
};

namespace {

constexpr DWORD kSignature = 0x34753423;
// Added to the fields when an icon's state says nothing about being hidden.
constexpr quint32 kVisibilityUnsaid = 0x80000000;

// The layout Shell_NotifyIcon sends between processes: every handle is 32 bits.
struct WireIcon {
    DWORD cbSize;
    DWORD hWnd;
    DWORD uID;
    DWORD uFlags;
    DWORD uCallbackMessage;
    DWORD hIcon;
    WCHAR szTip[128];
    DWORD dwState;
    DWORD dwStateMask;
    WCHAR szInfo[256];
    DWORD uVersion;
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};

struct WireData {
    DWORD signature;
    DWORD message;
    WireIcon icon;
};

SystemTray* trayInstance = nullptr;
UINT taskbarCreated = 0;

// Passes a message on to Explorer's own tray, which keeps working underneath.
bool forward(UINT message, WPARAM wparam, LPARAM lparam, LRESULT* result) {
    const HWND real = qs::shim::explorerTaskbar();
    if (!real)
        return false;
    DWORD_PTR reply = 0;
    if (!SendMessageTimeoutW(real, message, wparam, lparam, SMTO_ABORTIFHUNG, 2000, &reply))
        return false;
    *result = static_cast<LRESULT>(reply);
    return true;
}

void receive(const COPYDATASTRUCT& data) {
    if (data.cbData < offsetof(WireData, icon.szTip))
        return;
    WireData wire{};
    memcpy(&wire, data.lpData, qMin<size_t>(data.cbData, sizeof(wire)));
    if (wire.signature != kSignature || !trayInstance)
        return;

    const WireIcon& icon = wire.icon;
    TrayIconState state;
    const HWND owner = static_cast<HWND>(LongToHandle(static_cast<long>(icon.hWnd)));
    state.window = reinterpret_cast<quintptr>(owner);


    state.id = icon.uID;
    if (icon.uFlags & NIF_GUID) {
        wchar_t guid[64]{};
        StringFromGUID2(icon.guidItem, guid, 64);
        state.guid = QString::fromWCharArray(guid);
    }
    state.callback = icon.uCallbackMessage;
    state.version = icon.uVersion;
    if (icon.uFlags & NIF_TIP)
        state.tooltip = QString::fromWCharArray(icon.szTip, static_cast<qsizetype>(wcsnlen(icon.szTip, 128)));
    // Copied now: the app may destroy its icon as soon as we return.
    if ((icon.uFlags & NIF_ICON) && icon.hIcon) {
        if (const HICON copy = CopyIcon(static_cast<HICON>(LongToHandle(static_cast<long>(icon.hIcon))))) {
            state.image = QImage::fromHICON(copy);
            DestroyIcon(copy);
        }
    }
    state.hidden = (icon.dwState & NIS_HIDDEN) != 0;

    const DWORD message = wire.message;
    quint32 fields = icon.uFlags;
    if (!((icon.uFlags & NIF_STATE) && (icon.dwStateMask & NIS_HIDDEN)))
        fields |= kVisibilityUnsaid;
    // Queued: an app can call in while QML is in the middle of something.
    QMetaObject::invokeMethod(
        trayInstance, [message, fields, state] { trayInstance->apply(message, fields, state); }, Qt::QueuedConnection);
}

LRESULT CALLBACK hostProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_COPYDATA) {
        const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(lparam);
        const bool isIcon = data && data->dwData == 1;
        if (isIcon)
            receive(*data);
        LRESULT result = 0;
        forward(message, wparam, lparam, &result);
        return isIcon ? TRUE : result;
    }
    // Programs look the taskbar up by name and send it commands.
    if (message == WM_COMMAND || (message >= WM_USER && message != taskbarCreated)) {
        LRESULT result = 0;
        if (forward(message, wparam, lparam, &result))
            return result;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

QString programName(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    QString name;
    if (const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process)) {
        wchar_t path[MAX_PATH]{};
        DWORD length = MAX_PATH;
        if (QueryFullProcessImageNameW(handle, 0, path, &length))
            name = QFileInfo(QString::fromWCharArray(path, static_cast<qsizetype>(length))).completeBaseName();
        CloseHandle(handle);
    }
    return name.isEmpty() ? u"app"_s : name;
}

} // namespace

// ── SystemTrayItem ───────────────────────────────────────────────────────────

void SystemTrayItem::post(quint32 message) {
    const HWND window = reinterpret_cast<HWND>(state.window);
    if (!state.callback || !IsWindow(window))
        return;
    // Version 4 icons get the position and the id packed; older ones just the id.
    POINT cursor{};
    GetCursorPos(&cursor);
    const bool modern = state.version >= NOTIFYICON_VERSION_4;
    const WPARAM wparam = modern ? MAKEWPARAM(cursor.x, cursor.y) : state.id;
    const LPARAM lparam = modern ? MAKELPARAM(message, state.id) : static_cast<LPARAM>(message);
    // Our own icon is a window on this thread, which would be run here and now,
    // inside the click: what it does (a menu with its own message loop) closes
    // the panel being clicked and takes the program down. Queue it instead.
    DWORD process = 0;
    if (GetWindowThreadProcessId(window, &process) == GetCurrentThreadId())
        PostMessageW(window, state.callback, wparam, lparam);
    else
        SendNotifyMessageW(window, state.callback, wparam, lparam);
}

void SystemTrayItem::activate() {
    DWORD process = 0;
    GetWindowThreadProcessId(reinterpret_cast<HWND>(state.window), &process);
    AllowSetForegroundWindow(process);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool again = now - m_lastClick < static_cast<qint64>(GetDoubleClickTime());
    m_lastClick = again ? 0 : now;
    post(again ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN);
    post(WM_LBUTTONUP);
    if (state.version >= NOTIFYICON_VERSION)
        post(NIN_SELECT);
}

void SystemTrayItem::secondaryActivate() {
    DWORD process = 0;
    GetWindowThreadProcessId(reinterpret_cast<HWND>(state.window), &process);
    AllowSetForegroundWindow(process);
    post(WM_RBUTTONDOWN);
    post(WM_RBUTTONUP);
    if (state.version >= NOTIFYICON_VERSION)
        post(WM_CONTEXTMENU);
}

// ── SystemTray ───────────────────────────────────────────────────────────────

SystemTray::SystemTray(QObject* parent)
    : QObject(parent)
    , m_items(new qs::shim::ObjectModel(this)) {}

SystemTray::~SystemTray() {
    trayInstance = nullptr;
    if (m_host)
        DestroyWindow(reinterpret_cast<HWND>(m_host));
}

SystemTray* SystemTray::create(QQmlEngine* engine, QJSEngine* jsEngine) {
    Q_UNUSED(jsEngine);
    auto* instance = new SystemTray(engine);
    QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
    instance->m_images = new TrayImages;
    engine->addImageProvider(u"caelestia-tray"_s, instance->m_images);
    if (qEnvironmentVariableIntValue("CAELESTIA_TRAY_HOST") == 1)
        instance->startHost();
    return instance;
}

qs::shim::ObjectModel* SystemTray::items() const {
    return m_items;
}

void SystemTray::startHost() {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = &hostProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"Shell_TrayWnd";
    RegisterClassW(&windowClass);
    const HWND host = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, windowClass.lpszClassName, L"", WS_POPUP, 0, 0,
        0, 0, nullptr, nullptr, windowClass.hInstance, nullptr);
    if (!host) {
        qCWarning(lcTray) << "could not create the tray host; app icons will not show";
        return;
    }
    m_host = reinterpret_cast<quintptr>(host);
    trayInstance = this;
    // Apps running as administrator are allowed to reach us too.
    ChangeWindowMessageFilterEx(host, WM_COPYDATA, MSGFLT_ALLOW, nullptr);

    // Stay in front of Explorer's taskbar, so lookups by name find us first.
    // What an app says while we are behind goes to Explorer alone and is lost
    // to us, so look often.
    auto* keeper = new QTimer(this);
    keeper->setInterval(100);
    connect(keeper, &QTimer::timeout, this, &SystemTray::keepFirst);
    keeper->start();
    auto* sweeper = new QTimer(this);
    sweeper->setInterval(1000);
    connect(sweeper, &QTimer::timeout, this, &SystemTray::dropDeadIcons);
    sweeper->start();

    // The same announcement Explorer makes when it starts: apps add their icons again.
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    announce();
    // Once more when the shell has settled, and again after signing in, when
    // many apps are still on their way up: an app that answers while Explorer's
    // taskbar is being put away, or before it is ready, would be missed.
    for (const int later : { 4000, 20000, 60000 })
        QTimer::singleShot(later, this, &SystemTray::announce);
}

void SystemTray::keepFirst() {
    const HWND host = reinterpret_cast<HWND>(m_host);
    if (FindWindowW(L"Shell_TrayWnd", nullptr) == host)
        return;
    SetWindowPos(host, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    // Something may have been said to Explorer meanwhile. Not more than once a
    // minute: some apps redraw their icon when asked.
    if (QDateTime::currentMSecsSinceEpoch() - m_announced > 60000)
        announce();
}

void SystemTray::announce() {
    m_announced = QDateTime::currentMSecsSinceEpoch();
    keepFirst();
    SendNotifyMessageW(HWND_BROADCAST, taskbarCreated, 0, 0);
}

void SystemTray::apply(quint32 message, quint32 fields, const TrayIconState& update) {
    qsizetype index = -1;
    for (qsizetype i = 0; i < m_list.size(); ++i) {
        const TrayIconState& held = m_list[i]->state;
        if (!update.guid.isEmpty() ? held.guid == update.guid : held.window == update.window && held.id == update.id) {
            index = i;
            break;
        }
    }

    if (message == NIM_DELETE) {
        if (index >= 0) {
            auto* item = m_list.takeAt(index);
            m_images->remove(item->m_id);
            publish();
            item->deleteLater();
        }
        return;
    }
    if (message == NIM_SETVERSION) {
        if (index >= 0)
            m_list[index]->state.version = update.version;
        return;
    }
    if (message != NIM_ADD && message != NIM_MODIFY)
        return;

    const bool added = index < 0;
    SystemTrayItem* item = added ? new SystemTrayItem(this) : m_list[index];
    TrayIconState& state = item->state;
    if (added) {
        state.window = update.window;
        state.id = update.id;
        state.guid = update.guid;
        // Stable across restarts, so a hidden icon stays hidden.
        const QString program = programName(reinterpret_cast<HWND>(update.window));
        QString key = program;
        for (int n = 2; std::any_of(m_list.cbegin(), m_list.cend(), [&key](auto* other) { return other->m_id == key; }); ++n)
            key = u"%1-%2"_s.arg(program).arg(n);
        item->m_id = key;
        item->m_title = program;
    }
    if (fields & NIF_MESSAGE)
        state.callback = update.callback;
    if (fields & NIF_TIP) {
        state.tooltip = update.tooltip;
        if (!update.tooltip.isEmpty())
            item->m_title = update.tooltip;
    }
    if (!(fields & kVisibilityUnsaid))
        item->m_status = update.hidden ? Status::Passive : Status::Active;
    if ((fields & NIF_ICON) && !update.image.isNull() && update.image != state.image) {
        state.image = update.image;
        m_images->set(item->m_id, state.image);
        item->m_icon = u"image://caelestia-tray/%1/%2"_s.arg(item->m_id).arg(++m_serial);
    }

    if (added) {
        qCInfo(lcTray) << "icon from" << item->m_id << (item->m_status == Status::Passive ? "(hidden)" : "");
        m_list.append(item);
        publish();
    } else {
        emit item->changed();
    }
}

void SystemTray::dropDeadIcons() {
    // An app that crashed never says goodbye.
    QList<SystemTrayItem*> dead;
    for (auto* item : std::as_const(m_list)) {
        if (!IsWindow(reinterpret_cast<HWND>(item->state.window)))
            dead.append(item);
    }
    if (dead.isEmpty())
        return;
    for (auto* item : std::as_const(dead)) {
        m_list.removeOne(item);
        m_images->remove(item->m_id);
    }
    publish();
    for (auto* item : std::as_const(dead))
        item->deleteLater();
}

void SystemTray::publish() {
    QList<QObject*> objects;
    for (auto* item : std::as_const(m_list))
        objects.append(item);
    m_items->setObjects(objects);
}

} // namespace qs::services::shim
