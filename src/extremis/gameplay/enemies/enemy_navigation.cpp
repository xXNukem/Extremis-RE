#include "extremis/gameplay/enemies/enemy_navigation.h"

#include <vortex/world/navigation.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

namespace enemies {
namespace {
using collision::Point;
using Link=vortex::navigation::PositionedLink<Point>;
double distance(Point a, Point b) { return std::max(std::abs(a.x-b.x),std::abs(a.y-b.y)); }
}

std::optional<Point> waypoint(const game_lab::Level& level, collision::Location from,
                             Point start, collision::Location target, Point goal)
{
    // EXE 0xf723..0xf838: first least-cost Chebyshev path. A nearby link
    // changes navigation polygons before the actor physically crosses it.
    const vortex::navigation::PositionedGraph sectors{level.sectors.size(),
        [&](auto node)->const auto& { return level.sectors[node].routes; },
        [](const auto& link) { Point p{double(link.x),double(link.y)}; return Link{link.sector,p,p}; }};
    const auto polygons=[&](std::size_t node) {
        const auto& sector=level.sectors[node];
        return vortex::navigation::PositionedGraph{sector.polygons.size(),
            [&sector](auto index)->const auto& {return sector.polygons[index].connections;},
            [&sector](const auto& link) {
                const Point p{double(link.x)+sector.gx,double(link.y)+sector.gy};
                return Link{link.polygon,p,p};
            }};
    };
    return vortex::navigation::hierarchicalWaypoint(from,start,target,goal,50,sectors,polygons,
        [&](Point p,std::size_t sector){return collision::locate(level,p,unsigned(sector));},
        distance,vortex::navigation::UnlocatedPortal::direct);
}
}
