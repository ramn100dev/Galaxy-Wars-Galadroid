#pragma once

// Twin-stick (360 degree) controls for Geometry Wars: Galaxies (DS, Europe).
//
// The game already steers the ship and its gun with two fixed-point direction
// vectors that its per-tick input routine rebuilds from the D-pad (8 directions),
// the face buttons (8 directions) or the stylus (any angle). The hook lets that
// routine run unchanged and then, only while an analog stick is outside its dead
// zone, overwrites the vector with the stick's exact direction. Menus, saves and
// every control option of the game keep working as on the DS.

#include <dsr/frontend.h>

namespace dsr {
class Machine;
}

namespace galaxies {

enum class InstallResult { Installed, NotThisGame };

// Call once after the machine is built and before the first frame.
InstallResult install_controls(dsr::Machine& machine);

// Call before every frame with the input that frame will use. The move vector's
// length (0..1] scales the thrust; a unit vector is the DS full speed.
void set_analog_input(const dsr::InputState& input);

// True while a level or a Retro Evolved game is being played (not in menus, the pause
// menu, Game Over or the results screen), from the game's own screen state.
bool in_gameplay();

// The on-screen controls this moment calls for: play or menu, the R (next target) button
// in Simultaneous, and touch-screen play for the Versus guest (`wireless_guest`: this
// console joined someone else's game), who places enemies with the stylus.
dsr::PlayContext play_context(bool wireless_guest);

} // namespace galaxies
