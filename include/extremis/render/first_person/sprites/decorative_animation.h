#pragma once
#include <vortex/render/first_person/sprites/image_animation.h>

#include <cstdint>
#include "extremis/render/first_person/sprites/sprite_scene.h"

namespace sprites {

// Shared decorative animation phase. 18 Hz is a port adaptation, not DOS timing.
class DecorativeAnimation {
public:
    static constexpr double stepSeconds = 1.0 / 18.0;
    void update(Scene& scene, double elapsedSeconds);
    void step(Scene& scene);
    std::uint16_t tick() const;

private:
    vortex::sprites::SpritePlayback<std::uint16_t> clock_{stepSeconds,1e-9};
};

} // namespace sprites
