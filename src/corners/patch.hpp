#pragma once

// Redirects a module's direct calls to some of its own functions. Only the
// calls' displacements change: no instruction has to be decoded or moved, and
// the functions stay as they were, for the replacements to call.

#include <windows.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace corners {

struct Redirect {
    DWORD function = 0; // its offset in the module
    void* replacement = nullptr;
    std::vector<BYTE*> calls; // where it is called from (findCalls)
};

// Every `call` and `jmp` in the module's code that goes to `function`.
inline std::vector<BYTE*> findCalls(BYTE* module, DWORD function) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(headers);
    std::vector<BYTE*> found;
    for (WORD i = 0; i < headers->FileHeader.NumberOfSections; ++i, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        BYTE* at = module + section->VirtualAddress;
        for (const BYTE* end = at + section->Misc.VirtualSize; at + 5 <= end; ++at) {
            if (*at != 0xE8 && *at != 0xE9)
                continue;
            int32_t displacement = 0;
            std::memcpy(&displacement, at + 1, sizeof(displacement));
            if (at + 5 + displacement == module + function)
                found.push_back(at);
        }
    }
    return found;
}

// Every other thread of this process stands still while one of these lives.
// Nothing may allocate meanwhile: a stopped thread may hold the heap's lock.
class Stopped {
public:
    Stopped() {
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return;
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        for (BOOL more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry)) {
            if (entry.th32OwnerProcessID != GetCurrentProcessId() || entry.th32ThreadID == GetCurrentThreadId())
                continue;
            if (const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, entry.th32ThreadID))
                m_threads.push_back(thread);
        }
        CloseHandle(snapshot);
        for (const HANDLE thread : m_threads) {
            SuspendThread(thread);
            // Suspending only asks; reading its registers waits until it has.
            CONTEXT context{};
            context.ContextFlags = CONTEXT_CONTROL;
            GetThreadContext(thread, &context);
        }
    }
    ~Stopped() {
        for (const HANDLE thread : m_threads)
            ResumeThread(thread);
        for (const HANDLE thread : m_threads)
            CloseHandle(thread);
    }
    Stopped(const Stopped&) = delete;
    Stopped& operator=(const Stopped&) = delete;

private:
    std::vector<HANDLE> m_threads;
};

class CallHooks {
public:
    // All of them or none.
    bool install(BYTE* module, const std::vector<Redirect>& redirects) {
        // A call reaches 2 GB either way, so each goes by way of a jump that
        // is close by and can go anywhere. The jumps are written once: after
        // that a thread may be on one at any moment, so their page never
        // changes, and another install must ask for the same replacements.
        if (!m_jumps) {
            BYTE* page = allocateNear(module);
            if (!page)
                return false;
            BYTE* jump = page;
            for (const Redirect& redirect : redirects) {
                const BYTE indirect[] = { 0xFF, 0x25, 0, 0, 0, 0 }; // jmp [rip+0]
                std::memcpy(jump, indirect, sizeof(indirect));
                std::memcpy(jump + sizeof(indirect), &redirect.replacement, sizeof(void*));
                jump += 16;
            }
            DWORD old = 0;
            if (!VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) {
                VirtualFree(page, 0, MEM_RELEASE);
                return false;
            }
            FlushInstructionCache(GetCurrentProcess(), page, 4096);
            m_jumps = page;
            m_replacements = static_cast<size_t>(jump - page) / 16;
        }
        if (redirects.size() != m_replacements)
            return false;
        std::vector<Call> calls;
        BYTE* jump = m_jumps;
        for (const Redirect& redirect : redirects) {
            for (BYTE* call : redirect.calls)
                calls.push_back({ call, module + redirect.function, jump });
            jump += 16;
        }
        m_calls = std::move(calls);

        bool done = true;
        {
            const Stopped others;
            for (const Call& call : m_calls)
                done = done && aim(call.at, call.jump);
            if (!done) {
                for (const Call& call : m_calls)
                    aim(call.at, call.function);
            }
        }
        if (!done)
            m_calls.clear();
        return done;
    }

    void remove() {
        const Stopped others;
        for (const Call& call : m_calls)
            aim(call.at, call.function);
        m_calls.clear();
    }

    [[nodiscard]] bool installed() const { return !m_calls.empty(); }

private:
    struct Call {
        BYTE* at;
        BYTE* function; // where it went
        BYTE* jump;     // where it goes now
    };

    static bool aim(BYTE* call, const BYTE* to) {
        const int64_t distance = to - (call + 5);
        if (distance > INT32_MAX || distance < INT32_MIN)
            return false;
        DWORD old = 0;
        if (!VirtualProtect(call + 1, 4, PAGE_EXECUTE_READWRITE, &old))
            return false;
        const auto displacement = static_cast<int32_t>(distance);
        std::memcpy(call + 1, &displacement, sizeof(displacement));
        VirtualProtect(call + 1, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), call, 5);
        return true;
    }

    static BYTE* allocateNear(const BYTE* module) {
        SYSTEM_INFO system{};
        GetSystemInfo(&system);
        const uintptr_t step = system.dwAllocationGranularity;
        const uintptr_t base = reinterpret_cast<uintptr_t>(module) & ~(step - 1);
        for (uintptr_t distance = step; distance < 0x40000000 && distance < base; distance += step) {
            if (void* page = VirtualAlloc(reinterpret_cast<void*>(base - distance), 4096, MEM_RESERVE | MEM_COMMIT,
                    PAGE_READWRITE))
                return static_cast<BYTE*>(page);
        }
        return nullptr;
    }

    BYTE* m_jumps = nullptr;
    size_t m_replacements = 0;
    std::vector<Call> m_calls;
};

} // namespace corners
