#pragma once

namespace app {

// Makes windows impossible to minimise (see minimize.cpp); false undoes it.
void blockMinimizing(bool block);
[[nodiscard]] bool minimizingBlocked();
// Whether a click at this screen point would hit a minimise button. Safe to
// call from the mouse hook's thread.
[[nodiscard]] bool isMinimizeButton(long x, long y);

} // namespace app
