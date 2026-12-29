#pragma once

// The slide between workspaces. Windows themselves do not move: an overlay the
// size of each screen shows the desktop with live DWM thumbnails of the windows
// on top, and those slide.

#include <qlist.h>

#include <functional>

#include <windows.h>

namespace wm::transition {

struct Layer {
    HWND window = nullptr;
    RECT frame{};  // where the window's visible frame is, in screen pixels
    int from = 0;  // offset at the start, in screen widths, or heights if vertical
    int to = 0;    // and at the end
};

// Slides `layers`, listed back to front. `covered` runs once the overlay hides
// the desktop and `finished` when the slide is over. The overlay goes when
// `settled` says the windows look as it does.
void start(QList<Layer> layers, bool vertical, std::function<void()> covered, std::function<void()> finished,
    std::function<bool()> settled);

// The radius window pictures are rounded with, in unscaled pixels.
void setCornerRadius(int radius);

// Jumps to the end of a slide in progress.
void finish();
// Whether one is.
[[nodiscard]] bool active();

} // namespace wm::transition
