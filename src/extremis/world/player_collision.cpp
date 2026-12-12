#include <vortex/core/geometry/polygon.h>
#include <vortex/core/geometry/circle_sweep.h>
#include <vortex/core/geometry/segment.h>
#include <cstddef>
#include "extremis/world/player_collision.h"
#include "extremis/resources/sector_coordinates.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace collision {
bool insidePolygon(Point point, const game_lab::Sector& sector, const game_lab::Polygon& polygon)
{
    return vortex::polygonContains(point,polygon.vertices.size(),[&](std::size_t i) {
        return game_lab::worldVertex(sector,polygon.vertices[i]);
    },1e-7);
}
std::optional<Location> locate(const game_lab::Level& level, Point point, std::optional<unsigned> preferred)
{
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) return {};
    const auto found=vortex::locatePolygon(level.sectors,preferred,[&](const auto& sector,const auto& polygon) {
        return insidePolygon(point,sector,polygon);
    });
    if (found) return Location{unsigned(found->first),unsigned(found->second)};
    return {};
}

double distanceToSegment(Segment segment, Point point)
{
    const auto nearest=vortex::closestSegmentPoint(segment.a,segment.b,point);
    return std::hypot(point.x-nearest.x,point.y-nearest.y);
}

double signedDistanceToLine(Segment segment, Point point)
{
    return vortex::orientedLineDistance(segment.a,segment.b,point);
}

bool overlaps(Segment segment, Point center, double radius)
{
    return distanceToSegment(segment, center) < radius;
}

std::optional<double> rayDistance(Segment segment, Point start, Point direction, double range)
{
    return vortex::raySegmentDistance(segment.a, segment.b, start, direction, range);
}

std::optional<double> rayDistance(const World& world, Point start, Point direction, double range)
{
    return vortex::nearestSegmentDistance(world,start,direction,range);
}

std::optional<double> rayDistance(const World& faces, Point start, Point direction, double range,
                                  Point view)
{
    return vortex::nearestSegmentDistance(faces,start,direction,range,view);
}

World staticWorld(const game_lab::Level& level)
{
    World world;
    for (const auto& sector : level.sectors) {
        for (const auto& wall : sector.walls) {
            if ((wall.type & 0xf000) == 0x1000) continue;
            world.push_back({game_lab::worldVertex(sector, wall.vertexA),
                             game_lab::worldVertex(sector, wall.vertexB)});
        }
    }
    return world;
}

Point move(const World& world, Point start, Point displacement, const Settings& settings)
{
    return vortex::slideCircle(world,start,displacement,{settings.radius,settings.skin,settings.maxContacts});
}
} // namespace collision
