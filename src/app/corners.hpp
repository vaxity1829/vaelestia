#pragma once

// The shell's side of rounding every window as much as its own frame: see
// src/corners/protocol.hpp.

#include <qstring.h>

namespace app::corners {

// Whether the administrator part is set up on this PC.
[[nodiscard]] bool installed();
// ...and is the one in `folder`, where the shell's programs are.
[[nodiscard]] bool current(const QString& folder);

// Sets it up from `folder`, or takes it away. Both ask Windows for permission
// and wait for the answer, so neither is for the interface's thread.
bool setUp(const QString& folder);
bool takeAway();
// Who the setting up is for, as its command line takes it.
[[nodiscard]] QString userSid();

// Windows are rounded to `radius` while `on`, and as Windows does it otherwise.
void apply(bool on, int radius);

} // namespace app::corners
