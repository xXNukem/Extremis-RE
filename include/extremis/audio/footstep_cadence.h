#pragma once

#include <vortex/world/player_motion.h>

namespace audio {

// Distance adaptation of the original gait at its 18 FPS reference:
// phase +16 per 10 world units, threshold 144, post-request phase 28.
// This is the distance reference used by footstep_tests. The game samples
// the original time-based gait with PlanarMotion in player_control.cpp.
struct FootstepCadence : vortex::StrideCadence {
    FootstepCadence() : StrideCadence(90,80,1e-9,1e-9) {}
};

} // namespace audio
