#pragma once
#include <optional>
#include "extremis/world/player_collision.h"

namespace enemies {
inline bool samePolygon(collision::Location a, collision::Location b)
{
    return a.sector == b.sector && a.polygon == b.polygon;
}

// Routes through original sector links and polygon connection waypoints.
std::optional<collision::Point> waypoint(const game_lab::Level& level,
    collision::Location from, collision::Point start, collision::Location target,
    collision::Point goal);
}
