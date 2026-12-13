#pragma once
#include <vortex/render/first_person/sprites/image_animation.h>

#include "extremis/render/first_person/sprites/sprite_scene.h"

namespace sprites {

// Original OBJET falling sprites. Real-time cadence is not calibrated.
class Animation {
public:
    static constexpr double provisionalStepSeconds = 0.1;
    void update(Scene& scene, double elapsedSeconds);

private:
    // SUB 20 / JNS / ADD 256. The 64-step cycle preserves the authored
    // initial z=256 until the first simulation update.
    vortex::sprites::WrappedHeights heights_{provisionalStepSeconds,-20,256,64,1e-9};
};

} // namespace sprites
