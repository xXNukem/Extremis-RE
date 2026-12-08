#include <cstddef>
#include <array>
#include <cstdint>
#include "extremis/render/first_person/materials/wall_animation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wall_animation {
namespace {
// EXTREMIS.EXE file 0x1524f..0x1526e, used at 0x151f2.
constexpr std::array<unsigned, 32> indicatorMasks{
    0,1,2,4,8,16,32,64,32,16,8,4,2,1,0,1,
    3,7,15,31,63,127,63,31,15,7,3,1,0,127,0,127
};

} // namespace

bool isAnimated(std::size_t material)
{
    return material >= 11 && material <= 13;
}

std::array<Overlay, 10> overlays(std::uint16_t tick)
{
    std::array<Overlay, 10> result{{
        {12, std::size_t(4 + (tick & 7)), 10, 25},
        {12, std::size_t(12 + tick % 6), 36, 25},
        {13, std::size_t((tick >> 5) & 3), 11, 17}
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
    if (materials.textures.size() < 14 || images.textures.size() != 20) {
        throw std::runtime_error("Wall animation requires DALLE1 and ADALLE");
    }
    const auto sequence=overlays(tick);
    std::array<vortex::TexturePatch,10> patches;
    for (std::size_t i=0;i<sequence.size();++i) {
        const auto& overlay=sequence[i];
        patches[i]={overlay.material,&images.textures[overlay.image],overlay.x,overlay.y};
    }
    if (!materials.applyPatches(patches.data(),patches.size()))
        throw std::runtime_error("Wall animation patch exceeds material");

}

bool Clock::advance(double elapsedSeconds)
{
    if (!std::isfinite(elapsedSeconds) || elapsedSeconds <= 0) return false;
    const auto previous = tick();
    constexpr double cycle = 65536 * provisionalTickSeconds;
    phase_ = std::fmod(phase_ + std::fmod(elapsedSeconds, cycle), cycle);
    return previous != tick();
}

std::uint16_t Clock::tick() const
{
    // Small tolerance prevents frame partition rounding from delaying a boundary.
    return static_cast<std::uint16_t>(
        static_cast<unsigned>(std::floor(phase_ / provisionalTickSeconds + 1e-9)) & 65535);
}
} // namespace wall_animation
