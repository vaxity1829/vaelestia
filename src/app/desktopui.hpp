#pragma once

// "Replace Explorer": vaelestia-host is what Windows starts as the shell, and
// Explorer runs underneath it, so that Settings, the Store and every other app
// work as ever, while none of its own UI is shown. (The taskbar is
// taskbar.hpp's business and the Win keys winkey.hpp's.)

#include <qstring.h>

#include <functional>

namespace app {

// Its banners off, and the shell started without Explorer's sign-in delay; or
// both as they were.
void standInForDesktop(bool on);

// Makes vaelestia-host in `folder` the Windows shell from the next sign-in, or
// hands that back to Explorer. Only this user's registry.
void setWindowsShell(bool on, const QString& folder);

// Start, search and the notification centre can still come up: with a program
// run as administrator in front, the keyboard hook hears nothing. They are
// closed again, and `open` is asked for the shell's drawer in their place.
void guardPanels(bool on, std::function<void(const char*)> open = {});

// Windows' own volume and brightness pop-up stays blank: whatever the keys go
// through (some keyboards' Fn keys never reach the keyboard hook), the shell
// shows its own. It comes back when this is turned off.
void hideWindowsVolume(bool on);

} // namespace app
