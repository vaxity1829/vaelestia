// vaelestia-corners.exe: the part of the corner rounding that needs to be an
// administrator, as dwm.exe belongs to the system.
//
//   --install <user's SID>  copies itself under Program Files and adds a
//                           scheduled task that the user's shell may start, so
//                           Windows asks for permission once and not again
//   --run                   (the task) puts hook.cpp's library into dwm.exe,
//                           again if dwm.exe restarts, while the shell runs
//   --remove                takes the task and the files away

#include "protocol.hpp"
#include "symbols.hpp"

#include <sddl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <winevt.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace corners;

// Exit codes, which the shell and the installer report.
enum Result { Done = 0, NotElevated = 1, NoNetwork = 2, NotFound = 3, NoFiles = 4, NoTask = 5, Unsafe = 6 };

std::wstring known(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
        result = path;
    CoTaskMemFree(path);
    return result;
}

// Only administrators can write here, which is why the library, and the
// program that runs as one, live here.
std::wstring home() {
    return known(FOLDERID_ProgramFiles) + L'\\' + kFolder;
}

std::wstring ownPath() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}

bool exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void log(const std::wstring& line) {
    FILE* file = nullptr;
    if (_wfopen_s(&file, (home() + L"\\corners.log").c_str(), L"a, ccs=UTF-8") || !file)
        return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    fwprintf(file, L"%04d-%02d-%02d %02d:%02d:%02d  %s\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
        now.wSecond, line.c_str());
    fclose(file);
}

std::wstring readText(const std::wstring& path) {
    FILE* file = nullptr;
    wchar_t line[260]{};
    if (!_wfopen_s(&file, path.c_str(), L"r, ccs=UTF-8") && file) {
        if (!fgetws(line, 260, file))
            line[0] = 0;
        fclose(file);
    }
    std::wstring text = line;
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r'))
        text.pop_back();
    return text;
}

bool writeText(const std::wstring& path, const std::wstring& text) {
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"w, ccs=UTF-8") || !file)
        return false;
    const bool written = fputws(text.c_str(), file) >= 0;
    return fclose(file) == 0 && written;
}

bool elevated() {
    HANDLE token = nullptr;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool is = OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)
        && GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size)
        && elevation.TokenIsElevated;
    if (token)
        CloseHandle(token);
    return is;
}

// What opening another user's process takes, dwm.exe being one.
void enableDebugging() {
    HANDLE token = nullptr;
    TOKEN_PRIVILEGES privileges{};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token)
        && LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &privileges.Privileges[0].Luid))
        AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr);
    if (token)
        CloseHandle(token);
}

DWORD run(const std::wstring& command) {
    std::wstring line = command;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup,
            &process))
        return GetLastError();
    WaitForSingleObject(process.hProcess, 60000);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    return code;
}

std::wstring schtasks() {
    return L'"' + known(FOLDERID_System) + L"\\schtasks.exe\"";
}

// ── Symbols ──────────────────────────────────────────────────────────────────

std::wstring windowManagerDll() {
    return known(FOLDERID_System) + L"\\uDWM.dll";
}

// The places in this build of uDWM.dll, downloading its symbols if need be.
Result readHooks(Hooks& hooks) {
    Image image;
    if (!imageOf(windowManagerDll(), image))
        return NotFound;
    const std::wstring folder = home() + L"\\symbols\\" + symbolKey(image);
    const std::wstring symbols = folder + L"\\uDWM.pdb";
    if (!exists(symbols)) {
        SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
        log(L"downloading the symbols for uDWM.dll " + symbolKey(image));
        if (!download(L"msdl.microsoft.com", L"/download/symbols/uDWM.pdb/" + symbolKey(image) + L"/uDWM.pdb", symbols))
            return NoNetwork;
    }
    hooks = {};
    hooks.size = sizeof(hooks);
    hooks.pdb = image.pdb;
    hooks.age = image.age;
    const bool read = findSymbols(symbols, image,
        {
            { L"float CTopLevelWindow::GetRadiusFromCornerStyle(void)", &hooks.getRadius },
            { L"float CTopLevelWindow::GetFloatCornerRadiusForCurrentStyle(void)", &hooks.getFloatRadius },
            { L"long CWindowBorder::SetBorderParameters(struct tagRECT const &,float,int,struct _D3DCOLORVALUE const &,"
              L"enum CWindowBorder::BorderStyle,enum CWindowBorder::ShadowStyle)",
                &hooks.setBorder },
        });
    if (!read) {
        DeleteFileW(symbols.c_str()); // damaged: fetch it afresh next time
        return NotFound;
    }
    return hooks.getRadius && hooks.setBorder ? Done : NotFound;
}

// ── dwm.exe ──────────────────────────────────────────────────────────────────

DWORD windowManager() {
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    DWORD found = 0;
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry)) {
        DWORD theirs = 0;
        if (_wcsicmp(entry.szExeFile, L"dwm.exe") == 0 && ProcessIdToSessionId(entry.th32ProcessID, &theirs)
            && theirs == session)
            found = entry.th32ProcessID;
    }
    CloseHandle(snapshot);
    return found;
}

struct Module {
    BYTE* base = nullptr;
    std::wstring path;
};

// The corner libraries a process has loaded.
std::vector<Module> librariesIn(DWORD process) {
    std::vector<Module> found;
    HANDLE snapshot = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 20 && snapshot == INVALID_HANDLE_VALUE; ++i) {
        snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, process);
        if (snapshot == INVALID_HANDLE_VALUE)
            Sleep(50);
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Module32FirstW(snapshot, &entry); more; more = Module32NextW(snapshot, &entry)) {
        if (_wcsnicmp(entry.szModule, L"vaelestia-corners-hook", 22) == 0)
            found.push_back({ entry.modBaseAddr, entry.szExePath });
    }
    CloseHandle(snapshot);
    return found;
}

DWORD remoteCall(HANDLE process, const void* function, const void* data, size_t size) {
    void* there = VirtualAllocEx(process, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD result = static_cast<DWORD>(-1);
    if (there && WriteProcessMemory(process, there, data, size, nullptr)) {
        const HANDLE thread = CreateRemoteThread(process, nullptr, 0,
            reinterpret_cast<LPTHREAD_START_ROUTINE>(const_cast<void*>(function)), there, 0, nullptr);
        if (thread) {
            if (WaitForSingleObject(thread, 15000) == WAIT_OBJECT_0)
                GetExitCodeThread(thread, &result);
            else
                there = nullptr; // still in use
            CloseHandle(thread);
        }
    }
    if (there)
        VirtualFreeEx(process, there, 0, MEM_RELEASE);
    return result;
}

// Where a library's export is, once loaded at `base` in another process.
const void* exported(const Module& module, const char* name) {
    const HMODULE local = LoadLibraryExW(module.path.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!local)
        return nullptr;
    const auto* address = reinterpret_cast<const BYTE*>(GetProcAddress(local, name));
    const void* there = address ? module.base + (address - reinterpret_cast<const BYTE*>(local)) : nullptr;
    FreeLibrary(local);
    return there;
}

bool inject(HANDLE process, DWORD id, const std::wstring& library, const Hooks& hooks) {
    Module ours;
    for (const Module& module : librariesIn(id)) {
        if (_wcsicmp(module.path.c_str(), library.c_str()) == 0)
            ours = module;
        else if (const void* stop = exported(module, "Stop"))
            remoteCall(process, stop, L"", sizeof(wchar_t)); // an older one steps aside
    }
    if (!ours.base) {
        // Windows' own libraries are at the same address in every process.
        const auto* load = reinterpret_cast<const void*>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        remoteCall(process, load, library.c_str(), (library.size() + 1) * sizeof(wchar_t));
        for (const Module& module : librariesIn(id)) {
            if (_wcsicmp(module.path.c_str(), library.c_str()) == 0)
                ours = module;
        }
    }
    const void* start = ours.base ? exported(ours, "Start") : nullptr;
    if (!start) {
        log(L"the library could not be loaded into dwm.exe");
        return false;
    }
    const DWORD result = remoteCall(process, start, &hooks, sizeof(hooks));
    log(result == Hooked ? L"corners are in place" : L"dwm.exe refused them, code " + std::to_wstring(result));
    return result == Hooked;
}

// ── Safety ───────────────────────────────────────────────────────────────────

// dwm.exe died twice lately: whatever the cause, keep out of it.
bool windowManagerUnwell() {
    const EVT_HANDLE query = EvtQuery(nullptr, L"Application",
        L"*[System[Provider[@Name='Dwminit'] and (Level=3) and TimeCreated[timediff(@SystemTime) <= 120000]]]",
        EvtQueryChannelPath);
    if (!query)
        return false;
    EVT_HANDLE events[4]{};
    DWORD count = 0;
    EvtNext(query, 4, events, 1000, 0, &count);
    for (DWORD i = 0; i < count; ++i)
        EvtClose(events[i]);
    EvtClose(query);
    return count >= 2;
}

// ── The three things it is asked to do ───────────────────────────────────────

std::wstring quoted(const std::wstring& text) {
    return L'"' + text + L'"';
}

std::wstring escaped(const std::wstring& text) {
    std::wstring out;
    for (const wchar_t letter : text) {
        if (letter == L'&')
            out += L"&amp;";
        else if (letter == L'<')
            out += L"&lt;";
        else if (letter == L'>')
            out += L"&gt;";
        else
            out += letter;
    }
    return out;
}

// A task with no trigger of its own, run with the user's full rights when
// their shell asks for it.
bool addTask(const std::wstring& user) {
    const std::wstring xml = L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n"
                             L"<Task version=\"1.4\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\n"
                             L"<RegistrationInfo><Description>Rounds window corners while Vaelestia runs."
                             L"</Description></RegistrationInfo>\n"
                             L"<Principals><Principal id=\"a\"><UserId>"
        + escaped(user)
        + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal>"
          L"</Principals>\n"
          L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
          L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
          L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
          L"<AllowStartOnDemand>true</AllowStartOnDemand><ExecutionTimeLimit>PT0S</ExecutionTimeLimit>"
          L"<Priority>5</Priority></Settings>\n"
          L"<Actions Context=\"a\"><Exec><Command>"
        + escaped(home() + L'\\' + kHelperExe) + L"</Command><Arguments>--run</Arguments></Exec></Actions>\n</Task>\n";

    const std::wstring file = home() + L"\\task.xml";
    FILE* out = nullptr;
    if (_wfopen_s(&out, file.c_str(), L"wb") || !out)
        return false;
    const wchar_t mark = 0xFEFF;
    fwrite(&mark, sizeof(mark), 1, out);
    fwrite(xml.data(), sizeof(wchar_t), xml.size(), out);
    fclose(out);
    const bool added = run(schtasks() + L" /create /f /tn " + quoted(kTask) + L" /xml " + quoted(file)) == 0;
    DeleteFileW(file.c_str());
    return added;
}

// Copies over a file that may be running: a loaded one can be renamed aside.
bool replace(const std::wstring& from, const std::wstring& to) {
    if (_wcsicmp(from.c_str(), to.c_str()) == 0)
        return true;
    if (CopyFileW(from.c_str(), to.c_str(), FALSE))
        return true;
    const std::wstring old = to + L".old" + std::to_wstring(GetTickCount64());
    if (!MoveFileExW(to.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING))
        return false;
    MoveFileExW(old.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return CopyFileW(from.c_str(), to.c_str(), FALSE);
}

Result install(const std::wstring& user) {
    if (!elevated())
        return NotElevated;
    PSID sid = nullptr;
    if (!ConvertStringSidToSidW(user.c_str(), &sid))
        return NoTask;
    LocalFree(sid);

    const std::wstring folder = home();
    SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    const std::wstring here = ownPath().substr(0, ownPath().find_last_of(L'\\'));
    // A new library gets a new name: dwm.exe keeps the one it has until it ends.
    WIN32_FILE_ATTRIBUTE_DATA built{};
    if (!GetFileAttributesExW((here + L'\\' + kHookDll).c_str(), GetFileExInfoStandard, &built))
        return NoFiles;
    const std::wstring library = L"vaelestia-corners-hook-" + std::to_wstring(built.ftLastWriteTime.dwLowDateTime)
        + L'-' + std::to_wstring(built.nFileSizeLow) + L".dll";
    if ((!exists(folder + L'\\' + library) && !CopyFileW((here + L'\\' + kHookDll).c_str(),
             (folder + L'\\' + library).c_str(), FALSE))
        || !replace(ownPath(), folder + L'\\' + kHelperExe) || !writeText(folder + L"\\library.txt", library))
        return NoFiles;

    Hooks hooks;
    const Result symbols = readHooks(hooks);
    if (symbols != Done)
        log(L"no symbols for this build of uDWM.dll, code " + std::to_wstring(symbols));
    DeleteFileW((folder + L"\\disabled.txt").c_str()); // asked for again: try again
    if (!addTask(user))
        return NoTask;
    // Without a network now, the task fetches them when it first runs.
    return symbols == NoNetwork ? Done : symbols;
}

Result remove() {
    if (!elevated())
        return NotElevated;
    run(schtasks() + L" /delete /f /tn " + quoted(kTask));
    // The shell has let go, so the library in dwm.exe is back to Windows' own
    // corners; dwm.exe lets the file go at the next restart.
    const std::wstring folder = home();
    const auto drop = [](const std::wstring& path) {
        if (!DeleteFileW(path.c_str()))
            MoveFileExW(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    };
    const auto clear = [&drop](const std::wstring& in) {
        WIN32_FIND_DATAW found{};
        const HANDLE search = FindFirstFileW((in + L"\\*").c_str(), &found);
        if (search == INVALID_HANDLE_VALUE)
            return;
        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                drop(in + L'\\' + found.cFileName);
        } while (FindNextFileW(search, &found));
        FindClose(search);
    };
    Image image;
    if (imageOf(windowManagerDll(), image)) {
        const std::wstring symbols = folder + L"\\symbols\\" + symbolKey(image);
        clear(symbols);
        RemoveDirectoryW(symbols.c_str());
    }
    RemoveDirectoryW((folder + L"\\symbols").c_str());
    clear(folder);
    if (!RemoveDirectoryW(folder.c_str()))
        MoveFileExW(folder.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return Done;
}

// Whether the shell still holds the mutex that says it wants corners.
bool shellWants(HANDLE mutex) {
    const DWORD result = WaitForSingleObject(mutex, 0);
    if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED)
        ReleaseMutex(mutex);
    return result == WAIT_TIMEOUT;
}

Result stayWhileWanted() {
    if (!elevated())
        return NotElevated;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    ConvertStringSecurityDescriptorToSecurityDescriptorW(kAccess, SDDL_REVISION_1, &descriptor, nullptr);
    SECURITY_ATTRIBUTES attributes{ sizeof(attributes), descriptor, FALSE };
    const HANDLE single = CreateMutexW(&attributes, FALSE, kHelper);
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS)
        return Done;
    const HANDLE shell = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, kShell);
    if (!shell)
        return Done;
    enableDebugging();

    const std::wstring folder = home();
    Hooks hooks;
    if (const Result result = readHooks(hooks); result != Done) {
        log(L"no symbols for this build of uDWM.dll, code " + std::to_wstring(result));
        return result;
    }
    const std::wstring build = symbolKey({ hooks.pdb, hooks.age, 0 });
    // Set when the rounding itself seemed to bring dwm.exe down.
    if (readText(folder + L"\\disabled.txt") == build) {
        log(L"left alone: dwm.exe stopped twice soon after the corners went in on this build");
        return Unsafe;
    }
    const std::wstring library = folder + L'\\' + readText(folder + L"\\library.txt");

    int strikes = 0;
    while (shellWants(shell)) {
        const DWORD id = windowManager();
        if (!id) {
            Sleep(1000);
            continue;
        }
        if (windowManagerUnwell()) {
            log(L"left alone: dwm.exe has been failing");
            return Unsafe;
        }
        const HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION
                | PROCESS_VM_WRITE | PROCESS_VM_READ | SYNCHRONIZE,
            FALSE, id);
        if (!process) {
            log(L"dwm.exe could not be opened, error " + std::to_wstring(GetLastError()));
            return NotElevated;
        }
        const ULONGLONG since = GetTickCount64();
        const bool in = inject(process, id, library, hooks);
        bool gone = false;
        while (in && !gone && shellWants(shell))
            gone = WaitForSingleObject(process, 1000) == WAIT_OBJECT_0;
        CloseHandle(process);
        if (!in)
            return NotFound;
        if (!gone)
            break;
        log(L"dwm.exe restarted");
        if (GetTickCount64() - since < 60000 && ++strikes >= 2) {
            writeText(folder + L"\\disabled.txt", build);
            return Unsafe;
        }
        Sleep(3000);
    }
    return Done;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    const std::wstring action = count > 1 ? arguments[1] : L"";
    const std::wstring user = count > 2 ? arguments[2] : L"";
    LocalFree(arguments);
    if (action == L"--install")
        return install(user);
    if (action == L"--remove")
        return remove();
    if (action == L"--run")
        return stayWhileWanted();
    return Done;
}
