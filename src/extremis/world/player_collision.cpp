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
namespace {
Point add(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point subtract(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point scale(Point a, double factor) { return {a.x * factor, a.y * factor}; }
double dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
double length(Point a) { return std::hypot(a.x, a.y); }

} // namespace

bool insidePolygon(Point point, const game_lab::Sector& sector, const game_lab::Polygon& polygon)
{
    return vortex::polygonContains(point,polygon.vertices.size(),[&](std::size_t i) {
        return game_lab::worldVertex(sector,polygon.vertices[i]);
    },1e-7);
}
std::optional<Location> locate(const game_lab::Level& level, Point point, std::optional<unsigned> preferred)
{
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) return {};
    if (preferred && *preferred<level.sectors.size()) {
        const auto& sector=level.sectors[*preferred];
        for (unsigned p=0;p<sector.polygons.size();++p)
            if (insidePolygon(point,sector,sector.polygons[p])) return Location{*preferred,p};
    }
    for (unsigned s=0;s<level.sectors.size();++s)
        for (unsigned p=0;p<level.sectors[s].polygons.size();++p)
            if (insidePolygon(point,level.sectors[s],level.sectors[s].polygons[p])) return Location{s,p};
    return {};
}

double distanceToSegment(Segment segment, Point point)
{
    return length(subtract(point, vortex::closestSegmentPoint(segment.a, segment.b, point)));
}

double signedDistanceToLine(Segment segment, Point point)
{
    const auto edge = subtract(segment.b, segment.a);
    const double extent = length(edge);
    return extent > 0 ? cross(edge, subtract(point, segment.a)) / extent : 0;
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
