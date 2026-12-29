#pragma once

// Keeps the keyboard reachable. Some programs running as administrator (MSI's
// OmApSvcBroker is one) own a tiny window that Windows focuses when the window in
// use closes or minimises. No key reaches the shell while it has the focus: the
// Windows key opens the Start menu and the workspace shortcuts do nothing. The
// shell may not touch such a window, so an unseen one of its own is kept directly
// above it. Windows gets to ours first, and ours passes the focus on.

#include <functional>

#include <windows.h>

namespace wm::focusguard {

// `next` names the window that should have the focus, or null for the desktop.
void start(std::function<HWND()> next);
void stop();

} // namespace wm::focusguard
