#pragma once

// Hyprland-style workspaces on top of the Windows desktop: windows belonging to
// other workspaces are cloaked, not moved to Windows virtual desktops. Plus the
// window actions Hyprland binds to keys. GUI thread only.

#include <qhash.h>
#include <qlist.h>
#include <qstring.h>

#include <functional>

#include <windows.h>

namespace wm {

// Marks input sent by the shell, so its own keyboard hook lets it through.
inline constexpr ULONG_PTR kOwnInput = 0xCAE1CAE1;
// A key code nothing is assigned to.
inline constexpr WORD kMaskKey = 0xE8;

inline constexpr int kSpecial = 0; // Hyprland's special (scratchpad) workspace
// How far below the screen a window that must stay shown is moved.
inline constexpr int kParkDistance = 20000;
inline constexpr int kWorkspaces = 10;
// On the shell's own windows that are apps (Settings, a file dialog): they
// belong to a workspace like any other. Those with the second stay floating.
inline constexpr wchar_t kAppProperty[] = L"VaelestiaApp";
inline constexpr wchar_t kFloatProperty[] = L"VaelestiaFloat";

void start();
// Shows every hidden window again and stops watching.
void stop();
void onChanged(std::function<void()> changed);

[[nodiscard]] int current();
[[nodiscard]] bool specialShown();
// The workspace a window is on; the current one if it has not been seen.
[[nodiscard]] int workspaceOf(HWND window);
// Windows hidden because their workspace is not showing.
[[nodiscard]] QList<HWND> hiddenWindows();
// Whether a window belongs to a workspace: an ordinary top-level window of
// another program, or an app window of the shell's, shown or hidden by us.
[[nodiscard]] bool manages(HWND window);
// A window that is on screen, and was not put out of sight by us, is on the
// workspace being shown, wherever it was last: a program closed to the tray, or
// a Store app whose frame outlived it, comes up where the user is.
void claim(HWND window);
// The windows on a workspace, front first.
[[nodiscard]] QList<HWND> windowsOn(int workspace);

void switchTo(int workspace);
void switchBy(int step);
void moveToWorkspace(HWND window, int workspace);
// The same for a window being dragged: it stays under the pointer while the
// workspaces change behind it.
void carry(HWND window, int workspace);
void toggleSpecial();
// To the special workspace, or back from it.
void toggleInSpecial(HWND window);
// Shows the window's workspace and focuses it.
void focusWindow(HWND window);
// Focuses `preferred` if it is still on the showing workspace, or else the
// window last used there. Never switches workspace.
void focusBack(HWND preferred);
void focusDirection(int dx, int dy);
// Left or right half; up maximises; down restores, then centres.
void snap(HWND window, int dx, int dy);
void toggleMaximize(HWND window);
// SW_MINIMIZE, SW_MAXIMIZE or SW_RESTORE, for an administrator's window too
// (Task Manager), which Windows lets no ordinary program show or hide directly.
void showState(HWND window, int command);
void close(HWND window);
// Takes the foreground although the request did not come from the focused app.
void activate(HWND window);

// What has to be undone if the shell dies: written to a file which
// vaelestia-host reads. `kind` is 'C' (cloaked), 'H' (hidden), 'P' (moved off
// screen) or 'M' (minimise box removed).
void remember(char kind, HWND window, bool on);
[[nodiscard]] QString leftoversFile();
// Undoes what a previous run left behind.
void tidyLeftovers();

} // namespace wm
