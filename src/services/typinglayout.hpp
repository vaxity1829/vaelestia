#pragma once

// The keyboard layout of whatever the keys are going to, the shell's own
// windows included: switching it while typing in the launcher counts too.

#include <windows.h>

namespace caelestia::shell::services {

// Nothing when there is no telling.
inline HKL typingLayout() {
    const HWND front = GetForegroundWindow();
    if (!front)
        return nullptr;
    DWORD process = 0;
    DWORD thread = GetWindowThreadProcessId(front, &process);
    // Where Windows keeps a layout per window, the shell's own are not the
    // apps': what was being typed with there stands.
    BOOL perWindow = FALSE;
    SystemParametersInfoW(SPI_GETTHREADLOCALINPUTSETTINGS, 0, &perWindow, 0);
    if (perWindow && process == GetCurrentProcessId())
        return nullptr;
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    if (GetGUIThreadInfo(thread, &info) && info.hwndFocus)
        thread = GetWindowThreadProcessId(info.hwndFocus, nullptr);
    return GetKeyboardLayout(thread);
}

} // namespace caelestia::shell::services
