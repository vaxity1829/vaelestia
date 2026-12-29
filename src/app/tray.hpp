#pragma once

// What makes the shell livable as a Windows program: one running copy, a tray
// icon to reach it and quit it, and the switches Windows users need to control.

#include <qstring.h>

namespace app {

// Returns false if another copy is already running; `command` (an IPC call such
// as "drawers.toggle:launcher") is then handed to it. `restarting` waits for the
// previous copy to leave instead.
bool claimSingleInstance(const QString& command, bool restarting);

// Applies the saved switches to this process. Call before loading the shell.
void applySettings();

// Shows the tray icon; it goes away with the application.
void installTray();

// Takes over the Windows key and the taskbar as the tray menu says to, until the
// application quits.
void applyDesktopSettings();

// Runs an IPC call such as "drawers.toggle:launcher".
void invoke(const QString& command);

} // namespace app
