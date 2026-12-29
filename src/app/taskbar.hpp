#pragma once

// Puts the Windows taskbar away while the shell runs, and brings it back.
// Explorer keeps running: it still provides Store apps, notifications and the
// Win key combinations.

namespace app {

// Hides the taskbar and keeps it hidden. A guard process brings it back if the
// shell ends without doing so itself.
void hideTaskbar();
void restoreTaskbar();

} // namespace app
