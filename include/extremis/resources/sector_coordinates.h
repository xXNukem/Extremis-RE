#pragma once

#include "extremis/resources/game_lab.h"
#include "vortex/core/geometry/point.h"

#include <cstdint>
#include <optional>
#include <utility>

namespace game_lab {
namespace detail {
inline vortex::Point worldPoint(const Sector& sector, Vertex vertex)
{
    return {double(sector.gx) + vertex.x, double(sector.gy) + vertex.y};
}
} // namespace detail

// Convert a vertex after the caller has established that the index is valid.
// The linear reference queries use this operation twice per candidate wall.
inline vortex::Point worldVertex(const Sector& sector, std::uint16_t index)
{
    return detail::worldPoint(sector, sector.vertices[index]);
}

// Partial sectors may lack an endpoint. Keep the file order and leave
// coincident points to the caller, which may still need the wall record.
inline std::optional<std::pair<vortex::Point, vortex::Point>>
wallEndpoints(const Sector& sector, const Wall& wall)
{
    if (!wall.verticesInRange(sector.vertices.size())) return {};
    return std::pair{worldVertex(sector, wall.vertexA), worldVertex(sector, wall.vertexB)};
}

// Visit validated walls in file order. Ray IDs, depth ties and static
// collision contacts depend on preserving this order across sectors.
template<class Visitor>
void visitStaticWalls(const Level& level, Visitor visit)
{
    for (const auto& sector : level.sectors) {
        for (const auto& wall : sector.walls) {
            if (isConnectionWall(wall.type)) continue;
            const auto a = worldVertex(sector, wall.vertexA);
            const auto b = worldVertex(sector, wall.vertexB);
            visit(a, b, wall.type);
        }
    }
}
} // namespace game_lab
