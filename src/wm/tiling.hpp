#pragma once

// Hyprland's dwindle layout, as Caelestia sets it up: windows share the screen,
// a new one takes half of the one in use, and the focus follows the pointer.
// GUI thread only.

#include <windows.h>

namespace wm::tiling {

void setEnabled(bool enable);
[[nodiscard]] bool enabled();
void stop();
// Leaves alone every window not of this class: for trying it out without
// rearranging the user's own.
void restrictTo(const wchar_t* windowClass);
// Something changed: lay out again in a moment.
void refresh();

// Changes places with the tile that way, or goes to the screen beyond.
void swap(HWND window, int dx, int dy);
void toggleFloating(HWND window);
void toggleSplit(HWND window);
// A step wider (dx 1) or narrower (-1), taller or shorter.
void resize(HWND window, int dx, int dy);

// A window taken hold of and let go, by its own frame or with Win held. A tile
// being resized is sized here, so whoever holds it must not.
enum class Grip { Frame, Move, Resize };
// Whether a window has a tile. Any thread may ask.
[[nodiscard]] bool tiled(HWND window);
// Taken out of the tiles by hand. GUI thread only, as the rest.
[[nodiscard]] bool floats(HWND window);
void dragStarted(HWND window, Grip grip = Grip::Frame);
void dragEnded(HWND window, POINT pointer);

} // namespace wm::tiling
