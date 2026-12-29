#pragma once

#include <windows.h>

namespace wm {

// Cloaking is how Windows itself puts away the windows of other virtual desktops:
// the window stops being drawn and clicked, while its program is told nothing and
// so cannot hold things up. False if Windows would not do it for this window.
bool setCloaked(HWND window, bool cloaked);

} // namespace wm
