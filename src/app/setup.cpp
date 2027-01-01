#include "setup.hpp"

#include "corners.hpp"
#include "desktopui.hpp"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QVersionNumber>

#include <windows.h>
#include <dwmapi.h>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <wrl/client.h>

#include <functional>

using Qt::StringLiterals::operator""_s;
using Microsoft::WRL::ComPtr;

namespace app {
namespace {

constexpr auto kShellExe = u"vaelestia-shell.exe";
constexpr auto kCleanupExe = u"vaelestia-cleanup.exe";
// What the installer put down, so that only that is ever taken away.
constexpr auto kManifest = u"vaelestia-install.txt";
constexpr auto kShortcut = u"/Vaelestia Shell.lnk";
constexpr auto kUninstallKey = u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vaelestia";
constexpr auto kUninstallSubKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vaelestia";
constexpr auto kRunKey = u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto kRunValue = u"CaelestiaShell";
constexpr auto kWinlogonKey = u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";
constexpr auto kAllUsersKey
    = u"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vaelestia";
// The running shell's hidden window (src/app/tray.cpp).
constexpr auto kTrayClass = L"caelestia-tray";
constexpr auto kQuitMessage = L"VaelestiaQuit";

// The installer's switches that are the shell's own settings, with what a
// first install starts them as.
struct Choice {
    const char16_t* option;
    const char16_t* setting;
    bool fallback;
};
constexpr Choice kChoices[] = {
    { u"replaceExplorer", u"replaceExplorer", false },
    { u"tiling", u"hyprlandTiling", true },
    { u"roundCorners", u"roundCorners", true },
    { u"windowsKey", u"windowsKeyOpensLauncher", true },
    { u"shortcuts", u"windowShortcuts", true },
    { u"hideTaskbar", u"hideTaskbar", true },
    { u"keepFromMinimising", u"keepFromMinimising", false },
    { u"powerActions", u"allowPowerActions", true },
    { u"idleActions", u"idleActions", true },
};

QString text(const char16_t* value) {
    return QString::fromUtf16(value);
}

QString knownFolder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    QString result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
        result = QDir::fromNativeSeparators(QString::fromWCharArray(path));
    CoTaskMemFree(path);
    return result;
}

// Starts a program as administrator, which Windows asks the user about.
// 0 is not a valid result for a program that did not start.
HANDLE runAsAdministrator(const QString& program, const QString& arguments, DWORD& error) {
    const std::wstring file = QDir::toNativeSeparators(program).toStdWString();
    const std::wstring parameters = arguments.toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.hwnd = GetActiveWindow();
    info.lpVerb = L"runas";
    info.lpFile = file.c_str();
    info.lpParameters = parameters.c_str();
    info.nShow = SW_SHOWNORMAL;
    error = 0;
    if (!ShellExecuteExW(&info)) {
        error = GetLastError();
        return nullptr;
    }
    return info.hProcess;
}

// One spelling of a path, long names and forward slashes, to compare with.
QString normalised(const QString& path) {
    const QString native = QDir::toNativeSeparators(path);
    wchar_t full[1024]{};
    const DWORD length = GetLongPathNameW(reinterpret_cast<const wchar_t*>(native.utf16()), full, 1024);
    return QDir::cleanPath(
        QDir::fromNativeSeparators(length > 0 && length < 1024 ? QString::fromWCharArray(full, length) : native));
}

bool inside(const QString& path, const QString& folder) {
    return !folder.isEmpty() && normalised(path).startsWith(normalised(folder) + u'/', Qt::CaseInsensitive);
}

QString quoted(const QString& path) {
    return u'"' + QDir::toNativeSeparators(path) + u'"';
}

QString processPath(DWORD id) {
    wchar_t path[1024]{};
    DWORD length = 1024;
    if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id)) {
        if (!QueryFullProcessImageNameW(process, 0, path, &length))
            length = 0;
        CloseHandle(process);
    } else {
        length = 0;
    }
    return QString::fromWCharArray(path, length);
}

// Waits for a process to leave by itself, then ends it.
void end(DWORD id, DWORD patience) {
    const HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, id);
    if (!process)
        return;
    if (WaitForSingleObject(process, patience) != WAIT_OBJECT_0) {
        TerminateProcess(process, 1);
        WaitForSingleObject(process, 5000);
    }
    CloseHandle(process);
}

bool runningShell(DWORD& id, HWND& window) {
    window = FindWindowW(kTrayClass, nullptr);
    id = 0;
    if (window)
        GetWindowThreadProcessId(window, &id);
    return id != 0;
}

// Asks the running shell to quit, so that it can put the desktop back as it
// found it. With a folder, only a shell started from there.
void stopShell(const QString& folder) {
    DWORD id = 0;
    HWND window = nullptr;
    if (!runningShell(id, window) || (!folder.isEmpty() && !inside(processPath(id), folder)))
        return;
    PostMessageW(window, RegisterWindowMessageW(kQuitMessage), 0, 0);
    end(id, 8000);
}

// Whatever else still runs from the folder holds its files open.
void stopProgramsIn(const QString& folder) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return;
    QList<DWORD> found;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (entry.th32ProcessID != GetCurrentProcessId() && entry.cntThreads > 0
            && inside(processPath(entry.th32ProcessID), folder))
            found << entry.th32ProcessID;
    }
    CloseHandle(snapshot);
    // The host takes a moment to tidy up after a shell that has quit.
    for (const DWORD id : std::as_const(found))
        end(id, 4000);
}

bool createShortcut(const QString& link, const QString& target) {
    ComPtr<IShellLinkW> shortcut;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shortcut)))
        || FAILED(shortcut.As(&file)))
        return false;
    const QString path = QDir::toNativeSeparators(target);
    const QString directory = QDir::toNativeSeparators(QFileInfo(target).path());
    shortcut->SetPath(reinterpret_cast<const wchar_t*>(path.utf16()));
    shortcut->SetWorkingDirectory(reinterpret_cast<const wchar_t*>(directory.utf16()));
    shortcut->SetDescription(L"Vaelestia Shell");
    return SUCCEEDED(file->Save(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(link).utf16()), TRUE));
}

QString shortcutTarget(const QString& link) {
    ComPtr<IShellLinkW> shortcut;
    ComPtr<IPersistFile> file;
    wchar_t path[MAX_PATH]{};
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shortcut)))
        || FAILED(shortcut.As(&file))
        || FAILED(file->Load(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(link).utf16()), STGM_READ))
        || FAILED(shortcut->GetPath(path, MAX_PATH, nullptr, SLGP_RAWPATH)))
        return {};
    return QString::fromWCharArray(path);
}

bool hasShortcut(QStandardPaths::StandardLocation place, const QString& folder) {
    return inside(shortcutTarget(QStandardPaths::writableLocation(place) + text(kShortcut)), folder);
}

// Makes the shortcut, or removes the one that leads into our folder.
void setShortcut(QStandardPaths::StandardLocation place, bool wanted, const QString& folder) {
    const QString link = QStandardPaths::writableLocation(place) + text(kShortcut);
    if (wanted)
        createShortcut(link, folder + u'/' + text(kShellExe));
    else if (inside(shortcutTarget(link), folder))
        QFile::remove(link);
}

QStringList readManifest(const QString& folder) {
    QFile file(folder + u'/' + text(kManifest));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).split(u'\n', Qt::SkipEmptyParts);
}

bool writeManifest(const QString& folder, const QStringList& files) {
    QFile file(folder + u'/' + text(kManifest));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(files.join(u'\n').toUtf8() + '\n') > 0;
}

// A file still in use cannot be deleted, but it can be moved out of the way.
bool clearFor(const QString& path) {
    if (!QFile::exists(path))
        return true;
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    if (QFile::remove(path))
        return true;
    return QFile::rename(path, u"%1.%2.stale"_s.arg(path).arg(GetTickCount64()));
}

void setupLog(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    static QMutex mutex;
    const QMutexLocker lock(&mutex);
    static QFile file(QDir::tempPath() + u"/vaelestia-setup.log"_s);
    if (!file.isOpen() && !file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.write(qFormatLogMessage(type, context, message).toUtf8() + '\n');
    file.flush();
}

} // namespace

Setup::Setup(bool uninstalling, QObject* parent)
    : QObject(parent)
    , m_uninstalling(uninstalling) {
    const QSettings entry(text(kUninstallKey), QSettings::NativeFormat);
    const QSettings everyone(text(kAllUsersKey), QSettings::NativeFormat);
    m_installedForAll = !everyone.value(u"InstallLocation"_s).toString().isEmpty();
    m_installedVersion = entry.value(u"DisplayVersion"_s).toString();
    if (m_installedVersion.isEmpty())
        m_installedVersion = everyone.value(u"DisplayVersion"_s).toString();
    m_installedFolder = entry.value(u"InstallLocation"_s).toString();
    if (m_installedFolder.isEmpty())
        m_installedFolder = everyone.value(u"InstallLocation"_s).toString();
    if (uninstalling) {
        m_folder = QCoreApplication::applicationDirPath();
    } else {
        const QString before = entry.value(u"InstallLocation"_s).toString();
        m_folder = before.isEmpty()
            ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/Programs/Vaelestia"_s
            : before;
    }
    m_folder = QDir::toNativeSeparators(m_folder);

    const QStringList arguments = QCoreApplication::arguments();
    const qsizetype from = arguments.indexOf(u"--from"_s);
    if (from >= 0 && from + 1 < arguments.size() && QFileInfo(arguments.at(from + 1)).isFile())
        m_setupFile = arguments.at(from + 1);

    // What is there stays, as the switches' first positions.
    const bool fresh = m_installedVersion.isEmpty();
    const bool starts = QSettings(text(kRunKey), QSettings::NativeFormat).contains(text(kRunValue));
    const bool sharedOnly = m_installedForAll && entry.value(u"InstallLocation"_s).toString().isEmpty();
    const auto shortcutThere = [&](QStandardPaths::StandardLocation place, REFKNOWNFOLDERID shared) {
        return sharedOnly ? QFile::exists(knownFolder(shared) + text(kShortcut)) : hasShortcut(place, m_folder);
    };
    m_defaults = {
        { u"scope"_s, sharedOnly ? u"all"_s : u"me"_s },
        { u"startMenu"_s, fresh || shortcutThere(QStandardPaths::ApplicationsLocation, FOLDERID_CommonPrograms) },
        { u"desktop"_s, !fresh && shortcutThere(QStandardPaths::DesktopLocation, FOLDERID_PublicDesktop) },
        { u"autostart"_s, fresh || starts },
    };
    const QSettings settings;
    for (const Choice& choice : kChoices)
        m_defaults.insert(
            text(choice.option), settings.value(text(choice.setting), choice.fallback).toBool());

    qint64 size = 0;
    QDirIterator walk(QCoreApplication::applicationDirPath(), QDir::Files, QDirIterator::Subdirectories);
    while (walk.hasNext()) {
        walk.next();
        size += walk.fileInfo().size();
    }
    m_requiredMB = int(size / (1024 * 1024)) + 1;

    DWORD id = 0;
    HWND window = nullptr;
    m_shellRunning = runningShell(id, window);
}

QString Setup::allUsersFolder() const {
    return QDir::toNativeSeparators(knownFolder(FOLDERID_ProgramFiles) + u"/Vaelestia"_s);
}

QString Setup::freeSpace(const QString& folder) const {
    QString path = QDir::cleanPath(QDir::fromNativeSeparators(folder.trimmed()));
    while (!path.isEmpty() && !QFileInfo::exists(path)) {
        const QString parent = QFileInfo(path).path();
        if (parent == path)
            break;
        path = parent;
    }
    ULARGE_INTEGER free{};
    const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
    if (path.isEmpty() || !GetDiskFreeSpaceExW(native.c_str(), &free, nullptr, nullptr))
        return {};
    return u"%1 GB free"_s.arg(double(free.QuadPart) / (1024.0 * 1024 * 1024), 0, 'f', 1);
}

void Setup::chooseFolder() {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return;
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(L"Where should Vaelestia go?");
    ComPtr<IShellItem> item;
    PWSTR chosen = nullptr;
    if (FAILED(dialog->Show(GetActiveWindow())) || FAILED(dialog->GetResult(&item))
        || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen)))
        return;
    QString path = QDir::fromNativeSeparators(QString::fromWCharArray(chosen));
    CoTaskMemFree(chosen);
    // A folder with things in it gets one of our own inside.
    const QDir folder(path);
    if (!folder.exists(text(kManifest))
        && !folder.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
        path = folder.filePath(u"Vaelestia"_s);
    setFolder(QDir::toNativeSeparators(path));
}

QString Setup::version() const {
    return QCoreApplication::applicationVersion();
}

bool Setup::downgrading() const {
    // Normalised, so that 1.2 and 1.2.0 are the same version.
    return QVersionNumber::fromString(m_installedVersion).normalized()
        > QVersionNumber::fromString(version()).normalized();
}

void Setup::setFolder(const QString& folder) {
    if (folder == m_folder)
        return;
    m_folder = folder;
    emit folderChanged();
}

QString Setup::folderProblem() const {
    const QString typed = m_folder.trimmed();
    if (typed.isEmpty())
        return u"Choose where to install."_s;
    const QString path = QDir::cleanPath(QDir::fromNativeSeparators(typed));
    if (!QDir::isAbsolutePath(path) || path.startsWith(u"//"_s))
        return u"Use a full path, like C:\\Apps\\Vaelestia."_s;
    if (QDir(path).isRoot())
        return u"Choose a folder, not a whole drive."_s;
    const QString own = QCoreApplication::applicationDirPath();
    if (!m_uninstalling && (inside(path, own) || normalised(path).compare(normalised(own), Qt::CaseInsensitive) == 0))
        return u"Choose a folder outside the setup's own."_s;
    if (QFileInfo(path).isFile())
        return u"That is a file."_s;
    const QDir folder(path);
    if (folder.exists() && !folder.exists(text(kManifest))
        && !folder.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
        return u"That folder already has other files in it."_s;
    return {};
}

// The colours the shell is using, when it has been run here before.
QVariantMap Setup::colours() const {
    QFile file(
        QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/caelestia/scheme.json"_s);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object().value(u"colours"_s).toObject();
    QVariantMap colours;
    for (auto it = all.begin(); it != all.end(); ++it)
        colours.insert(it.key(), QString(u'#' + it.value().toString()));
    return colours;
}

void Setup::report(const QString& step, double progress) {
    QMetaObject::invokeMethod(
        this,
        [this, step, progress] {
            m_step = step;
            m_progress = progress;
            emit progressChanged();
        },
        Qt::QueuedConnection);
}

void Setup::run(std::function<QString()> work) {
    if (m_state == Working)
        return;
    m_state = Working;
    m_error.clear();
    m_progress = 0;
    emit stateChanged();
    emit progressChanged();
    QThread* thread = QThread::create([this, work = std::move(work)] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const QString problem = work();
        CoUninitialize();
        if (!problem.isEmpty())
            qWarning() << "[Setup]" << problem;
        QMetaObject::invokeMethod(
            this,
            [this, problem] {
                m_error = problem;
                m_state = problem.isEmpty() ? Done : Failed;
                emit stateChanged();
            },
            Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

// `--setup --preview`: every page as it looks, and nothing on the PC changed.
bool Setup::preview() {
    if (!QCoreApplication::arguments().contains(u"--preview"_s))
        return false;
    run([this] {
        for (int i = 0; i <= 100; ++i) {
            report(u"Copying files"_s, i / 100.0);
            Sleep(60);
        }
        return QString();
    });
    return true;
}

void Setup::install(const QVariantMap& options) {
    if (m_uninstalling || preview())
        return;
    if (options.value(u"scope"_s).toString() == u"all"_s) {
        if (canInstallForAll())
            run([=, this] { return doInstallForAll(options); });
        return;
    }
    if (!folderProblem().isEmpty())
        return;
    const QString folder = QDir::cleanPath(QDir::fromNativeSeparators(m_folder.trimmed()));
    run([=, this] { return doInstall(folder, options); });
}

namespace {

// The shell's own switches, which it reads as it starts.
void keepChoices(const QVariantMap& options) {
    QSettings settings;
    for (const Choice& choice : kChoices) {
        if (options.contains(text(choice.option)))
            settings.setValue(text(choice.setting), options.value(text(choice.option)).toBool());
    }
    settings.sync();
}

void setStartsWithWindows(const QVariantMap& options, const QString& exe) {
    // Replacing Explorer, Windows starts it as its shell (through
    // vaelestia-host); otherwise the Run value does.
    const bool replacing = options.value(u"replaceExplorer"_s).toBool();
    setWindowsShell(replacing, QFileInfo(exe).path());
    QSettings start(text(kRunKey), QSettings::NativeFormat);
    if (!replacing && options.value(u"autostart"_s).toBool())
        start.setValue(text(kRunValue), quoted(exe));
    else
        start.remove(text(kRunValue));
}

// A copy installed for this user alone, which the one for everyone replaces.
void removeOwnCopy() {
    const QSettings entry(text(kUninstallKey), QSettings::NativeFormat);
    const QString folder = QDir::fromNativeSeparators(entry.value(u"InstallLocation"_s).toString());
    if (folder.isEmpty())
        return;
    stopProgramsIn(folder);
    for (const QString& file : readManifest(folder)) {
        const QString path = folder + u'/' + file;
        if (inside(path, folder) && QFile::remove(path))
            QDir(folder).rmpath(QFileInfo(file).path());
    }
    QFile::remove(folder + u'/' + text(kManifest));
    setShortcut(QStandardPaths::ApplicationsLocation, false, folder);
    setShortcut(QStandardPaths::DesktopLocation, false, folder);
    QDir().rmdir(folder);
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallSubKey);
}

} // namespace

QString Setup::doInstallForAll(const QVariantMap& options) {
    qInfo() << "[Setup] installing for everyone";
    report(u"Closing Vaelestia"_s, -1);
    stopShell({});

    report(u"Waiting for your permission"_s, -1);
    QString arguments = u"--system "_s + version();
    if (options.value(u"startMenu"_s).toBool())
        arguments += u" --startmenu"_s;
    if (options.value(u"desktop"_s).toBool())
        arguments += u" --desktop"_s;
    // Already an administrator, the worker can set the corners up too.
    if (options.value(u"roundCorners"_s).toBool() && !corners::current(QCoreApplication::applicationDirPath()))
        arguments += u" --corners "_s + corners::userSid();
    DWORD error = 0;
    const HANDLE worker = runAsAdministrator(m_setupFile, arguments, error);
    if (!worker) {
        return error == ERROR_CANCELLED
            ? u"Administrator permission was not given. Choose \"Just for me\" to install without it."_s
            : u"Windows could not start the setup as administrator (error %1)."_s.arg(error);
    }
    report(u"Installing for everyone"_s, -1);
    WaitForSingleObject(worker, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(worker, &code);
    CloseHandle(worker);
    if (code != 0) {
        return code == 4 ? u"%1 already has other files in it."_s.arg(allUsersFolder())
                         : u"Could not install for everyone (code %1)."_s.arg(code);
    }

    report(u"Applying your choices"_s, 0.96);
    removeOwnCopy();
    keepChoices(options);
    if (!corners::installed())
        QSettings().setValue(u"roundCorners"_s, false);
    const QString folder = QDir::fromNativeSeparators(allUsersFolder());
    setStartsWithWindows(options, folder + u'/' + text(kShellExe));
    QMetaObject::invokeMethod(this, [this] { setFolder(allUsersFolder()); }, Qt::QueuedConnection);
    report(u"Done"_s, 1);
    return {};
}

void Setup::uninstall(const QVariantMap& options) {
    // The installed copy removes itself; the installer removes the installed one.
    const QString folder = m_uninstalling ? QCoreApplication::applicationDirPath()
                                          : QDir::cleanPath(QDir::fromNativeSeparators(m_installedFolder));
    if (folder.isEmpty() || preview())
        return;
    m_removeSettings = options.value(u"settings"_s).toBool();
    // What "Replace Explorer" changed in Windows, before the record of it goes.
    // (The shell it named is put back by doUninstall.)
    standInForDesktop(false);
    m_removedFolder = folder;
    run([=, this] { return doUninstall(folder); });
}

QString Setup::doInstall(const QString& folder, const QVariantMap& options) {
    qInfo() << "[Setup] installing to" << folder;
    const bool startMenu = options.value(u"startMenu"_s).toBool();
    const bool desktop = options.value(u"desktop"_s).toBool();
    report(u"Getting ready"_s, 0);
    const QDir source(QCoreApplication::applicationDirPath());
    QStringList files;
    qint64 total = 0;
    QDirIterator walk(source.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (walk.hasNext()) {
        walk.next();
        files << source.relativeFilePath(walk.filePath());
        total += walk.fileInfo().size();
    }
    if (!files.contains(text(kShellExe)) || !files.contains(text(kCleanupExe)))
        return u"The setup's own files are incomplete. Download it again."_s;

    report(u"Closing Vaelestia"_s, 0.02);
    stopShell({});
    stopProgramsIn(folder);

    const QDir target(folder);
    if (!target.mkpath(u"."_s))
        return u"Could not create %1."_s.arg(QDir::toNativeSeparators(folder));
    // Listed before they are written: a half finished install can be removed or
    // repeated.
    const QStringList before = readManifest(folder);
    const QSet<QString> now(files.begin(), files.end());
    QStringList gone;
    for (const QString& file : before) {
        if (!now.contains(file) && file != text(kManifest))
            gone << file;
    }
    if (!writeManifest(folder, files + gone))
        return u"Could not write to %1."_s.arg(QDir::toNativeSeparators(folder));

    qint64 done = 0;
    for (const QString& file : std::as_const(files)) {
        const QString to = target.filePath(file);
        if (!QDir().mkpath(QFileInfo(to).path()) || !clearFor(to) || !QFile::copy(source.filePath(file), to))
            return u"Could not write %1."_s.arg(QDir::toNativeSeparators(to));
        done += QFileInfo(to).size();
        report(u"Copying files"_s, 0.05 + 0.88 * double(done) / double(std::max<qint64>(total, 1)));
    }
    // What an older version had and this one does not.
    for (const QString& file : std::as_const(gone)) {
        const QString old = target.filePath(file);
        if (inside(old, folder) && QFile::remove(old))
            target.rmpath(QFileInfo(file).path());
    }
    writeManifest(folder, files);

    report(u"Adding shortcuts"_s, 0.95);
    setShortcut(QStandardPaths::ApplicationsLocation, startMenu, folder);
    setShortcut(QStandardPaths::DesktopLocation, desktop, folder);
    const QString exe = folder + u'/' + text(kShellExe);
    setStartsWithWindows(options, exe);
    report(u"Applying your choices"_s, 0.97);
    keepChoices(options);
    // Rounding needs an administrator once, and again when its programs change.
    if (options.value(u"roundCorners"_s).toBool() && !corners::current(folder)) {
        report(u"Waiting for your permission"_s, -1);
        if (!corners::setUp(folder))
            QSettings().setValue(u"roundCorners"_s, false);
    }

    report(u"Registering"_s, 0.98);
    QSettings entry(text(kUninstallKey), QSettings::NativeFormat);
    entry.setValue(u"DisplayName"_s, u"Vaelestia"_s);
    entry.setValue(u"DisplayVersion"_s, version());
    entry.setValue(u"Publisher"_s, u"Vaxity1829"_s);
    entry.setValue(u"InstallLocation"_s, QDir::toNativeSeparators(folder));
    entry.setValue(u"DisplayIcon"_s, QDir::toNativeSeparators(exe));
    entry.setValue(u"UninstallString"_s, quoted(exe) + u" --uninstall"_s);
    entry.setValue(u"InstallDate"_s, QDate::currentDate().toString(u"yyyyMMdd"_s));
    entry.setValue(u"EstimatedSize"_s, int(total / 1024));
    entry.setValue(u"NoModify"_s, 1);
    entry.setValue(u"NoRepair"_s, 1);
    entry.sync();
    if (entry.status() != QSettings::NoError)
        return u"Could not add Vaelestia to the list of installed apps."_s;
    report(u"Done"_s, 1);
    return {};
}

QString Setup::doUninstall(const QString& folder) {
    qInfo() << "[Setup] removing from" << folder;
    report(u"Closing Vaelestia"_s, 0.1);
    stopShell(folder);
    stopProgramsIn(folder);

    // Left pointing at a deleted program, the next sign-in would be a black screen.
    report(u"Putting Windows back"_s, 0.45);
    const QString native = QDir::toNativeSeparators(folder);
    const auto replaced = [&native] {
        return QSettings(text(kWinlogonKey), QSettings::NativeFormat)
            .value(u"Shell"_s)
            .toString()
            .contains(native, Qt::CaseInsensitive);
    };
    if (replaced()) {
        QProcess::execute(folder + u"/vaelestia-host.exe"_s, { u"--disable"_s });
        if (replaced())
            return u"Could not give the desktop back to Explorer. Run \"vaelestia-host.exe --restore\" from the "
                   "install folder, then try again."_s;
    }
    QSettings start(text(kRunKey), QSettings::NativeFormat);
    if (start.value(text(kRunValue)).toString().contains(native, Qt::CaseInsensitive))
        start.remove(text(kRunValue));

    if (inside(folder, knownFolder(FOLDERID_ProgramFiles))) {
        // (The helper takes the corners' administrator part with it.)
        // The files, shortcuts and entry belong to everyone: the helper beside
        // them takes them, as administrator, once this process has ended.
        report(u"Waiting for your permission"_s, -1);
        DWORD error = 0;
        const HANDLE helper = runAsAdministrator(
            folder + u'/' + text(kCleanupExe), u"--remove-system %1"_s.arg(GetCurrentProcessId()), error);
        if (!helper)
            return u"Administrator permission is needed to remove the copy installed for everyone."_s;
        CloseHandle(helper);
        if (m_removeSettings) {
            // Here and not there: the administrator can be someone else.
            QSettings().clear();
            const QString home = QDir::homePath();
            for (const QString& path : { QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                         + u"/caelestia"_s,
                     QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/caelestia"_s,
                     home + u"/.cache/caelestia"_s, home + u"/.local/share/caelestia"_s })
                QDir(path).removeRecursively();
        }
        report(u"Done"_s, 1);
        return {};
    }

    if (corners::installed()) {
        report(u"Waiting for your permission"_s, -1);
        corners::takeAway(); // refused, it stays and does nothing
    }

    report(u"Removing shortcuts"_s, 0.75);
    setShortcut(QStandardPaths::ApplicationsLocation, false, folder);
    setShortcut(QStandardPaths::DesktopLocation, false, folder);
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallSubKey);

    m_uninstalled = true;
    report(u"Done"_s, 1);
    return {};
}

void Setup::launch() {
    if (QCoreApplication::arguments().contains(u"--preview"_s)) {
        finish();
        return;
    }
    const QString folder = QDir::fromNativeSeparators(m_folder.trimmed());
    QProcess shell;
    shell.setProgram(folder + u'/' + text(kShellExe));
    shell.setWorkingDirectory(folder);
    // Without what this process set for itself.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const auto& name : { u"QT_D3D_ADAPTER_INDEX"_s, u"QT_QUICK_FLICKABLE_WHEEL_DECELERATION"_s })
        environment.remove(name);
    shell.setProcessEnvironment(environment);
    shell.startDetached();
    finish();
}

void Setup::finish() {
    if (m_state != Working)
        QCoreApplication::quit();
}

// A program cannot delete itself: a copy of the helper does it once this process
// has ended.
void Setup::removeFiles() {
    if (!m_uninstalled)
        return;
    // Copies an earlier uninstall left in the temporary folder.
    QDir temporary(QDir::tempPath());
    for (const QString& old : temporary.entryList({ u"vaelestia-cleanup-*.exe"_s }, QDir::Files))
        temporary.remove(old);
    const QString helper = u"%1/vaelestia-cleanup-%2.exe"_s.arg(QDir::tempPath()).arg(GetCurrentProcessId());
    // Our own copy of the helper: the newest there is.
    if (!QFile::copy(QCoreApplication::applicationDirPath() + u'/' + text(kCleanupExe), helper))
        return;
    QStringList arguments { u"--remove"_s, QDir::toNativeSeparators(m_removedFolder),
        QString::number(GetCurrentProcessId()) };
    if (m_removeSettings)
        arguments << u"--settings"_s;
    QProcess::startDetached(helper, arguments, QDir::tempPath());
}

int runSetup(QGuiApplication& app, bool uninstalling) {
    qInstallMessageHandler(&setupLog);
    QQuickStyle::setStyle(u"Basic"_s);

    Setup setup(uninstalling);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"setup"_s, &setup);
    engine.load(QUrl(u"qrc:/qt/qml/qs/modules/setup/SetupWindow.qml"_s));
    if (engine.rootObjects().isEmpty())
        return 1;
    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
        // Windows 11's own corners, and no outline around them.
        const auto handle = reinterpret_cast<HWND>(window->winId());
        const DWORD rounded = DWMWCP_ROUND;
        DwmSetWindowAttribute(handle, DWMWA_WINDOW_CORNER_PREFERENCE, &rounded, sizeof(rounded));
        const COLORREF none = DWMWA_COLOR_NONE;
        DwmSetWindowAttribute(handle, DWMWA_BORDER_COLOR, &none, sizeof(none));
        // Once the event loop has drawn it: to the front, and the setup
        // program's loading bar (src/setup/stub.cpp) can go. Not on the first
        // frame's signal, which may have come and gone by now.
        QTimer::singleShot(200, window, [window] {
            window->requestActivate();
            if (const HANDLE shown = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\VaelestiaSetupShown")) {
                SetEvent(shown);
                CloseHandle(shown);
            }
        });
    }
    const int code = app.exec();
    setup.removeFiles();
    return code;
}

} // namespace app
