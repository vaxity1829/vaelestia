// Started by the shell when an administrator's window has the focus, which the
// shell itself cannot take back (src/wm/focusguard.cpp). A newly started program
// restoring a window of its own can. It then hands the focus to the shell's
// guard window and leaves.

#include <windows.h>

namespace {

// Lets window messages through for a while.
void pump(DWORD milliseconds) {
    const ULONGLONG until = GetTickCount64() + milliseconds;
    MSG message{};
    do {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
        Sleep(10);
    } while (GetTickCount64() < until);
}

} // namespace

int wmain() {
    const HWND shell = FindWindowW(L"VaelestiaFocus", nullptr);
    if (!shell)
        return 1;
    WNDCLASSW description{};
    description.lpfnWndProc = DefWindowProcW;
    description.hInstance = GetModuleHandleW(nullptr);
    description.lpszClassName = L"VaelestiaFocusGrab";
    if (!RegisterClassW(&description))
        return 1;
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, description.lpszClassName, L"", WS_POPUP, -200, -200, 1, 1,
        nullptr, nullptr, description.hInstance, nullptr);
    if (!window)
        return 1;
    ShowWindow(window, SW_SHOWNA);
    // The minimising has to be processed before the restoring counts.
    ShowWindow(window, SW_MINIMIZE);
    pump(150);
    ShowWindow(window, SW_RESTORE);
    pump(100);
    const bool took = GetForegroundWindow() == window;
    if (took)
        SetForegroundWindow(shell);
    pump(50);
    DestroyWindow(window);
    return took ? 0 : 1;
}
