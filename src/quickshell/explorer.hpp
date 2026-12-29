#pragma once

// Is Explorer acting as the Windows shell? The tray host registers a window
// with the taskbar's class name too, so only another process's counts.

#include <windows.h>

namespace qs::shim {

inline HWND explorerTaskbar() {
    for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, L"Shell_TrayWnd", nullptr));) {
        DWORD process = 0;
        GetWindowThreadProcessId(bar, &process);
        if (process != GetCurrentProcessId())
            return bar;
    }
    return nullptr;
}

// While one of these lives, this process's appbar requests reach Explorer
// directly. Passed through our own tray window they are accepted and then
// reserve no space; requests from other programs pass through fine.
class DirectToExplorer {
public:
    DirectToExplorer() {
        for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, L"Shell_TrayWnd", nullptr));) {
            DWORD process = 0;
            GetWindowThreadProcessId(bar, &process);
            if (process == GetCurrentProcessId()) {
                m_host = bar;
                break;
            }
        }
        move(HWND_BOTTOM);
    }
    ~DirectToExplorer() { move(HWND_TOPMOST); }
    DirectToExplorer(const DirectToExplorer&) = delete;
    DirectToExplorer& operator=(const DirectToExplorer&) = delete;

private:
    void move(HWND to) const {
        if (m_host)
            SetWindowPos(m_host, to, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    HWND m_host = nullptr;
};

} // namespace qs::shim
