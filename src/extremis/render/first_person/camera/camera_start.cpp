#include "extremis/render/first_person/camera/camera_start.h"

#include "extremis/resources/sector_coordinates.h"
#include "../scene/ray_scene.h"
#include "extremis/world/player_collision.h"

#include <vortex/core/geometry/polygon.h>
#include <vortex/core/geometry/segment.h>
#include "vortex/core/math/constants.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace {
using vortex::math::pi;
using vortex::Point;

using vortex::PolygonBounds;
PolygonBounds polygonBounds(const game_lab::Sector& sector,const game_lab::Polygon& polygon) {
    return vortex::polygonBounds(polygon.vertices.size(),[&](std::size_t i) {
        return game_lab::worldVertex(sector,polygon.vertices[i]);
    });
}

double cameraClearance(Point point, const game_lab::Level& level,
                       const game_lab::Sector& sector, const game_lab::Polygon& polygon)
{
    double clearance=vortex::edgeClearance(point,polygon.vertices.size(),[&](std::size_t i) {
        return game_lab::worldVertex(sector,polygon.vertices[i]);
    });
    // Include portals here: the initial camera must not lie on any wall segment.
    for (const auto& other : level.sectors) {
        for (const auto& wall : other.walls) {
            clearance = std::min(clearance, segmentDistance(point,
                game_lab::worldVertex(other, wall.vertexA), game_lab::worldVertex(other, wall.vertexB)));
        }
    }
    return clearance;
}

void sampleCameraPositions(const game_lab::Level& level, const game_lab::Sector& sector,
                           const game_lab::Polygon& polygon, const PolygonBounds& bounds,
                           double& bestClearance, Camera& best)
{
    // Preserve sample order and strict comparison so ties select the same position.
    // A concave polygon's centroid is not necessarily inside it.
    constexpr int divisions = 20;
    for (int y = 1; y < divisions; ++y) {
        for (int x = 1; x < divisions; ++x) {
            const Point point{bounds.low.x + (bounds.high.x - bounds.low.x) * x / divisions,
                              bounds.low.y + (bounds.high.y - bounds.low.y) * y / divisions};
            if (!collision::insidePolygon(point, sector, polygon)) {
                continue;
            }
            const double clearance = cameraClearance(point, level, sector, polygon);
            if (clearance > bestClearance) {
                bestClearance = clearance;
                best = {point.x, point.y, 0};
            }
        }
    }
}

void faceLongestSightline(const game_lab::Level& level, Camera& camera)
{
    const auto scene=extremis::render_detail::prepareRayScene(level,camera,nullptr);
    double longest = 0;
    constexpr int directions = 36;
    for (int i = 0; i < directions; ++i) {
        const double angle = i * 2 * pi / directions;
        const auto hit = vortex::castPreparedSceneRay(scene,{std::cos(angle),std::sin(angle)});
        if (std::isfinite(hit.distance) && hit.distance > longest) {
            longest = hit.distance;
            camera.angle = angle;
        }
    }
}

} // namespace

Camera cameraAtStart(const game_lab::Level& level, const game_lab::PlayerStart& start)
{
    if (start.sector >= level.sectors.size())
        throw std::runtime_error("Invalid original player start sector");
    const auto& sector = level.sectors[start.sector];
    Camera camera{double(sector.gx) + start.x, double(sector.gy) + start.y,
                  start.angle * (2 * vortex::math::pi / 720)};
    camera.sector = start.sector;
    return camera;
}

Camera initialCamera(const game_lab::Level& level)
{
    if (level.playerStart) return cameraAtStart(level, *level.playerStart);

    constexpr double minimumClearance = 1.0;
    double bestClearance = minimumClearance;
    Camera best;
    for (const auto& sector : level.sectors) {
        for (const auto& polygon : sector.polygons) {
            if (polygon.vertices.size() < 3) {
                continue;
            }
            const auto bounds = polygonBounds(sector, polygon);
            if (std::abs(bounds.area2) < 1e-6) {
                continue;
            }
            sampleCameraPositions(level, sector, polygon, bounds, bestClearance, best);
        }
    }
    if (bestClearance > minimumClearance) {
        faceLongestSightline(level, best);
        return best;
    }
    throw std::runtime_error("No polygon interior safely clear of wall segments found");
}
