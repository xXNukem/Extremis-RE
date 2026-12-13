#pragma once

#include "extremis/gameplay/player/camera.h"
#include "extremis/resources/sprite_bank.h"
#include "extremis/world/player_collision.h"

#include <vortex/effects/sprite_burst.h>

#include <optional>

namespace enemies {
// One original world-death slot and an independent global GOUTTE timer.
class DeathEffects : private vortex::effects::SpriteBurst {
public:
    using SpriteBurst::active;
    using SpriteBurst::objects;
    using SpriteBurst::reset;
    void begin(collision::Point origin, double elevation, const Camera& camera,
               double baseHeight=270, bool bodyFragments=true, unsigned bank=1);
    void step(const Camera& camera, const collision::World& walls);
    void compose(const Camera& camera, const sprites::Bank& bank) { publish(camera.angle,bank); }
    std::optional<unsigned> slimePhase() const { return pulse(); }
};
}
