#pragma once

#include "extremis/resources/game_lab.h"

#include <cstdint>

namespace extremis_test {
// The wall faces a viewer at (50, 100). Keep coordinates in the unsigned map format.
inline game_lab::Sector panelSector(std::uint16_t type, std::uint16_t contents)
{
    game_lab::Sector sector{};
    sector.vertices = {{100, 200}, {100, 0}};
    sector.walls = {{0, 1, type, contents}};
    return sector;
}
} // namespace extremis_test
