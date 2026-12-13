#pragma once

#include "extremis/resources/texture_bank.h"

#include "vortex/render/first_person/sprites/sprite_types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace sprites {

namespace detail {
// Only the authored OBJET entries have both world heights and collision
// extents. A bank may also hold extra source frames for animation.
inline constexpr std::array<unsigned, 10> objetCounts{22, 21, 29, 30, 14, 31, 27, 23, 27, 19};
constexpr bool hasObjetDimensions(unsigned bank, std::size_t image)
{
    return bank >= 1 && bank <= objetCounts.size() && image < objetCounts[bank - 1];
}
} // namespace detail

using Image = vortex::sprites::Image;
using Bank = vortex::sprites::Bank;

struct MonsterBank {
    using Mask = std::array<std::uint8_t, 8>;
    Bank images;
    std::vector<Mask> masks;
};
MonsterBank loadMonsterBank(const std::filesystem::path&,unsigned bank,unsigned palette);
Bank decode(const std::vector<std::uint8_t>& bytes,
            const std::array<wall_textures::Rgb, 256>& palette);
Bank load(const std::filesystem::path& file, const std::array<wall_textures::Rgb,256>& palette);
Bank load(const std::filesystem::path& directory, std::uint16_t objetBank,
          std::uint16_t palBank);

} // namespace sprites
