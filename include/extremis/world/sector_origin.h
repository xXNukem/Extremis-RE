#pragma once
#include "extremis/resources/game_lab.h"

#include <cstdint>
#include <optional>

namespace game_lab {
inline std::optional<Vertex> sectorPosition(const Level& level, unsigned sector, std::uint16_t x, std::uint16_t y)
{
    Vertex origin{};
    if (sector < level.sectors.size()) {
        origin = {level.sectors[sector].gx, level.sectors[sector].gy};
    } else {
        const auto trailing = sector - level.sectors.size();
        if (trailing >= level.trailingOrigins.size()) return std::nullopt;
        origin = level.trailingOrigins[trailing];
    }
    return Vertex{std::uint16_t(origin.x + x),std::uint16_t(origin.y + y)};
}

}
