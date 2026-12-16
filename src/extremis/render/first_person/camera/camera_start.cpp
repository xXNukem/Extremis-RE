#include "extremis/render/first_person/camera/camera_start.h"

#include "extremis/resources/sector_coordinates.h"
#include "../scene/ray_scene.h"
#include <vortex/core/geometry/slide.h>
#include <vortex/core/math/constants.h>
#include <vortex/world/viewpoint.h>

#include <cstddef>
#include <stdexcept>
#include <vector>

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

    // Portals also constrain the fallback spawn. Retain the original grid,
    // minimum clearance, tie order and 36-direction heading search.
    std::vector<vortex::Segment> obstacles;
    for (const auto& sector : level.sectors) {
        for (const auto& wall : sector.walls)
            obstacles.push_back({game_lab::worldVertex(sector, wall.vertexA),
                                 game_lab::worldVertex(sector, wall.vertexB)});
    }
    const auto candidate = vortex::world::interiorViewpoint(level.sectors,
        [](const auto& sector, const auto& polygon, std::size_t i) {
            return game_lab::worldVertex(sector, polygon.vertices[i]);
        }, obstacles, 20, 1., 1e-7, 1e-6);
    if (!candidate) throw std::runtime_error("No polygon interior safely clear of wall segments found");

    Camera camera{candidate->point.x, candidate->point.y, 0};
    const auto scene = extremis::render_detail::prepareRayScene(level, camera, nullptr);
    camera.angle = vortex::world::longestSightline(36, [&](vortex::Point ray) {
        return vortex::castPreparedSceneRay(scene, ray).distance;
    });
    return camera;
}
