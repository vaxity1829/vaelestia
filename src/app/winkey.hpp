#pragma once

// The shell's keyboard and mouse hooks:
//   - a tap of the Windows key opens the launcher instead of the Start menu
//   - Hyprland's binds: Win+1..0 workspaces, Win+Q close, Win+drag, ...
//   - the volume keys drive the shell's own volume pop-up
//   - clicks on minimise buttons are dropped while minimising is blocked
//   - while standing in for Explorer's desktop, the keys that open its panels
//     open the shell's instead
// Other combinations, such as Win+L and Win+V, stay with Windows.

#include <functional>

namespace app {

struct InputOptions {
    bool tapOpensLauncher = true;
    bool binds = true;
    bool replacesExplorer = false;
    // Opens one of the shell's drawers, by name. GUI thread.
    std::function<void(const char*)> openDrawer;
};

// Runs `tapped` on the GUI thread for every lone tap of a Windows key. Calling
// again only changes the options.
void installInputHooks(std::function<void()> tapped, InputOptions options);
void removeInputHooks();

} // namespace app
