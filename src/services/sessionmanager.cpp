#include "sessionmanager.hpp"

#include <qcoreapplication.h>
#include <qhash.h>
#include <qloggingcategory.h>

#include <windows.h>
#include <powrprof.h>
#include <reason.h>

#include "core/toaster.hpp"
#include "util/i18n.hpp"

namespace caelestia::shell::services {

using Qt::StringLiterals::operator""_s;
using util::i18n::mark;

namespace {

Q_LOGGING_CATEGORY(lcSessionManager, "caelestia.services.sessionmanager", QtInfoMsg)

void enableShutdownPrivilege() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return;
    TOKEN_PRIVILEGES privileges{};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (LookupPrivilegeValueW(nullptr, L"SeShutdownPrivilege", &privileges.Privileges[0].Luid))
        AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr);
    CloseHandle(token);
}

void exitWindows(UINT flags) {
    enableShutdownPrivilege();
    if (!ExitWindowsEx(flags, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER))
        qCWarning(lcSessionManager) << "ExitWindowsEx failed, error" << GetLastError();
}

} // namespace

SessionManager::SessionManager(QObject* parent)
    : QObject(parent) {
    if (auto* app = QCoreApplication::instance())
        app->installNativeEventFilter(this);
}

SessionManager::~SessionManager() {
    if (auto* app = QCoreApplication::instance())
        app->removeNativeEventFilter(this);
}

bool SessionManager::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) {
    Q_UNUSED(eventType);
    Q_UNUSED(result);
    const auto* msg = static_cast<const MSG*>(message);
    if (msg->message == WM_POWERBROADCAST) {
        if (msg->wParam == PBT_APMSUSPEND)
            emit aboutToSleep();
        else if (msg->wParam == PBT_APMRESUMEAUTOMATIC)
            emit resumed();
    }
    return false;
}

bool SessionManager::exec(const QStringList& command) {
    if (command.isEmpty())
        return false;

    static const QHash<QString, void (SessionManager::*)()> k_cmds = {
        { u"logout"_s, &SessionManager::logout },
        { u"suspend"_s, &SessionManager::suspend },
        { u"suspendthenhibernate"_s, &SessionManager::suspendThenHibernate },
        { u"hibernate"_s, &SessionManager::hibernate },
        { u"poweroff"_s, &SessionManager::poweroff },
        { u"reboot"_s, &SessionManager::reboot },
    };

    // Accept the same aliases upstream does, so an existing config keeps working.
    auto cmd = command.first();
    if ((cmd == u"systemctl"_s || cmd == u"loginctl"_s) && command.size() == 2)
        cmd = command.at(1);
    if (cmd == u"loginctl"_s && command.size() == 3 && command.at(1) == u"terminate-user"_s && command.at(2).isEmpty())
        cmd = u"logout"_s;
    cmd = cmd.remove(u'-').remove(u'_').toLower();

    const auto method = k_cmds.value(cmd, nullptr);
    if (!method)
        return false;
    (this->*method)();
    return true;
}

bool SessionManager::allowed(const QString& action) const {
    if (qEnvironmentVariableIntValue("CAELESTIA_ALLOW_SESSION_ACTIONS") == 1)
        return true;
    qCWarning(lcSessionManager) << "Blocked" << action << "- allow power actions in the tray menu";
    Toaster::instance()->toast(mark(u"Session action blocked"_s),
        mark(u"Turn on \"Allow power actions\" in the tray menu to use this."_s), u"warning"_s, Toast::Type::Warning);
    return false;
}

void SessionManager::logout() {
    if (allowed(u"logout"_s))
        exitWindows(EWX_LOGOFF);
}

void SessionManager::suspend() {
    if (allowed(u"suspend"_s)) {
        enableShutdownPrivilege();
        SetSuspendState(FALSE, FALSE, FALSE);
    }
}

void SessionManager::suspendThenHibernate() {
    suspend();
}

void SessionManager::hibernate() {
    if (allowed(u"hibernate"_s)) {
        enableShutdownPrivilege();
        SetSuspendState(TRUE, FALSE, FALSE);
    }
}

void SessionManager::poweroff() {
    if (allowed(u"poweroff"_s))
        exitWindows(EWX_POWEROFF);
}

void SessionManager::reboot() {
    if (allowed(u"reboot"_s))
        exitWindows(EWX_REBOOT);
}

void SessionManager::lockWorkstation() {
    LockWorkStation();
}

} // namespace caelestia::shell::services
