#include "taskbar.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qprocess.h>
#include <qsettings.h>
#include <qtimer.h>

#include <windows.h>
#include <shellapi.h>

#include "quickshell/explorer.hpp"

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

// Explorer's auto-hide setting from before we changed it. Saved to disk so a
// crash cannot make "hidden" the state that gets restored later.
constexpr auto kStateKey = u"taskbarState";

QTimer* keeper = nullptr;
HWINEVENTHOOK shown = nullptr;

template <typename F>
void forEachTaskbar(F apply) {
    if (const HWND primary = qs::shim::explorerTaskbar())
        apply(primary);
    for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr));)
        apply(bar);
}

void setState(LPARAM state) {
    const HWND primary = qs::shim::explorerTaskbar();
    if (!primary)
        return;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = primary;
    data.lParam = state;
    SHAppBarMessage(ABM_SETSTATE, &data);
}

LPARAM currentState() {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    return static_cast<LPARAM>(SHAppBarMessage(ABM_GETSTATE, &data));
}

void putAway() {
    bool shown = false;
    forEachTaskbar([&shown](HWND bar) { shown = shown || IsWindowVisible(bar); });
    if (!shown)
        return;
    // Auto-hide gives the screen space back; hiding the window removes the
    // sliver and the hover pop-up.
    if (!(currentState() & ABS_AUTOHIDE))
        setState(ABS_AUTOHIDE);
    forEachTaskbar([](HWND bar) { ShowWindow(bar, SW_HIDE); });
}

// Explorer showing its bar again (a Win key combination, an app flashing for
// attention): hidden again before it has been drawn.
void CALLBACK onShown(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    wchar_t name[32]{};
    GetClassNameW(window, name, 31);
    // Not the shell's own stand-in of the same name, which takes the app icons.
    if (wcscmp(name, L"Shell_SecondaryTrayWnd") == 0
        || (wcscmp(name, L"Shell_TrayWnd") == 0 && window == qs::shim::explorerTaskbar()))
        ShowWindow(window, SW_HIDE);
}

} // namespace

void hideTaskbar() {
    if (keeper || !qs::shim::explorerTaskbar())
        return;
    QSettings settings;
    if (!settings.contains(QString::fromUtf16(kStateKey)))
        settings.setValue(QString::fromUtf16(kStateKey), static_cast<int>(currentState()));
    settings.sync();

    QProcess::startDetached(QCoreApplication::applicationDirPath() + u"/vaelestia-host.exe"_s,
        { u"--guard"_s, QString::number(QCoreApplication::applicationPid()),
            settings.value(QString::fromUtf16(kStateKey)).toString() });

    putAway();
    shown = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, &onShown, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    // Explorer shows the bar again on its own: after a restart, a display
    // change, or some Win key combinations.
    keeper = new QTimer(qApp);
    keeper->setInterval(500);
    QObject::connect(keeper, &QTimer::timeout, keeper, &putAway);
    keeper->start();
}

void restoreTaskbar() {
    delete keeper;
    keeper = nullptr;
    if (shown)
        UnhookWinEvent(shown);
    shown = nullptr;
    QSettings settings;
    if (!settings.contains(QString::fromUtf16(kStateKey)))
        return;
    setState(static_cast<LPARAM>(settings.value(QString::fromUtf16(kStateKey)).toInt()));
    forEachTaskbar([](HWND bar) { ShowWindow(bar, SW_SHOWNA); });
    settings.remove(QString::fromUtf16(kStateKey));
}

} // namespace app
