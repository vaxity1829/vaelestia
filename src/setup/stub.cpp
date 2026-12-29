// Vaelestia-Setup.exe: this small program with the whole of Vaelestia packed
// into it as a resource. It needs nothing installed, so it unpacks into a temporary
// folder behind a small progress bar and runs the installer from there
// (vaelestia-shell.exe --setup, src/app/setup.cpp).
//
// Three programs come from this file, so that each holds only its own part:
//
//   Vaelestia-Setup.exe                            unpack and install
//   Vaelestia-Setup.exe --system <version> [--startmenu] [--desktop] [--corners <SID>]
//       as administrator: unpack into Program Files, for everyone on this PC
//   vaelestia-cleanup.exe --remove <folder> <pid> [--settings]
//                                                  the end of an uninstall
//   vaelestia-cleanup.exe --remove-system <pid>    the same, as administrator
//   packer.exe <folder> <setup-stub.exe> <output.exe>
//       make the setup file (tools\installer.ps1); never shipped

#include <windows.h>

#include <compressapi.h>
#include <dwmapi.h>
#include <objidl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr char kMagic[8] = { 'V', 'A', 'E', 'L', 'P', 'A', 'Y', '1' };
constexpr DWORD kChunk = 32 * 1024 * 1024;
constexpr wchar_t kManifest[] = L"vaelestia-install.txt";
constexpr wchar_t kTitle[] = L"Vaelestia Setup";
// Set by the installer once its window is up (src/app/setup.cpp).
constexpr wchar_t kShownEvent[] = L"Local\\VaelestiaSetupShown";
constexpr UINT kProgress = WM_APP + 1;

constexpr wchar_t kPayload[] = L"PAYLOAD";

// At the head of the resource, before the chunks.
struct Header {
    std::uint64_t size; // what the chunks unpack to
    std::uint32_t chunks;
    char magic[8];
};

std::wstring ownPath() {
    wchar_t path[1024]{};
    GetModuleFileNameW(nullptr, path, 1024);
    return path;
}

std::wstring environment(const wchar_t* name) {
    wchar_t value[1024]{};
    const DWORD length = GetEnvironmentVariableW(name, value, 1024);
    return length > 0 && length < 1024 ? std::wstring(value, length) : std::wstring();
}

std::string utf8(const std::wstring& text) {
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), result.data(), length, nullptr, nullptr);
    return result;
}

std::wstring wide(const std::string& text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring result(length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), result.data(), length);
    return result;
}

// A path below a folder and nowhere else.
bool harmless(const std::wstring& path) {
    if (path.empty() || path.front() == L'\\' || path.front() == L'/' || path.find(L':') != std::wstring::npos)
        return false;
    for (size_t from = 0; from <= path.size();) {
        size_t to = path.find_first_of(L"/\\", from);
        if (to == std::wstring::npos)
            to = path.size();
        if (path.compare(from, to - from, L"..") == 0)
            return false;
        from = to + 1;
    }
    return true;
}

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;

    File(const std::wstring& path, DWORD access, DWORD creation)
        : handle(CreateFileW(path.c_str(), access, FILE_SHARE_READ, nullptr, creation, FILE_ATTRIBUTE_NORMAL, nullptr)) {}
    ~File() {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    explicit operator bool() const { return handle != INVALID_HANDLE_VALUE; }

    bool read(void* to, DWORD bytes) const {
        DWORD done = 0;
        return ReadFile(handle, to, bytes, &done, nullptr) && done == bytes;
    }

    bool write(const void* from, size_t bytes) const {
        const auto* at = static_cast<const char*>(from);
        while (bytes > 0) {
            const DWORD step = DWORD(std::min<size_t>(bytes, 1 << 24));
            DWORD done = 0;
            if (!WriteFile(handle, at, step, &done, nullptr) || done != step)
                return false;
            at += step;
            bytes -= step;
        }
        return true;
    }

    bool seek(std::int64_t to, DWORD from = FILE_BEGIN) const {
        LARGE_INTEGER offset{};
        offset.QuadPart = to;
        return SetFilePointerEx(handle, offset, nullptr, from);
    }
};

// The packed program inside this file; null for the bare program.
const char* payload(Header& header, size_t& length) {
    const HRSRC found = FindResourceW(nullptr, kPayload, RT_RCDATA);
    const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    const char* data = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
    length = data ? SizeofResource(nullptr, found) : 0;
    if (length < sizeof(Header))
        return nullptr;
    std::memcpy(&header, data, sizeof(Header));
    return std::memcmp(header.magic, kMagic, sizeof(kMagic)) == 0 ? data : nullptr;
}

// ── Packing ─────────────────────────────────────────────────────────────────

bool gather(const std::wstring& root, const std::wstring& below, std::vector<char>& stream) {
    WIN32_FIND_DATAW found{};
    const HANDLE search = FindFirstFileW((root + L"\\" + below + L"*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return false;
    bool fine = true;
    do {
        const std::wstring name = found.cFileName;
        if (name == L"." || name == L"..")
            continue;
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            fine = gather(root, below + name + L"\\", stream);
            continue;
        }
        const File file(root + L"\\" + below + name, GENERIC_READ, OPEN_EXISTING);
        LARGE_INTEGER size{};
        if (!file || !GetFileSizeEx(file.handle, &size) || size.QuadPart > INT32_MAX) {
            fine = false;
            break;
        }
        const std::string path = utf8(below + name);
        const auto length = std::uint32_t(path.size());
        const auto bytes = std::uint64_t(size.QuadPart);
        stream.insert(stream.end(), reinterpret_cast<const char*>(&length), reinterpret_cast<const char*>(&length + 1));
        stream.insert(stream.end(), path.begin(), path.end());
        stream.insert(stream.end(), reinterpret_cast<const char*>(&bytes), reinterpret_cast<const char*>(&bytes + 1));
        const size_t at = stream.size();
        stream.resize(at + bytes);
        fine = bytes == 0 || file.read(stream.data() + at, DWORD(bytes));
    } while (fine && FindNextFileW(search, &found));
    FindClose(search);
    return fine;
}

bool squeeze(const char* from, DWORD size, std::vector<char>& to) {
    COMPRESSOR_HANDLE compressor = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &compressor))
        return false;
    const DWORD block = kChunk;
    SetCompressorInformation(compressor, COMPRESS_INFORMATION_CLASS_BLOCK_SIZE, &block, sizeof(block));
    to.resize(size_t(size) + size / 8 + 4096);
    SIZE_T written = 0;
    const bool fine = Compress(compressor, from, size, to.data(), to.size(), &written);
    CloseCompressor(compressor);
    to.resize(fine ? written : 0);
    return fine;
}

int pack(const std::wstring& folder, const std::wstring& stub, const std::wstring& output) {
    std::vector<char> stream;
    if (!gather(folder, L"", stream) || stream.empty())
        return 2;
    const size_t count = (stream.size() + kChunk - 1) / kChunk;
    std::vector<std::vector<char>> packed(count);
    std::atomic<size_t> next{ 0 };
    std::atomic<bool> failed{ false };
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2, 1u, 6u); ++i) {
        workers.emplace_back([&] {
            for (size_t index; (index = next++) < count;) {
                const size_t from = index * kChunk;
                if (!squeeze(stream.data() + from, DWORD(std::min<size_t>(kChunk, stream.size() - from)), packed[index]))
                    failed = true;
            }
        });
    }
    for (auto& worker : workers)
        worker.join();
    if (failed || !CopyFileW(stub.c_str(), output.c_str(), FALSE))
        return 3;

    Header header{};
    header.size = stream.size();
    header.chunks = std::uint32_t(count);
    std::memcpy(header.magic, kMagic, sizeof(kMagic));
    std::vector<char> blob(reinterpret_cast<const char*>(&header), reinterpret_cast<const char*>(&header + 1));
    for (size_t i = 0; i < count; ++i) {
        const std::uint32_t sizes[2]{ std::uint32_t(packed[i].size()),
            std::uint32_t(std::min<size_t>(kChunk, stream.size() - i * kChunk)) };
        blob.insert(blob.end(), reinterpret_cast<const char*>(sizes), reinterpret_cast<const char*>(sizes + 2));
        blob.insert(blob.end(), packed[i].begin(), packed[i].end());
    }
    // A virus scanner may still be holding the new copy for a moment.
    HANDLE update = nullptr;
    for (int attempt = 0; attempt < 20 && !update; ++attempt) {
        if (attempt > 0)
            Sleep(500);
        update = BeginUpdateResourceW(output.c_str(), FALSE);
    }
    if (!update
        || !UpdateResourceW(update, RT_RCDATA, kPayload, MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL), blob.data(),
            DWORD(blob.size())))
        return 4;
    return EndUpdateResourceW(update, FALSE) ? 0 : 4;
}
// ── Unpacking ───────────────────────────────────────────────────────────────

// One file in the unpacked stream: the length of its path, the path, its size,
// then what is in it.
struct Entry {
    std::wstring path;
    const char* data = nullptr;
    DWORD size = 0;
};

// Cuts the stream into its files, and lists them as the manifest does.
bool entriesOf(const std::vector<char>& stream, std::vector<Entry>& entries, std::string& list) {
    for (size_t at = 0; at < stream.size();) {
        std::uint32_t length = 0;
        std::uint64_t size = 0;
        if (stream.size() - at < sizeof(length))
            return false;
        std::memcpy(&length, stream.data() + at, sizeof(length));
        at += sizeof(length);
        if (length == 0 || length > 2048 || stream.size() - at < length + sizeof(size))
            return false;
        Entry entry;
        entry.path = wide(std::string(stream.data() + at, length));
        at += length;
        std::memcpy(&size, stream.data() + at, sizeof(size));
        at += sizeof(size);
        if (size > stream.size() - at || !harmless(entry.path))
            return false;
        entry.data = stream.data() + at;
        entry.size = DWORD(size);
        at += size_t(size);
        std::wstring listed = entry.path;
        std::replace(listed.begin(), listed.end(), L'\\', L'/');
        list += utf8(listed) + '\n';
        entries.push_back(std::move(entry));
    }
    return true;
}

// Several at once: Windows looks each new file over for viruses, which is most of
// the time unpacking takes.
void tell(HWND notice, std::uint64_t permille) {
    if (notice)
        PostMessageW(notice, kProgress, WPARAM(permille), 0);
}

bool writeAll(const std::wstring& folder, const std::vector<Entry>& entries, HWND notice) {
    // Folders first, so that no two writers make the same one.
    for (const Entry& entry : entries) {
        const std::wstring full = folder + L"\\" + entry.path;
        for (size_t at = full.find(L'\\', folder.size() + 1); at != std::wstring::npos; at = full.find(L'\\', at + 1))
            CreateDirectoryW(full.substr(0, at).c_str(), nullptr);
    }
    std::uint64_t total = 0;
    for (const Entry& entry : entries)
        total += entry.size;
    std::atomic<std::uint64_t> written{ 0 };
    std::atomic<size_t> next{ 0 };
    std::atomic<bool> failed{ false };
    std::vector<std::thread> writers;
    for (int i = 0; i < 8; ++i) {
        writers.emplace_back([&] {
            for (size_t index; !failed && (index = next++) < entries.size();) {
                const Entry& entry = entries[index];
                const HANDLE file = CreateFileW((folder + L"\\" + entry.path).c_str(), GENERIC_WRITE, 0, nullptr,
                    CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (file == INVALID_HANDLE_VALUE) {
                    failed = true;
                    continue;
                }
                DWORD done = 0;
                if (!WriteFile(file, entry.data, entry.size, &done, nullptr) || done != entry.size)
                    failed = true;
                CloseHandle(file);
                tell(notice, 500 + 500 * (written += entry.size) / std::max<std::uint64_t>(total, 1));
            }
        });
    }
    for (auto& writer : writers)
        writer.join();
    return !failed;
}

// The chunks are unpacked side by side and the files written side by side, so
// that the installer opens quickly.
bool unpack(const std::wstring& folder, std::string* list = nullptr, HWND notice = nullptr) {
    Header header{};
    size_t length = 0;
    const char* data = payload(header, length);
    if (!data || header.chunks > 4096 || header.size > (1u << 30))
        return false;
    std::vector<std::pair<const char*, DWORD>> packed(header.chunks);
    std::vector<size_t> starts(header.chunks + 1, 0);
    size_t at = sizeof(Header);
    for (std::uint32_t i = 0; i < header.chunks; ++i) {
        std::uint32_t sizes[2]{};
        if (length - at < sizeof(sizes))
            return false;
        std::memcpy(sizes, data + at, sizeof(sizes));
        at += sizeof(sizes);
        if (sizes[0] > length - at || sizes[1] > kChunk)
            return false;
        packed[i] = { data + at, sizes[0] };
        at += sizes[0];
        starts[i + 1] = starts[i] + sizes[1];
    }
    if (starts.back() != header.size)
        return false;

    std::vector<char> stream(starts.back());
    std::atomic<std::uint32_t> next{ 0 };
    std::atomic<std::uint32_t> ready{ 0 };
    std::atomic<bool> failed{ false };
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); ++i) {
        workers.emplace_back([&] {
            DECOMPRESSOR_HANDLE decompressor = nullptr;
            if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decompressor)) {
                failed = true;
                return;
            }
            for (std::uint32_t index; !failed && (index = next++) < header.chunks;) {
                const size_t raw = starts[index + 1] - starts[index];
                SIZE_T written = 0;
                if (!Decompress(decompressor, packed[index].first, packed[index].second,
                        stream.data() + starts[index], raw, &written)
                    || written != raw)
                    failed = true;
                ResetDecompressor(decompressor);
                tell(notice, 500 * std::uint64_t(++ready) / header.chunks);
            }
            CloseDecompressor(decompressor);
        });
    }
    for (auto& worker : workers)
        worker.join();

    std::vector<Entry> entries;
    std::string names;
    if (failed || !entriesOf(stream, entries, names))
        return false;
    if (list)
        *list = names;
    return writeAll(folder, entries, notice);
}
// ── The notice while getting ready ──────────────────────────────────────────

// The shell's colours when it has run here before, Caelestia's own otherwise.
struct Colours {
    COLORREF surface = RGB(0x19, 0x11, 0x14);
    COLORREF container = RGB(0x3c, 0x32, 0x35);
    COLORREF primary = RGB(0xff, 0xb0, 0xca);
} colours;

void readColour(const std::string& scheme, const char* name, COLORREF& colour) {
    const size_t key = scheme.find(std::string("\"") + name + "\"");
    if (key == std::string::npos)
        return;
    const size_t open = scheme.find('"', scheme.find(':', key));
    if (open == std::string::npos || open + 7 > scheme.size())
        return;
    char* end = nullptr;
    const std::string hex = scheme.substr(open + 1, 6);
    const unsigned long value = std::strtoul(hex.c_str(), &end, 16);
    if (end == hex.c_str() + 6)
        colour = RGB(value >> 16, (value >> 8) & 0xff, value & 0xff);
}

void readColours() {
    const File file(environment(L"LOCALAPPDATA") + L"\\State\\caelestia\\scheme.json", GENERIC_READ, OPEN_EXISTING);
    LARGE_INTEGER size{};
    if (!file || !GetFileSizeEx(file.handle, &size) || size.QuadPart <= 0 || size.QuadPart > 1 << 20)
        return;
    std::string scheme(size_t(size.QuadPart), '\0');
    if (!file.read(scheme.data(), DWORD(scheme.size())))
        return;
    readColour(scheme, "surface", colours.surface);
    readColour(scheme, "surfaceContainerHighest", colours.container);
    readColour(scheme, "primary", colours.primary);
}

Gdiplus::Color smooth(COLORREF colour) {
    return Gdiplus::Color(GetRValue(colour), GetGValue(colour), GetBValue(colour));
}

void pill(Gdiplus::Graphics& graphics, COLORREF colour, float x, float y, float width, float height) {
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, height, height, 90, 180);
    path.AddArc(x + width - height, y, height, height, 270, 180);
    path.CloseFigure();
    const Gdiplus::SolidBrush brush(smooth(colour));
    graphics.FillPath(&brush, &path);
}

int permille = 0;
float shownPermille = 0; // eased towards it, so that the bar glides
void paint(HWND window) {
    PAINTSTRUCT paintStruct{};
    const HDC screen = BeginPaint(window, &paintStruct);
    RECT area{};
    GetClientRect(window, &area);
    const HDC context = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, area.right, area.bottom);
    const HGDIOBJ previous = SelectObject(context, bitmap);
    const int dpi = int(GetDpiForWindow(window));
    const auto at = [dpi](int value) { return MulDiv(value, dpi, 96); };

    const HBRUSH background = CreateSolidBrush(colours.surface);
    FillRect(context, &area, background);
    DeleteObject(background);

    // The icon, and the bar beside it. Nothing else.
    const int side = at(36);
    const int margin = at(24);
    if (const auto icon = static_cast<HICON>(
            LoadImageW(GetModuleHandleW(nullptr), L"IDI_ICON1", IMAGE_ICON, side, side, LR_DEFAULTCOLOR))) {
        DrawIconEx(context, margin, (area.bottom - side) / 2, icon, side, side, 0, nullptr, DI_NORMAL);
        DestroyIcon(icon);
    }
    {
        Gdiplus::Graphics graphics(context);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        shownPermille += (float(permille) - shownPermille) * 0.18f;
        const float height = float(at(6));
        const float x = float(margin + side + at(18));
        const float y = (float(area.bottom) - height) / 2;
        const float width = float(area.right - margin) - x;
        pill(graphics, colours.container, x, y, width, height);
        pill(graphics, colours.primary, x, y, std::max(height, width * shownPermille / 1000.0f), height);
    }
    BitBlt(screen, 0, 0, area.right, area.bottom, context, 0, 0, SRCCOPY);
    SelectObject(context, previous);
    DeleteObject(bitmap);
    DeleteDC(context);
    EndPaint(window, &paintStruct);
}

LRESULT CALLBACK noticeProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_NCHITTEST:
        return HTCAPTION; // drag it anywhere
    case WM_CLOSE:
        return 0; // cannot be stopped halfway
    case WM_TIMER:
        // Kept moving while the first pieces are still being decompressed.
        if (permille < 450)
            permille += std::max(1, (450 - permille) / 90);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case kProgress:
        permille = std::max(permille, int(wparam)); // several report at once
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

HWND showNotice() {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = &noticeProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(windowClass.hInstance, L"IDI_ICON1");
    windowClass.lpszClassName = L"vaelestia-setup-notice";
    RegisterClassW(&windowClass);
    const int dpi = int(GetDpiForSystem());
    const int width = MulDiv(360, dpi, 96);
    const int height = MulDiv(84, dpi, 96);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const HWND window = CreateWindowExW(0, windowClass.lpszClassName, kTitle, WS_POPUP,
        work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2, width,
        height, nullptr, nullptr, windowClass.hInstance, nullptr);
    const DWORD rounded = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(window, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &rounded, sizeof(rounded));
    const COLORREF noBorder = 0xFFFFFFFE; // DWMWA_COLOR_NONE
    DwmSetWindowAttribute(window, 34 /* DWMWA_BORDER_COLOR */, &noBorder, sizeof(noBorder));
    // Gone at once when its time comes, not faded out over the installer.
    const BOOL still = TRUE;
    DwmSetWindowAttribute(window, 3 /* DWMWA_TRANSITIONS_FORCEDISABLED */, &still, sizeof(still));
    SetTimer(window, 1, 15, nullptr);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    UpdateWindow(window);
    return window;
}

void removeTree(const std::wstring& folder) {
    WIN32_FIND_DATAW found{};
    const HANDLE search = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = found.cFileName;
            if (name == L"." || name == L"..")
                continue;
            const std::wstring path = folder + L"\\" + name;
            // A link is removed, not followed.
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                && !(found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                removeTree(path);
                continue;
            }
            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                RemoveDirectoryW(path.c_str());
            else
                DeleteFileW(path.c_str());
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }
    RemoveDirectoryW(folder.c_str());
}

void report(const wchar_t* problem) {
    MessageBoxW(nullptr, problem, kTitle, MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}
// Waits for the handles while keeping the notice alive. Returns which is set.
DWORD pump(HANDLE* handles, DWORD count, DWORD timeout) {
    const ULONGLONG deadline = GetTickCount64() + timeout;
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        const DWORD left = timeout == INFINITE ? INFINITE : DWORD(now < deadline ? deadline - now : 0);
        const DWORD result = MsgWaitForMultipleObjects(count, handles, FALSE, left, QS_ALLINPUT);
        if (result != WAIT_OBJECT_0 + count)
            return result;
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}

int install() {
    const HANDLE single = CreateMutexW(nullptr, FALSE, L"Local\\VaelestiaSetup");
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS) {
        // A second double-click, or one while it is already up: bring that forward.
        if (const HWND open = FindWindowW(nullptr, kTitle))
            SetForegroundWindow(open);
        return 1;
    }
    Header header{};
    size_t length = 0;
    if (!payload(header, length)) {
        report(L"This setup file is incomplete. Download it again.");
        return 1;
    }
    wchar_t temporary[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temporary);
    const std::wstring folder = std::wstring(temporary) + L"VaelestiaSetup-" + std::to_wstring(GetCurrentProcessId())
        + L"-" + std::to_wstring(GetTickCount64());
    ULARGE_INTEGER free{};
    // Room to unpack here, and again where it is installed.
    if (GetDiskFreeSpaceExW(temporary, &free, nullptr, nullptr) && free.QuadPart < header.size * 2 + (64 << 20)) {
        report(L"There is not enough free space on the disk.");
        return 1;
    }
    if (!CreateDirectoryW(folder.c_str(), nullptr)) {
        report(L"Could not create a temporary folder.");
        return 1;
    }

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);
    readColours();
    const HWND notice = showNotice();

    bool unpacked = false;
    std::thread worker([&] { unpacked = unpack(folder, nullptr, notice); });
    HANDLE working = worker.native_handle();
    pump(&working, 1, INFINITE);
    worker.join();

    int result = 1;
    if (!unpacked) {
        ShowWindow(notice, SW_HIDE);
        report(L"Setup could not get ready: the file is damaged, or the disk is full.");
    } else {
        const HANDLE shown = CreateEventW(nullptr, TRUE, FALSE, kShownEvent);
        // Where this file is, for an install that needs it again as administrator.
        std::wstring command = L"\"" + folder + L"\\vaelestia-shell.exe\" --setup --from \"" + ownPath() + L"\"";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, folder.c_str(), &startup,
                &process)) {
            CloseHandle(process.hThread);
            AllowSetForegroundWindow(process.dwProcessId);
            HANDLE both[] = { shown, process.hProcess };
            pump(both, 2, 20000);
            ShowWindow(notice, SW_HIDE);
            pump(&process.hProcess, 1, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(process.hProcess, &code);
            CloseHandle(process.hProcess);
            result = int(code);
            if (code != 0)
                report(L"The installer closed unexpectedly. Details are in vaelestia-setup.log in your Temp folder.");
        } else {
            ShowWindow(notice, SW_HIDE);
            report(L"Windows would not start the installer.");
        }
        CloseHandle(shown);
    }
    DestroyWindow(notice);
    Gdiplus::GdiplusShutdown(token);

    // The files may stay locked for a moment after the process has gone.
    for (int attempt = 0; attempt < 10 && GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES; ++attempt) {
        if (attempt > 0)
            Sleep(300);
        removeTree(folder);
    }
    return result;
}
// ── For everyone on the PC, run as administrator ────────────────────────────
//
// These take no paths: what they write and delete is decided here, so that
// nothing run without permission can point them elsewhere.

constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vaelestia";
constexpr wchar_t kShortcutName[] = L"\\Vaelestia Shell.lnk";

bool elevated() {
    HANDLE token = nullptr;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    const bool fine = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    CloseHandle(token);
    return fine && elevation.TokenIsElevated;
}

std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
        result = path;
    CoTaskMemFree(path);
    return result;
}

std::wstring systemFolder() {
    const std::wstring programs = knownFolder(FOLDERID_ProgramFiles);
    return programs.empty() ? programs : programs + L"\\Vaelestia";
}

// The files the manifest of a folder lists, as paths below it.
std::vector<std::wstring> manifestOf(const std::wstring& folder) {
    std::string list;
    {
        const File manifest(folder + L"\\" + kManifest, GENERIC_READ, OPEN_EXISTING);
        LARGE_INTEGER size{};
        if (manifest && GetFileSizeEx(manifest.handle, &size) && size.QuadPart > 0 && size.QuadPart < 1 << 22) {
            list.resize(size_t(size.QuadPart));
            if (!manifest.read(list.data(), DWORD(list.size())))
                list.clear();
        }
    }
    std::vector<std::wstring> files;
    for (size_t from = 0; from < list.size();) {
        size_t to = list.find('\n', from);
        if (to == std::string::npos)
            to = list.size();
        std::wstring path = wide(list.substr(from, to - from));
        from = to + 1;
        std::replace(path.begin(), path.end(), L'/', L'\\');
        if (harmless(path))
            files.push_back(path);
    }
    return files;
}

bool shortcut(const std::wstring& link, const std::wstring& target, const std::wstring& directory) {
    IShellLinkW* shell = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell))))
        return false;
    shell->SetPath(target.c_str());
    shell->SetWorkingDirectory(directory.c_str());
    shell->SetDescription(L"Vaelestia Shell");
    IPersistFile* file = nullptr;
    bool fine = SUCCEEDED(shell->QueryInterface(IID_PPV_ARGS(&file)));
    if (fine) {
        fine = SUCCEEDED(file->Save(link.c_str(), TRUE));
        file->Release();
    }
    shell->Release();
    return fine;
}

void setValue(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
        DWORD((value.size() + 1) * sizeof(wchar_t)));
}

void setValue(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

// Runs one of our programs and waits for it.
void runAndWait(const std::wstring& program, const std::wstring& arguments) {
    std::wstring command = L"\"" + program + L"\" " + arguments;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child)) {
        WaitForSingleObject(child.hProcess, 180000);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
}

// Exit codes: 2 not administrator, 3 damaged, 4 the folder, 5 writing.
int installSystem(const std::wstring& version, bool startMenu, bool desktop, const std::wstring& cornersFor) {
    if (!elevated())
        return 2;
    const std::wstring folder = systemFolder();
    Header header{};
    size_t length = 0;
    if (!payload(header, length))
        return 3;
    if (folder.empty())
        return 4;
    const bool existed = GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES;
    const std::vector<std::wstring> before = manifestOf(folder);
    if (existed && before.empty()) {
        // Not ours, unless it is empty.
        WIN32_FIND_DATAW found{};
        const HANDLE search = FindFirstFileW((folder + L"\\*").c_str(), &found);
        bool empty = true;
        if (search != INVALID_HANDLE_VALUE) {
            do {
                const std::wstring name = found.cFileName;
                empty = empty && (name == L"." || name == L"..");
            } while (FindNextFileW(search, &found));
            FindClose(search);
        }
        if (!empty)
            return 4;
    }
    // Out with the old; a file in use is moved aside.
    for (const std::wstring& file : before) {
        const std::wstring path = folder + L"\\" + file;
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (!DeleteFileW(path.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND
            && GetLastError() != ERROR_PATH_NOT_FOUND) {
            const std::wstring aside = path + L"." + std::to_wstring(GetTickCount64()) + L".stale";
            if (!MoveFileExW(path.c_str(), aside.c_str(), 0))
                return 5;
            MoveFileExW(aside.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }
    CreateDirectoryW(folder.c_str(), nullptr);
    std::string list;
    if (!unpack(folder, &list))
        return 5;

    {
        const File manifest(folder + L"\\" + kManifest, GENERIC_WRITE, CREATE_ALWAYS);
        if (!manifest || !manifest.write(list.data(), list.size()))
            return 5;
    }

    const std::wstring exe = folder + L"\\vaelestia-shell.exe";
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring menu = knownFolder(FOLDERID_CommonPrograms) + kShortcutName;
    const std::wstring onDesktop = knownFolder(FOLDERID_PublicDesktop) + kShortcutName;
    if (startMenu)
        shortcut(menu, exe, folder);
    else
        DeleteFileW(menu.c_str());
    if (desktop)
        shortcut(onDesktop, exe, folder);
    else
        DeleteFileW(onDesktop.c_str());
    CoUninitialize();

    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kUninstallKey, 0, nullptr, 0, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key,
            nullptr)
        != ERROR_SUCCESS)
        return 5;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t date[16]{};
    wsprintfW(date, L"%04d%02d%02d", now.wYear, now.wMonth, now.wDay);
    setValue(key, L"DisplayName", L"Vaelestia");
    setValue(key, L"DisplayVersion", version);
    setValue(key, L"Publisher", L"Vaxity1829");
    setValue(key, L"InstallLocation", folder);
    setValue(key, L"DisplayIcon", exe);
    setValue(key, L"UninstallString", L"\"" + exe + L"\" --uninstall");
    setValue(key, L"InstallDate", date);
    setValue(key, L"EstimatedSize", DWORD(header.size / 1024));
    setValue(key, L"NoModify", DWORD(1));
    setValue(key, L"NoRepair", DWORD(1));
    RegCloseKey(key);
    // Rounded window corners, for the user who asked (src/corners/).
    if (!cornersFor.empty())
        runAndWait(folder + L"\\vaelestia-corners.exe", L"--install " + cornersFor);
    return 0;
}

// A running program cannot delete itself. For the copy installed for everyone:
// move it aside under a name of its own, and have Windows delete that, and the
// folder if nothing else is left in it, at the next restart.
void leaveBehind() {
    const std::wstring own = ownPath();
    const std::wstring aside = own + L"." + std::to_wstring(GetTickCount64()) + L".stale";
    if (MoveFileExW(own.c_str(), aside.c_str(), 0))
        MoveFileExW(aside.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    MoveFileExW(own.substr(0, own.find_last_of(L'\\')).c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}

// ── The end of an uninstall ─────────────────────────────────────────────────

void removeEmptyFolders(const std::wstring& folder) {
    WIN32_FIND_DATAW found{};
    const HANDLE search = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = found.cFileName;
            if (name == L"." || name == L"..")
                continue;
            const std::wstring path = folder + L"\\" + name;
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                && !(found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                removeEmptyFolders(path);
            // Moved aside by an update while in use.
            else if (name.size() > 6 && _wcsicmp(name.c_str() + name.size() - 6, L".stale") == 0)
                DeleteFileW(path.c_str());
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }
    RemoveDirectoryW(folder.c_str()); // only if nothing is left in it
}

void erase(const std::wstring& path) {
    for (int attempt = 0; attempt < 20; ++attempt) {
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND
            || GetLastError() == ERROR_PATH_NOT_FOUND)
            return;
        Sleep(250);
    }
}

void waitFor(DWORD process) {
    if (const HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, process)) {
        WaitForSingleObject(handle, 60000);
        CloseHandle(handle);
    }
}

// Only what the installer listed; anything else in the folder stays.
void removeListed(const std::wstring& folder, const std::wstring& keep = {}) {
    const std::vector<std::wstring> files = manifestOf(folder);
    for (const std::wstring& file : files) {
        const std::wstring path = folder + L"\\" + file;
        if (_wcsicmp(path.c_str(), keep.c_str()) != 0)
            erase(path);
    }
    if (!files.empty()) {
        erase(folder + L"\\" + kManifest);
        removeEmptyFolders(folder);
    }
}

// The copy installed for everyone, by the helper beside it.
int removeSystem(DWORD process) {
    if (!elevated())
        return 2;
    const std::wstring folder = systemFolder();
    const std::wstring own = ownPath();
    if (folder.empty() || _wcsicmp(own.substr(0, own.find_last_of(L'\\')).c_str(), folder.c_str()) != 0)
        return 4;
    waitFor(process);
    const std::wstring corners = knownFolder(FOLDERID_ProgramFiles) + L"\\Vaelestia Corners\\vaelestia-corners.exe";
    if (GetFileAttributesW(corners.c_str()) != INVALID_FILE_ATTRIBUTES)
        runAndWait(corners, L"--remove");
    removeListed(folder, own);
    DeleteFileW((knownFolder(FOLDERID_CommonPrograms) + kShortcutName).c_str());
    DeleteFileW((knownFolder(FOLDERID_PublicDesktop) + kShortcutName).c_str());
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, kUninstallKey, KEY_WOW64_64KEY, 0);
    leaveBehind();
    return 0;
}

int remove(const std::wstring& folder, DWORD process, bool settings) {
    waitFor(process);
    removeListed(folder);

    if (settings) {
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Caelestia\\Caelestia Shell (Windows)");
        RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Caelestia"); // only if empty
        const std::wstring local = environment(L"LOCALAPPDATA");
        const std::wstring profile = environment(L"USERPROFILE");
        if (!local.empty()) {
            removeTree(local + L"\\caelestia");
            removeTree(local + L"\\State\\caelestia");
        }
        if (!profile.empty()) {
            removeTree(profile + L"\\.cache\\caelestia");
            removeTree(profile + L"\\.local\\share\\caelestia");
        }
    }

    // This copy in the temporary folder stays: deleting oneself takes tricks
    // that antivirus programs rightly object to. The next uninstall clears it.
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32); // for what loads later
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    const std::wstring mode = count > 1 ? arguments[1] : L"";
#if defined(VAELESTIA_PACKER)
    return count == 4 ? pack(arguments[1], arguments[2], arguments[3]) : 1;
#elif defined(VAELESTIA_REMOVER)
    if (mode == L"--remove" && count >= 4) {
        const bool settings = count > 4 && std::wstring(arguments[4]) == L"--settings";
        return remove(arguments[2], wcstoul(arguments[3], nullptr, 10), settings);
    }
    if (mode == L"--remove-system" && count == 3)
        return removeSystem(wcstoul(arguments[2], nullptr, 10));
    return 1;
#else
    if (mode == L"--system" && count >= 3) {
        std::wstring version = arguments[2];
        if (version.size() > 32 || version.find_first_not_of(L"0123456789.") != std::wstring::npos)
            version = L"1.0";
        bool startMenu = false;
        bool desktop = false;
        std::wstring cornersFor;
        for (int i = 3; i < count; ++i) {
            startMenu = startMenu || std::wstring(arguments[i]) == L"--startmenu";
            desktop = desktop || std::wstring(arguments[i]) == L"--desktop";
            if (std::wstring(arguments[i]) == L"--corners" && i + 1 < count) {
                cornersFor = arguments[++i];
                if (cornersFor.size() > 200 || cornersFor.find_first_not_of(L"S-0123456789") != std::wstring::npos)
                    cornersFor.clear();
            }
        }
        return installSystem(version, startMenu, desktop, cornersFor);
    }
    return install();
#endif
}
