#pragma once

// The shell's panels borrow the keyboard from the app in use (the launcher, the
// sidebar). When the last of them lets go, the app gets it back, as a layer
// surface closing does under Hyprland. GUI thread only.

#include <functional>

namespace wm::handover {

// A panel is about to take the keyboard.
void borrow();
// A panel has let go of it. Nothing happens while `stillWanted` says another
// panel holds on, or once something else has the focus.
void giveBack();
// The app borrowed from minimised itself when it lost the keyboard (a game with
// the screen to itself): it is brought back when the keyboard is.
void steppedAside(void* window);
// Something was just started: the focus is for it, not for the lender.
void launched();
void setStillWanted(std::function<bool()> stillWanted);

} // namespace wm::handover
