#include <vortex/world/navigation.h>
#include <cstddef>
#include <optional>
#include <vector>
#include "extremis/gameplay/enemies/enemy_navigation.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace enemies {
namespace {
using collision::Point;
double distance(Point a, Point b) { return std::max(std::abs(a.x-b.x),std::abs(a.y-b.y)); }
// EXE 0xf723..0xf838: visit each path, retain the first least Chebyshev-cost route.

}
std::optional<Point> waypoint(const game_lab::Level& level, collision::Location from,
                             Point start, collision::Location target, Point goal)
{
    // Native routing changes the navigation polygon when within 50 of its
    // waypoint, before the physical center has necessarily crossed the portal.
    using Link=vortex::navigation::PositionedLink<Point>;
    const auto region=vortex::navigation::nextWaypoint(level.sectors.size(),from.sector,target.sector,start,50,
        [&](auto node)->const auto&{ return level.sectors[node].routes; },
        [](const auto& link) { Point p{double(link.x),double(link.y)}; return Link{link.sector,p,p}; },
        distance,[&](const Link& link) {
            auto next=collision::locate(level,link.exit,link.next);
            if (!next || next->sector!=link.next) return false;
            from=*next;
            return true;
        });
    if (!region) return {};
    if (region->point) {
        goal=*region->point;
        const auto local=collision::locate(level,goal,from.sector);
        if (!local || local->sector!=from.sector) return goal;
        target=*local;
    }
    if (from.sector!=target.sector) return {};
    const auto& sector=level.sectors.at(from.sector);
    if (from.polygon==target.polygon) return goal;
    const auto polygon=vortex::navigation::nextWaypoint(sector.polygons.size(),from.polygon,target.polygon,start,50,
        [&](auto node)->const auto&{ return sector.polygons[node].connections; },
        [&](const auto& link) {
            const Point p{double(link.x)+sector.gx,double(link.y)+sector.gy};
            return Link{link.polygon,p,p};
        },distance,[](const Link&){return true;});
    if (!polygon) return {};
    if (polygon->point) return polygon->point;
    return goal;
}
}
