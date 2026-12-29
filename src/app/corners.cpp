#include "corners.hpp"

#include "corners/protocol.hpp"
#include "wm/transition.hpp"

#include <qcoreapplication.h>
#include <qdebug.h>
#include <qdir.h>
#include <qfile.h>
#include <qtimer.h>

#include <windows.h>
#include <objbase.h>
#include <sddl.h>
#include <shellapi.h>
#include <shlobj.h>

namespace app::corners {

using Qt::StringLiterals::operator""_s;

namespace {

QString programFolder() {
    PWSTR path = nullptr;
    QString folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &path)))
        folder = QDir::fromNativeSeparators(QString::fromWCharArray(path));
    CoTaskMemFree(path);
    return folder + u'/' + QString::fromWCharArray(::corners::kFolder);
}

QString helperIn(const QString& folder) {
    return folder + u'/' + QString::fromWCharArray(::corners::kHelperExe);
}

QByteArray contents(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}


// Runs a program as an administrator and waits; false if it could not or did
// not succeed.
bool asAdministrator(const QString& program, const QString& arguments) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring file = QDir::toNativeSeparators(program).toStdWString();
    const std::wstring parameters = arguments.toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.lpVerb = L"runas";
    info.lpFile = file.c_str();
    info.lpParameters = parameters.c_str();
    info.nShow = SW_SHOWNORMAL;
    DWORD code = 1;
    if (ShellExecuteExW(&info) && info.hProcess) {
        WaitForSingleObject(info.hProcess, INFINITE);
        GetExitCodeProcess(info.hProcess, &code);
        CloseHandle(info.hProcess);
    } else {
        code = GetLastError();
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    if (code != 0)
        qWarning() << "[Corners]" << program << arguments << "ended with" << code;
    return code == 0;
}

bool helperRunning() {
    const HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, ::corners::kHelper);
    if (mutex)
        CloseHandle(mutex);
    return mutex != nullptr;
}

// Through the task, which needs no permission.
void startHelper() {
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(system) + L"\\schtasks.exe\" /run /tn \"" + ::corners::kTask + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup,
            &process)) {
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
    }
}

} // namespace

bool installed() {
    return QFile::exists(helperIn(programFolder()));
}

bool current(const QString& folder) {
    const QString there = programFolder();
    QFile name(there + u"/library.txt"_s);
    if (!name.open(QIODevice::ReadOnly))
        return false;
    QString library = QString::fromUtf8(name.readAll()).trimmed();
    library.remove(QChar(0xFEFF));
    return contents(helperIn(there)) == contents(helperIn(folder))
        && contents(there + u'/' + library) == contents(folder + u'/' + QString::fromWCharArray(::corners::kHookDll));
}

QString userSid() {
    HANDLE token = nullptr;
    QString sid;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        BYTE user[256]{};
        DWORD size = sizeof(user);
        LPWSTR text = nullptr;
        if (GetTokenInformation(token, TokenUser, user, size, &size)
            && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user)->User.Sid, &text)) {
            sid = QString::fromWCharArray(text);
            LocalFree(text);
        }
        CloseHandle(token);
    }
    return sid;
}

bool setUp(const QString& folder) {
    return asAdministrator(helperIn(folder), u"--install "_s + userSid());
}

bool takeAway() {
    return asAdministrator(helperIn(programFolder()), u"--remove"_s);
}

void apply(bool on, int radius) {
    static HANDLE shell = nullptr;
    static HANDLE changed = nullptr;
    static ::corners::State* state = nullptr;
    static bool holding = false;

    const bool active = on && installed();
    wm::transition::setCornerRadius(active ? radius : 8);
    if (!active && !state)
        return; // never asked for

    if (!state) {
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        ConvertStringSecurityDescriptorToSecurityDescriptorW(
            ::corners::kAccess, SDDL_REVISION_1, &descriptor, nullptr);
        SECURITY_ATTRIBUTES attributes{ sizeof(attributes), descriptor, FALSE };
        const HANDLE section = CreateFileMappingW(INVALID_HANDLE_VALUE, &attributes, PAGE_READWRITE, 0,
            sizeof(::corners::State), ::corners::kState);
        if (section)
            state = static_cast<::corners::State*>(
                MapViewOfFile(section, FILE_MAP_WRITE, 0, 0, sizeof(::corners::State)));
        changed = CreateEventW(&attributes, FALSE, FALSE, ::corners::kChanged);
        shell = CreateMutexW(&attributes, FALSE, ::corners::kShell);
        LocalFree(descriptor);
        if (!state || !changed || !shell) {
            qWarning() << "[Corners] could not be asked for, error" << GetLastError();
            state = nullptr;
            return;
        }
    }

    state->radius = active ? radius : -1;
    // Held while they are wanted; Windows lets go of it for us if we die.
    if (active && !holding) {
        const DWORD result = WaitForSingleObject(shell, 1000);
        holding = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
    } else if (!active && holding) {
        ReleaseMutex(shell);
        holding = false;
    }
    SetEvent(changed);
    if (active && !helperRunning()) {
        startHelper();
        // One that was just leaving may have been in the way.
        QTimer::singleShot(4000, qApp, [] {
            if (holding && !helperRunning())
                startHelper();
        });
    }
}

} // namespace app::corners
