#pragma once

// The pictures that move when tiles do. While they move, a sheet on each screen
// shows every window under the shell's panels as a live thumbnail, and the real
// windows go straight to their places beneath it, unseen: however slow a program
// is to redraw, the movement is not. A window's movement, its opening and its
// going to or from the bar each keep their own time, so one can begin while
// another is still under way. GUI thread only; the work is done on a thread of
// its own, a step for every frame the screen shows.

#include <qlist.h>

#include <windows.h>

namespace wm::animator {

struct Step {
    HWND window = nullptr;
    RECT from{}; // its visible frame now, unless it is already on its way
    RECT to{};   // and where that goes
    bool opening = false; // new here: grows and fades in
};

// Into the bar at the foot of the screen, or back out of it.
struct Stow {
    HWND window = nullptr;
    RECT frame{};   // its visible frame on screen
    RECT dock{};    // what it shrinks to
    RECT borders{}; // the invisible edge around the frame, unknown once minimised
    bool away = true;
};

// Returns once the sheets cover the screens: the windows may then be moved.
// `held` is a window in the user's hand, raised above the sheets by the caller.
void play(const QList<Step>& steps, const QList<Stow>& stows, HWND held);
[[nodiscard]] bool moving();
// Takes the sheets down at once, leaving the windows where they are.
void finish();
void stop();

} // namespace wm::animator
