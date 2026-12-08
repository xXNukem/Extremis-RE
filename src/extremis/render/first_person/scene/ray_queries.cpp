#include "extremis/render/first_person/scene/ray_queries.h"
#include "ray_scene.h"

WallHit castWallRay(const game_lab::Level& level, const Camera& camera,
                    double dx, double dy)
{
    const auto scene=extremis::render_detail::prepareRayScene(level,camera,nullptr);
    return vortex::castPreparedSceneRay(scene,{dx,dy});
}

WallHit castSceneRay(const game_lab::Level& level, const Camera& camera,
                    double dx, double dy, const std::vector<doors::Door>* doors)
{
    const auto scene=extremis::render_detail::prepareRayScene(level,camera,doors);
    return vortex::castPreparedSceneRay(scene,{dx,dy});
}
