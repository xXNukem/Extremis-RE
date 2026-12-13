#pragma once

#include "extremis/resources/game_lab.h"

#include <algorithm>
#include <cstdint>

namespace extremis::gameplay {
inline unsigned blastStrength(game_lab::Vertex origin, game_lab::Vertex target)
{
    const auto axis = [](unsigned a, unsigned b) {
        const auto delta = std::uint16_t(a - b);
        return std::min<unsigned>(delta, std::uint16_t(0u - delta));
    };
    const unsigned distance = std::max(axis(origin.x,target.x),axis(origin.y,target.y));
    return distance >= 800 ? 0 : 100 - distance * 100 / 800;
}

}
