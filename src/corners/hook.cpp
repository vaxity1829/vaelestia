// The part that lives in dwm.exe. It changes one thing: the radius uDWM.dll,
// which draws every window's frame, clips and borders them with.
//
// It does nothing unless the shell is running and says so (protocol.hpp), and
// puts Windows' radius back when the shell goes, however it goes.

#include "patch.hpp"
#include "protocol.hpp"

#include <atomic>
#include <cmath>
#include <limits>

namespace {

using namespace corners;

using GetRadius = float (*)(void* window);
using SetBorder = long (*)(void* border, const RECT& rect, float radius, int dpi, const void* colour, int borderStyle,
    int shadowStyle);

GetRadius originalRadius = nullptr;
GetRadius originalFloatRadius = nullptr;
SetBorder originalBorder = nullptr;

CallHooks hooks;
std::atomic<float> wanted{ -1.0f }; // negative: leave Windows' own
std::atomic<bool> watching{ false };

// Windows asks for 8 for a window, 4 for a menu and 0 for a square one
// (maximised, snapped). Only the first is ours to change.
float adjusted(float radius) {
    const float ours = wanted.load(std::memory_order_relaxed);
    if (ours < 0.0f || radius < 6.0f || radius == ours)
        return radius;
    return ours;
}

float radiusFromStyle(void* window) {
    return adjusted(originalRadius(window));
}

float radiusForStyle(void* window) {
    return adjusted(originalFloatRadius(window));
}

long border(void* self, const RECT& rect, float radius, int dpi, const void* colour, int borderStyle, int shadowStyle) {
    return originalBorder(self, rect, adjusted(radius), dpi, colour, borderStyle, shadowStyle);
}

// Makes dwm.exe work every window's frame out again.
void redraw() {
    if (const HWND window = FindWindowW(L"Dwm", nullptr))
        PostMessageW(window, WM_SYSCOLORCHANGE, 0, 0);
}

void want(float radius) {
    if (wanted.exchange(radius) != radius)
        redraw();
}

DWORD WINAPI watch(void*) {
    HANDLE changed = nullptr;
    const State* state = nullptr;
    for (;;) {
        if (!changed)
            changed = OpenEventW(SYNCHRONIZE, FALSE, kChanged);
        if (!state) {
            // The handle is kept, never closed: without one the name goes when
            // the shell quits, the next shell makes a new section, and the old
            // one, left saying "Windows' own", would be read for ever.
            if (const HANDLE section = OpenFileMappingW(FILE_MAP_READ, FALSE, kState)) {
                state = static_cast<const State*>(MapViewOfFile(section, FILE_MAP_READ, 0, 0, sizeof(State)));
                if (!state)
                    CloseHandle(section);
            }
        }
        bool shell = false;
        if (const HANDLE mutex = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, kShell)) {
            const DWORD result = WaitForSingleObject(mutex, 0);
            shell = result == WAIT_TIMEOUT; // someone holds it
            if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED)
                ReleaseMutex(mutex);
            CloseHandle(mutex);
        }
        float radius = -1.0f;
        if (hooks.installed() && shell && state && state->radius >= 0) {
            // Just above the whole number: Windows' own values stay telling
            // apart from ours, and 0 is not taken as "square".
            radius = std::nextafter(static_cast<float>(state->radius > 64 ? 64 : state->radius),
                (std::numeric_limits<float>::max)());
        }
        want(radius);
        if (changed)
            WaitForSingleObject(changed, 500);
        else
            Sleep(500);
    }
}

// Whether the loaded uDWM.dll is the very file the offsets were read from.
bool isVersion(const BYTE* module, const GUID& pdb, DWORD age) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const auto* entry = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(module + directory.VirtualAddress);
    for (DWORD i = 0; i < directory.Size / sizeof(*entry); ++i, ++entry) {
        struct CodeView {
            DWORD signature;
            GUID guid;
            DWORD age;
        };
        if (entry->Type != IMAGE_DEBUG_TYPE_CODEVIEW || entry->SizeOfData < sizeof(CodeView))
            continue;
        const auto* record = reinterpret_cast<const CodeView*>(module + entry->AddressOfRawData);
        return record->signature == 0x53445352 /* RSDS */ && IsEqualGUID(record->guid, pdb) && record->age == age;
    }
    return false;
}

} // namespace

extern "C" __declspec(dllexport) DWORD WINAPI Start(void* parameter) {
    const Hooks given = *static_cast<const Hooks*>(parameter);
    if (given.size != sizeof(Hooks))
        return OtherVersion;
    if (hooks.installed())
        return Hooked;
    auto* module = reinterpret_cast<BYTE*>(GetModuleHandleW(L"udwm.dll"));
    if (!module)
        return NoModule;
    if (!isVersion(module, given.pdb, given.age))
        return OtherVersion;

    originalRadius = reinterpret_cast<GetRadius>(module + given.getRadius);
    originalBorder = reinterpret_cast<SetBorder>(module + given.setBorder);
    std::vector<Redirect> redirects{
        { given.getRadius, reinterpret_cast<void*>(&radiusFromStyle), findCalls(module, given.getRadius) },
        { given.setBorder, reinterpret_cast<void*>(&border), findCalls(module, given.setBorder) },
    };
    if (redirects[0].calls.empty() || redirects[1].calls.empty())
        return NoCalls;
    if (given.getFloatRadius) { // older Windows builds have no such function
        originalFloatRadius = reinterpret_cast<GetRadius>(module + given.getFloatRadius);
        redirects.push_back({ given.getFloatRadius, reinterpret_cast<void*>(&radiusForStyle),
            findCalls(module, given.getFloatRadius) });
    }

    // The code now jumps into this library, so it can never be unloaded.
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&Start), &self);
    if (!hooks.install(module, redirects))
        return PatchFailed;
    if (!watching.exchange(true)) {
        if (const HANDLE thread = CreateThread(nullptr, 0, &watch, nullptr, 0, nullptr))
            CloseHandle(thread);
    }
    return Hooked;
}

// For a newer library taking over: the calls go back where they went.
extern "C" __declspec(dllexport) DWORD WINAPI Stop(void*) {
    wanted = -1.0f;
    hooks.remove();
    redraw();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(instance);
    return TRUE;
}
