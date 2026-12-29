#pragma once

// Window corners as round as the shell's, in three parts that meet here: the
// shell (src/app/corners.cpp), a program that runs as administrator
// (helper.cpp) and the library it puts in dwm.exe, which draws the windows
// (hook.cpp). The idea is that of Windhawk's "custom corner radius" mod.

#include <windows.h>

namespace corners {

// All in the session's namespace, and made by the shell.
constexpr wchar_t kState[] = L"Local\\VaelestiaCorners";          // a State
constexpr wchar_t kChanged[] = L"Local\\VaelestiaCornersChanged"; // the radius changed
constexpr wchar_t kShell[] = L"Local\\VaelestiaCornersShell";     // held while the shell wants them
// Held by the helper while it runs.
constexpr wchar_t kHelper[] = L"Local\\VaelestiaCornersHelper";

// For the signed-in user and the window manager. The most anyone can do with
// these is change how round the corners are.
constexpr wchar_t kAccess[] = L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;IU)(A;;GA;;;S-1-5-90-0)(A;;GA;;;AU)";

constexpr wchar_t kTask[] = L"Vaelestia Corners";
constexpr wchar_t kFolder[] = L"Vaelestia Corners"; // under Program Files
constexpr wchar_t kHelperExe[] = L"vaelestia-corners.exe";
constexpr wchar_t kHookDll[] = L"vaelestia-corners-hook.dll";

struct State {
    LONG radius; // in unscaled pixels; negative for Windows' own
};

// What the library is told, by the helper alone: these are addresses in
// dwm.exe, so they must not come from anywhere a program could write.
struct Hooks {
    DWORD size;
    GUID pdb; // of the uDWM.dll they were read for
    DWORD age;
    DWORD getRadius;      // CTopLevelWindow::GetRadiusFromCornerStyle
    DWORD getFloatRadius; // CTopLevelWindow::GetFloatCornerRadiusForCurrentStyle, or 0
    DWORD setBorder;      // CWindowBorder::SetBorderParameters
};

// What the library's Start returns.
enum Started : DWORD { Hooked = 0, NoModule = 1, OtherVersion = 2, NoCalls = 3, PatchFailed = 4 };

} // namespace corners
