#include "extremis/render/first_person/sprites/decorative_animation.h"
#include "original_sprite_data.h"

#include <cstdint>

namespace sprites {
void DecorativeAnimation::step(Scene& scene)
{
    clock_.step(original::animation(scene.objetBank),scene.objects,scene.animateImages ? &scene.bank : nullptr);
}

void DecorativeAnimation::update(Scene& scene, double elapsedSeconds)
{
    clock_.update(elapsedSeconds,original::animation(scene.objetBank),scene.objects,
                  scene.animateImages ? &scene.bank : nullptr);
}

std::uint16_t DecorativeAnimation::tick() const
{
    return clock_.tick();
}
} // namespace sprites
