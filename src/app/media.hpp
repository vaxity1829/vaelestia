#pragma once

// The volume keys, and the laptop's brightness keys, shown in the shell's own
// pop-up.

#include <functional>

namespace app {

// One key press up (+1) or down (-1) on the default output.
void changeVolume(int direction);
void toggleMute();

// Calls `changed` with 0..1 (on the GUI thread) when the panel's brightness
// changes, whoever changed it.
void watchBrightness(std::function<void(double)> changed);
void stopWatchingBrightness();

} // namespace app
