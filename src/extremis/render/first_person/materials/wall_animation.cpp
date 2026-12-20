#include "extremis/render/first_person/materials/wall_animation.h"

#include <vortex/core/animation.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace wall_animation {
namespace {
// EXTREMIS.EXE file 0x1524f..0x1526e, used at 0x151f2.
constexpr std::array<unsigned, 32> indicatorMasks{
    0,1,2,4,8,16,32,64,32,16,8,4,2,1,0,1,
    3,7,15,31,63,127,63,31,15,7,3,1,0,127,0,127
};

void validate(const wall_textures::Bank& materials,const wall_textures::Bank& images)
{
    if (materials.textures.size() < 14 || images.textures.size() != 20)
        throw std::runtime_error("Wall animation requires DALLE1 and ADALLE");
}
} // namespace

bool isAnimated(std::size_t material)
{
    return material >= 11 && material <= 13;
}

std::array<Overlay, 10> overlays(std::uint16_t tick)
{
    std::array<Overlay, 10> result{{
        {12, std::size_t(4 + vortex::animation::tickFrame(tick,8)), 10, 25},
        {12, std::size_t(12 + vortex::animation::tickFrame(tick,6)), 36, 25},
        {13, vortex::animation::tickFrame(tick,4,32), 11, 17}
    }};
    const unsigned mask = indicatorMasks[tick & 31];
    for (unsigned row = 0; row < 7; ++row) {
        // Bit 5 reverses the direction. The original pre-shifts AL once and
        // then tests carry after each SHL, giving bits 6,5,...,0.
        const unsigned bit = (tick & 32) ? 6 - row : row;
        result[3 + row] = {11, (mask & (1u << bit)) ? 19u : 18u,
                           12, 14 + int(row) * 7};
    }
    return result;
}

void compose(wall_textures::Bank& materials, const wall_textures::Bank& images,
             std::uint16_t tick)
{
    validate(materials,images);
    if (!vortex::composeTextures(materials,images,overlays(tick)))
        throw std::runtime_error("Wall animation patch exceeds material");
}

void Clock::update(double elapsedSeconds,wall_textures::Bank& materials,const wall_textures::Bank& images)
{
    validate(materials,images);
    if (!clock_.update(elapsedSeconds,materials,images,overlays))
        throw std::runtime_error("Wall animation patch exceeds material");
}

bool Clock::advance(double elapsedSeconds)
{
    return clock_.advance(elapsedSeconds);
}

std::uint16_t Clock::tick() const
{
    return static_cast<std::uint16_t>(clock_.frame());
}
} // namespace wall_animation
