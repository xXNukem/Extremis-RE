#include <cstddef>
#include "extremis/render/first_person/sprites/sprite_animation.h"

namespace sprites {
namespace {
bool falls(unsigned bank, std::size_t image)
{
    switch (bank) {
    case 1: return image == 14;
    case 2: return image == 3;
    case 3: return image == 5;
    case 4: return image == 11 || image == 15;
    case 6: return image == 2 || image == 5;
    case 7: return image == 2 || image == 23;
    case 8: return image == 12 || image == 14;
    default: return false;
    }
}
} // namespace

void Animation::update(Scene& scene, double elapsedSeconds)
{
    heights_.update(elapsedSeconds,scene.objects,[&](auto image){return falls(scene.objetBank,image);});
}

} // namespace sprites
