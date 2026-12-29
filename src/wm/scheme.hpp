#pragma once

// The colours of the scheme in use, for what is drawn outside the shell's own
// windows. Read again when the scheme changes. GUI thread only.

#include <windows.h>

namespace wm::scheme {

// `name` as scheme.json has it, e.g. "primary".
[[nodiscard]] COLORREF colour(const char* name, COLORREF fallback);

} // namespace wm::scheme
