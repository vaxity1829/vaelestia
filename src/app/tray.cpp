#include "tray.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qimage.h>
#include <qpainter.h>
#include <qprocess.h>
#include <qscreen.h>
#include <qsettings.h>
#include <qstandardpaths.h>
#include <qthread.h>
#include <qtimer.h>

#include <windows.h>
#include <shellapi.h>

#include "config/rootnodes.hpp"
#include "settings/common.hpp"
#include "quickshell/explorer.hpp"
#include "corners.hpp"
#include "desktop.hpp"
#include "desktopui.hpp"
#include "media.hpp"
#include "minimize.hpp"
#include "quickshell/io/ipchandler.hpp"
#include "taskbar.hpp"
#include "winkey.hpp"
#include "windows/winshell.hpp"
#include "wm/tiling.hpp"
#include "wm/wm.hpp"

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr auto kMutexName = L"Local\\CaelestiaShellWindows";
constexpr auto kWindowClass = L"caelestia-tray";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr ULONG_PTR kCommandData = 0xCAE1;
constexpr auto kRunKey = u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto kRunValue = u"CaelestiaShell";
constexpr auto kUninstallKey = u"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vaelestia";
// vaelestia-host starts us again when we leave with this.
constexpr int kRestartCode = 42;

// Both default to off: a shell you are trying out must not shut the PC down.
constexpr auto kPowerKey = u"allowPowerActions";
constexpr auto kIdleKey = u"idleActions";
// These default to on.
constexpr auto kWindowsKey = u"windowsKeyOpensLauncher";
constexpr auto kTaskbarKey = u"hideTaskbar";
constexpr auto kMinimizeKey = u"keepFromMinimising";
constexpr auto kBindsKey = u"windowShortcuts";
constexpr auto kCornersKey = u"roundCorners";
// Not "tiling": 0.2.0's first attempt, removed again, left an "off" saved under that.
constexpr auto kTilingKey = u"hyprlandTiling";
constexpr auto kDesktopMenuKey = u"desktopMenu";
// Settings > Wallpaper & style: Windows' own wallpaper follows the shell's.
constexpr auto kWindowsWallpaperKey = u"wallpaperToWindows";

// The mini taskbar (shims/qs/modules/drawers/Dock.qml): its switches, with
// what each starts as, and its two sizes with their limits.
struct Switch {
    const char16_t* key;
    bool fallback;
};
constexpr Switch kDockSwitches[] = {
    { u"dockEnabled", true },
    { u"dockAlwaysVisible", false },
    { u"dockMagnify", true },
    { u"dockOverFullscreen", true },
    { u"dockPeek", true },
    { u"dockLauncher", false },
};
// Settings > Experiments (shims/qs/modules/widgets/RustEdition.qml).
constexpr Switch kExperiments[] = {
    { u"rustEdition", false },
    // Its parts, each to be tried on its own.
    { u"rustVisualiser", true },
    { u"rustLyrics", true },
    { u"rustSystem", true },
    { u"rustMedia", true },
};
struct Number {
    const char16_t* key;
    int fallback;
    int least;
    int most;
};
constexpr Number kDockNumbers[] = {
    { u"dockIconSize", 28, 20, 48 }, // pixels
    { u"dockMagnification", 160, 120, 200 }, // percent
};
// To off.
constexpr auto kReplaceKey = u"replaceExplorer";
// Not a setting of our own: the Run value.
constexpr auto kAutostartKey = u"startWithWindows";
constexpr auto kPowerVariable = "CAELESTIA_ALLOW_SESSION_ACTIONS";
constexpr auto kIdleVariable = "CAELESTIA_IDLE_ACTIONS";

enum Item : UINT {
    Launcher = 1,
    Dashboard,
    Settings,
    Hotkeys,
    PowerActions,
    IdleActions,
    Autostart,
    WindowsKey,
    Shortcuts,
    HideTaskbar,
    BlockMinimize,
    ReplaceShell,
    RoundCorners,
    Tiling,
    DesktopMenu,
    EditWidgets,
    ShowGuide,
    Restart,
    Quit
};

UINT taskbarCreated = 0;

bool startsWithWindows() {
    return QSettings(QString::fromUtf16(kRunKey), QSettings::NativeFormat).contains(QString::fromUtf16(kRunValue));
}

void setStartsWithWindows(bool start) {
    QSettings run(QString::fromUtf16(kRunKey), QSettings::NativeFormat);
    if (start)
        run.setValue(QString::fromUtf16(kRunValue),
            u'"' + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + u'"');
    else
        run.remove(QString::fromUtf16(kRunValue));
}

bool isOn(const char16_t* key, bool otherwise = false) {
    return QSettings().value(QString::fromUtf16(key), otherwise).toBool();
}

// Whether this is the copy the installer put there, and not one being tried out.
bool installedCopy() {
    const QString here = QDir::cleanPath(QCoreApplication::applicationDirPath());
    for (const auto* hive : { u"HKEY_CURRENT_USER", u"HKEY_LOCAL_MACHINE" }) {
        const QSettings entry(QString::fromUtf16(hive) + u'\\' + QString::fromUtf16(kUninstallKey),
            QSettings::NativeFormat);
        const QString there = entry.value(u"InstallLocation"_s).toString();
        if (!there.isEmpty() && here.compare(QDir::cleanPath(QDir::fromNativeSeparators(there)), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

// Replacing Explorer, Windows starts us itself (as vaelestia-host), and a Run
// value would only start a second copy.
void followReplacement() {
    const bool replacing = isOn(kReplaceKey);
    setWindowsShell(replacing, QCoreApplication::applicationDirPath());
    if (replacing)
        setStartsWithWindows(false);
}

// Every switch, as the tray menu and the Settings app show them.
QVariantMap options() {
    QVariantMap now;
    const auto add = [&now](const char16_t* key, bool value) { now.insert(QString::fromUtf16(key), value); };
    add(kReplaceKey, isOn(kReplaceKey));
    add(kTilingKey, isOn(kTilingKey, true));
    add(kCornersKey, isOn(kCornersKey, true) && corners::installed());
    add(kWindowsKey, isOn(kWindowsKey, true));
    add(kBindsKey, isOn(kBindsKey, true));
    add(kTaskbarKey, isOn(kTaskbarKey, true));
    add(kMinimizeKey, isOn(kMinimizeKey));
    add(kDesktopMenuKey, isOn(kDesktopMenuKey, true));
    add(kWindowsWallpaperKey, isOn(kWindowsWallpaperKey));
    add(kAutostartKey, isOn(kReplaceKey) || startsWithWindows());
    add(kPowerKey, isOn(kPowerKey, true));
    add(kIdleKey, isOn(kIdleKey, true));
    for (const Switch& option : kDockSwitches)
        add(option.key, isOn(option.key, option.fallback));
    for (const Switch& option : kExperiments)
        add(option.key, isOn(option.key, option.fallback));
    for (const Number& option : kDockNumbers) {
        const QString key = QString::fromUtf16(option.key);
        now.insert(key, qBound(option.least, QSettings().value(key, option.fallback).toInt(), option.most));
    }
    return now;
}

// Every window as round as the shell's own frame.
void roundWindows() {
    const auto* config = caelestia::shell::config::ConfigSingleton::instance();
    corners::apply(isOn(kCornersKey, true), config->border()->rounding());
}

// The first time, rounding has to be set up by an administrator: Windows asks,
// and the switch goes back off if the answer is no.
void setUpCorners() {
    static bool asking = false;
    if (asking)
        return;
    asking = true;
    const QString folder = QCoreApplication::applicationDirPath();
    QThread* thread = QThread::create([folder] {
        const bool worked = corners::setUp(folder);
        QMetaObject::invokeMethod(qApp, [worked] {
            asking = false;
            if (!worked)
                QSettings().setValue(QString::fromUtf16(kCornersKey), false);
            roundWindows();
            caelestia::win::WinShell::instance()->refresh();
        });
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void setOption(const QString& key, bool on) {
    if (key == QStringView(kCornersKey)) {
        QSettings().setValue(key, on);
        if (on && !corners::current(QCoreApplication::applicationDirPath()))
            setUpCorners();
        else
            roundWindows();
    } else if (key == QStringView(kAutostartKey)) {
        if (!isOn(kReplaceKey))
            setStartsWithWindows(on);
    } else {
        QSettings().setValue(key, on);
        applySettings();
        if (key == QStringView(kReplaceKey)) {
            // Turned off, it keeps starting with Windows as it did.
            followReplacement();
            if (!on)
                setStartsWithWindows(true);
        }
        applyDesktopSettings();
    }
    caelestia::win::WinShell::instance()->refresh();
}

// What the Settings app changes. The mini taskbar and the experiments read their
// own settings; the others have something to carry out.
void setFromSettings(const QString& key, const QVariant& value) {
    for (const Number& option : kDockNumbers) {
        if (key == QStringView(option.key)) {
            QSettings().setValue(key, qBound(option.least, value.toInt(), option.most));
            return;
        }
    }
    for (const Switch& option : kDockSwitches) {
        if (key == QStringView(option.key)) {
            QSettings().setValue(key, value.toBool());
            return;
        }
    }
    for (const Switch& option : kExperiments) {
        if (key == QStringView(option.key)) {
            QSettings().setValue(key, value.toBool());
            return;
        }
    }
    // Nothing to carry out here: the shell sends the next picture picked.
    if (key == QStringView(kWindowsWallpaperKey)) {
        QSettings().setValue(key, value.toBool());
        return;
    }
    setOption(key, value.toBool());
}

// What each Settings page changes in the shell's configuration: an option, or a
// whole part of it less what other pages look after.
struct Part {
    const char16_t* group;
    const char16_t* path;
    const char16_t* except = u"";
};
constexpr Part kParts[] = {
    { u"wallpaper", u"appearance" },
    { u"wallpaper", u"background" },
    { u"network", u"nexus.maxNetworksShown" },
    { u"network", u"nexus.networkRescanInterval" },
    { u"panels", u"bar" },
    { u"panels", u"dashboard", u"mediaUpdateInterval resourceUpdateInterval" },
    { u"panels", u"launcher", u"favouriteApps hiddenApps" },
    { u"panels", u"sidebar" },
    { u"panels", u"utilities", u"toasts maxToasts" },
    { u"dashboard", u"dashboard", u"mediaUpdateInterval resourceUpdateInterval" },
    { u"taskbar", u"bar" },
    { u"launcher", u"launcher", u"favouriteApps hiddenApps" },
    { u"sidebar", u"sidebar" },
    { u"utilities", u"utilities", u"toasts maxToasts" },
    { u"barWorkspaces", u"bar.workspaces" },
    { u"barActiveWindow", u"bar.activeWindow" },
    { u"barActiveWindow", u"bar.popouts.activeWindow" },
    { u"barTray", u"bar.tray" },
    { u"barTray", u"bar.popouts.tray" },
    { u"barStatusIcons", u"bar.statusIcons" },
    { u"barStatusIcons", u"bar.popouts.statusIcons" },
    { u"barClock", u"bar.clock" },
    { u"apps", u"general.apps" },
    { u"apps", u"launcher.favouriteApps" },
    { u"apps", u"launcher.hiddenApps" },
    { u"services", u"services", u"weatherLocation weatherUnits sensorUnits dataUnits clockFormat" },
    { u"services", u"nexus.networkRescanInterval" },
    { u"services", u"dashboard.mediaUpdateInterval" },
    { u"services", u"dashboard.resourceUpdateInterval" },
    { u"notifications", u"notifs" },
    { u"notifications", u"utilities.toasts" },
    { u"notifications", u"utilities.maxToasts" },
    { u"language", u"general.language" },
    { u"language", u"services.weatherLocation" },
    { u"language", u"services.weatherUnits" },
    { u"language", u"services.sensorUnits" },
    { u"language", u"services.dataUnits" },
    { u"language", u"services.clockFormat" },
};

void resetPart(const Part& part) {
    namespace settings = caelestia::shell::settings;
    settings::ObjectNode* node = caelestia::shell::config::ConfigSingleton::instance();
    QStringList keys = QString::fromUtf16(part.path).split(u'.');
    const QString last = keys.takeLast();
    for (const QString& key : keys) {
        node = qobject_cast<settings::ObjectNode*>(node->value(key).value<settings::Node*>());
        if (!node)
            return;
    }
    const QStringList except = QString::fromUtf16(part.except).split(u' ', Qt::SkipEmptyParts);
    if (except.isEmpty()) {
        node->resetOption(last);
        return;
    }
    auto* whole = qobject_cast<settings::ObjectNode*>(node->value(last).value<settings::Node*>());
    if (!whole)
        return;
    for (const auto& option : whole->schema().descriptors())
        if (!except.contains(option.key))
            whole->resetOption(option.key);
}

void forgetDockSettings() {
    QSettings stored;
    for (const Switch& option : kDockSwitches)
        stored.remove(QString::fromUtf16(option.key));
    for (const Number& option : kDockNumbers)
        stored.remove(QString::fromUtf16(option.key));
}

void forgetExperiments() {
    QSettings stored;
    for (const Switch& option : kExperiments)
        stored.remove(QString::fromUtf16(option.key));
}

// The wallpaper's colours, again: "dynamic" follows it.
void refreshColours() {
    QProcess::startDetached(QCoreApplication::applicationDirPath() + u"/caelestia.exe"_s, { u"scheme"_s, u"refresh"_s });
}

void resetColours() {
    // Colours follow the wallpaper again, once the change above has been saved.
    QTimer::singleShot(1500, qApp, [] {
        QProcess::startDetached(QCoreApplication::applicationDirPath() + u"/caelestia.exe"_s,
            { u"scheme"_s, u"set"_s, u"-n"_s, u"dynamic"_s, u"-m"_s, u"dark"_s, u"-v"_s, u"tonalspot"_s });
    });
}

// The Windows page's switches, as they come. Rounded corners are on, which asks
// for an administrator's permission if they were never set up. Replacing Explorer
// and starting with Windows are left as they are: they change how Windows signs
// in, and were chosen when installing.
void resetSwitches() {
    for (const auto& [key, on] : { std::pair(kCornersKey, true), std::pair(kWindowsKey, true),
             std::pair(kBindsKey, true), std::pair(kTaskbarKey, true), std::pair(kMinimizeKey, false),
             std::pair(kPowerKey, true), std::pair(kIdleKey, true), std::pair(kDesktopMenuKey, true),
             std::pair(kTilingKey, true) })
        setFromSettings(QString::fromUtf16(key), on);
}

// The Reset to default at the foot of a Settings page, by its group. About's has
// none: everything back to how it came.
void resetSettings(const QString& group) {
    namespace settings = caelestia::shell::settings;
    if (group == u"dock"_s) {
        forgetDockSettings();
        return;
    }
    if (group == u"windows"_s) {
        resetSwitches();
        return;
    }
    if (group == u"experiments"_s) {
        forgetExperiments();
        return;
    }
    if (!group.isEmpty()) {
        for (const Part& part : kParts)
            if (group == QStringView(part.group))
                resetPart(part);
        if (group == u"wallpaper"_s) {
            QSettings().remove(QString::fromUtf16(kWindowsWallpaperKey));
            resetColours();
        }
        return;
    }
    auto* config = caelestia::shell::config::ConfigSingleton::instance();
    for (const auto& option : config->schema().descriptors())
        config->resetOption(option.key);
    // What one screen has of its own goes too.
    for (const QScreen* screen : QGuiApplication::screens()) {
        auto* own = config->forScreen(screen->name());
        if (own->hasContent()) {
            const settings::WriteScope scope(own, settings::WriteOrigin::QmlReset);
            own->resetToDefaults();
        }
    }
    forgetDockSettings();
    forgetExperiments();
    QSettings().remove(QString::fromUtf16(kWindowsWallpaperKey));
    resetColours();
    resetSwitches();
}

void flip(const char16_t* key, bool otherwise) {
    const QString name = QString::fromUtf16(key);
    setOption(name, !options().value(name, otherwise).toBool());
}

NOTIFYICONDATAW iconData(HWND window) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = window;
    data.uID = 1;
    return data;
}

void showIcon(HWND window) {
    static const HICON icon = [] {
        const QImage logo(QCoreApplication::applicationDirPath() + u"/assets/logo.svg"_s);
        if (logo.isNull())
            return LoadIconW(nullptr, IDI_APPLICATION);
        const int size = GetSystemMetrics(SM_CXSMICON) * 2;
        QImage sized = logo.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                           .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        // The logo is near black, which vanishes on a dark bar.
        QPainter painter(&sized);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(sized.rect(), QColor(0xf2, 0xb8, 0xc6));
        painter.end();
        return sized.toHICON();
    }();
    NOTIFYICONDATAW data = iconData(window);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = kTrayMessage;
    data.hIcon = icon;
    wcscpy_s(data.szTip, L"Vaelestia Shell");
    Shell_NotifyIconW(NIM_ADD, &data);
}

void runItem(UINT item) {
    switch (item) {
    case Launcher:
        invoke(u"drawers.toggle:launcher"_s);
        break;
    case Dashboard:
        invoke(u"drawers.toggle:dashboard"_s);
        break;
    case Settings:
        invoke(u"nexus.open"_s);
        break;
    case Hotkeys: {
        const QString file = QDir::toNativeSeparators(
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + u"/shortcuts.json"_s);
        QProcess::startDetached(u"notepad.exe"_s, { file });
        break;
    }
    case PowerActions:
        flip(kPowerKey, true);
        break;
    case IdleActions:
        flip(kIdleKey, true);
        break;
    case Autostart:
        flip(kAutostartKey, false);
        break;
    case WindowsKey:
        flip(kWindowsKey, true);
        break;
    case Shortcuts:
        flip(kBindsKey, true);
        break;
    case HideTaskbar:
        flip(kTaskbarKey, true);
        break;
    case BlockMinimize:
        flip(kMinimizeKey, false);
        break;
    case ReplaceShell:
        flip(kReplaceKey, false);
        break;
    case RoundCorners:
        flip(kCornersKey, false);
        break;
    case Tiling:
        flip(kTilingKey, true);
        break;
    case DesktopMenu:
        flip(kDesktopMenuKey, true);
        break;
    case EditWidgets:
        invoke(u"widgets.edit"_s);
        break;
    case ShowGuide:
        invoke(u"guide.open"_s);
        break;
    case Restart:
        // Under vaelestia-host, it does the starting.
        if (qEnvironmentVariableIntValue("CAELESTIA_HOST") == 1) {
            QCoreApplication::exit(kRestartCode);
        } else {
            QProcess::startDetached(QCoreApplication::applicationFilePath(), { u"--restart"_s });
            QCoreApplication::quit();
        }
        break;
    case Quit:
        QCoreApplication::quit();
        break;
    default:
        break;
    }
}

void showMenu(HWND window) {
    const QSettings settings;
    const auto checked = [](bool on) { return MF_STRING | (on ? MF_CHECKED : MF_UNCHECKED); };

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, Launcher, L"Open launcher");
    AppendMenuW(menu, MF_STRING, Dashboard, L"Open dashboard");
    AppendMenuW(menu, MF_STRING, Settings, L"Shell settings");
    AppendMenuW(menu, MF_STRING, Hotkeys, L"Edit hotkeys");
    AppendMenuW(menu, MF_STRING, EditWidgets, L"Edit desktop widgets");
    AppendMenuW(menu, MF_STRING, ShowGuide, L"Guide");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, checked(settings.value(QString::fromUtf16(kPowerKey), true).toBool()), PowerActions,
        L"Allow power actions (shut down, sleep, log out)");
    AppendMenuW(menu, checked(settings.value(QString::fromUtf16(kIdleKey), true).toBool()), IdleActions,
        L"Run the shell's idle actions");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, checked(isOn(kWindowsKey, true)), WindowsKey, L"Windows key opens the launcher");
    AppendMenuW(menu, checked(isOn(kBindsKey, true)), Shortcuts, L"Window shortcuts (Win+1\x2026" L"0, Win+Q, Win+drag)");
    AppendMenuW(menu, checked(isOn(kTilingKey, true)), Tiling, L"Tile windows like Hyprland");
    const bool replacing = isOn(kReplaceKey);
    if (qs::shim::explorerTaskbar())
        AppendMenuW(menu, checked(replacing || isOn(kTaskbarKey, true)) | (replacing ? MF_GRAYED : 0u), HideTaskbar,
            L"Hide the Windows taskbar");
    AppendMenuW(menu, checked(isOn(kMinimizeKey)), BlockMinimize, L"Keep windows from minimising");
    AppendMenuW(menu, checked(replacing || startsWithWindows()) | (replacing ? MF_GRAYED : 0u), Autostart,
        L"Start with Windows");
    AppendMenuW(menu, checked(replacing), ReplaceShell, L"Replace Explorer's taskbar and menus");
    AppendMenuW(menu, checked(isOn(kCornersKey) && corners::installed()), RoundCorners,
        L"Round window corners like the shell's");
    AppendMenuW(menu, checked(isOn(kDesktopMenuKey, true)), DesktopMenu, L"Shell menu on the desktop's right click");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, Restart, L"Restart");
    AppendMenuW(menu, MF_STRING, Quit, L"Quit");

    POINT cursor{};
    GetCursorPos(&cursor);
    // Without this the menu does not close when the user clicks elsewhere.
    SetForegroundWindow(window);
    const UINT item = static_cast<UINT>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, window, nullptr));
    PostMessageW(window, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (item)
        QTimer::singleShot(0, qApp, [item] { runItem(item); });
}

LRESULT CALLBACK wndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == kTrayMessage) {
        if (lparam == WM_LBUTTONUP)
            QTimer::singleShot(0, qApp, [] { runItem(Launcher); });
        // Not from inside the message: the menu runs a loop of its own, and the
        // sender may be in the middle of something it cannot survive that.
        else if (lparam == WM_RBUTTONUP || lparam == WM_CONTEXTMENU)
            QTimer::singleShot(0, qApp, [window] { showMenu(window); });
        return 0;
    }
    // The installer and uninstaller ask this way (src/app/setup.cpp).
    static const UINT quitMessage = RegisterWindowMessageW(L"VaelestiaQuit");
    if (quitMessage && message == quitMessage) {
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        return 0;
    }
    if (message == WM_COPYDATA) {
        const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(lparam);
        if (data->dwData != kCommandData)
            return FALSE;
        const QString command = QString::fromUtf8(static_cast<const char*>(data->lpData), data->cbData);
        QTimer::singleShot(0, qApp, [command] { invoke(command); });
        return TRUE;
    }
    if (message == WM_SETTINGCHANGE && wparam == SPI_SETDESKWALLPAPER) {
        QTimer::singleShot(500, qApp, &refreshColours);
    }
    if (taskbarCreated && message == taskbarCreated) {
        showIcon(window); // Explorer restarted and forgot the icon
        hideWindowsVolume(false); // and its volume pop-up is a new window
        hideWindowsVolume(true);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

bool claimSingleInstance(const QString& command, bool restarting) {
    // Held until the process ends.
    const HANDLE mutex = CreateMutexW(nullptr, FALSE, kMutexName);
    if (!mutex || GetLastError() != ERROR_ALREADY_EXISTS) {
        WaitForSingleObject(mutex, 0);
        return true;
    }
    if (restarting) {
        const DWORD result = WaitForSingleObject(mutex, 15000);
        return result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
    }

    if (const HWND other = FindWindowW(kWindowClass, nullptr)) {
        DWORD process = 0;
        GetWindowThreadProcessId(other, &process);
        AllowSetForegroundWindow(process);
        QByteArray bytes = (command.isEmpty() ? u"drawers.toggle:launcher"_s : command).toUtf8();
        COPYDATASTRUCT data{};
        data.dwData = kCommandData;
        data.cbData = static_cast<DWORD>(bytes.size());
        data.lpData = bytes.data();
        DWORD_PTR reply = 0;
        SendMessageTimeoutW(other, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 3000, &reply);
    }
    CloseHandle(mutex);
    return false;
}

void applySettings() {
    const QSettings settings;
    qputenv(kPowerVariable, settings.value(QString::fromUtf16(kPowerKey), true).toBool() ? "1" : "0");
    qputenv(kIdleVariable, settings.value(QString::fromUtf16(kIdleKey), true).toBool() ? "1" : "0");
}

void installTray() {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = &wndProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = kWindowClass;
    RegisterClassW(&windowClass);
    // Hidden, but top-level: message-only windows miss the Explorer broadcast.
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, L"Vaelestia Shell", WS_POPUP, 0, 0, 0, 0,
        nullptr, nullptr, windowClass.hInstance, nullptr);
    if (!window)
        return;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    showIcon(window);
    // At the first start there are no colours yet, and the wallpaper may have
    // changed while the shell was not running.
    QTimer::singleShot(1500, qApp, &refreshColours);
    caelestia::win::WinShell::setProvider(&options, &setFromSettings, &resetSettings);
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [window] {
        NOTIFYICONDATAW data = iconData(window);
        Shell_NotifyIconW(NIM_DELETE, &data);
        DestroyWindow(window);
    });
}

void applyDesktopSettings() {
    static const bool connected = [] {
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
            removeInputHooks();
            stopDesktopMenu();
            guardPanels(false);
            hideWindowsVolume(false);
            stopWatchingBrightness();
            restoreTaskbar();
            blockMinimizing(false);
            corners::apply(false, 0);
            wm::stop(); // every workspace's windows come back
        });
        // A run that was killed may have left windows hidden.
        wm::tidyLeftovers();
        QProcess::startDetached(QCoreApplication::applicationDirPath() + u"/vaelestia-host.exe"_s,
            { u"--tidy"_s, QString::number(QCoreApplication::applicationPid()),
                QDir::toNativeSeparators(wm::leftoversFile()) });
        wm::start();
        QObject::connect(caelestia::shell::config::ConfigSingleton::instance()->border(),
            &caelestia::shell::config::BorderConfig::roundingChanged, qApp, &roundWindows);
        watchBrightness([](double level) { invoke(u"brightness.sync:%1"_s.arg(level)); });
        // The setting is what counts: Windows' own is brought into step.
        if (installedCopy())
            followReplacement();
        return true;
    }();
    Q_UNUSED(connected);

    const bool replacing = isOn(kReplaceKey);
    standInForDesktop(replacing);
    hideWindowsVolume(true); // the shell has its own, whatever else is on
    guardPanels(replacing, [](const char* name) { invoke(u"drawers.toggle:"_s + QLatin1String(name)); });

    setDesktopMenu(isOn(kDesktopMenuKey, true));
    installInputHooks([] { invoke(u"drawers.toggle:launcher"_s); },
        { .tapOpensLauncher = isOn(kWindowsKey, true), .binds = isOn(kBindsKey, true), .replacesExplorer = replacing,
            .openDrawer = [](const char* name) { invoke(u"drawers.toggle:"_s + QLatin1String(name)); } });

    blockMinimizing(isOn(kMinimizeKey));
    roundWindows();
    wm::tiling::setEnabled(isOn(kTilingKey, true));

    // Also restores a taskbar left hidden by a copy that did not get to.
    if (replacing || isOn(kTaskbarKey, true))
        hideTaskbar();
    else
        restoreTaskbar();
}

void invoke(const QString& command) {
    const QString name = command.section(u':', 0, 0);
    const QStringList args = command.contains(u':') ? QStringList{ command.section(u':', 1) } : QStringList();
    if (!qs::io::IpcHandler::call(name.section(u'.', 0, 0), name.section(u'.', 1), args))
        qWarning() << "[Shell] no such IPC function" << command;
}

} // namespace app
