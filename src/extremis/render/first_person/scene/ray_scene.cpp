#include <cstddef>
#include <cstdint>
#include <vector>
#include "ray_scene.h"
#include "extremis/resources/sector_coordinates.h"

namespace extremis::render_detail {
namespace {
bool isStaticRayWall(const game_lab::Wall& wall)
{
    return (wall.type & 0xf000) != 0x1000;
}

template <typename Visitor>
void forEachStaticRayWall(const game_lab::Level& level, Visitor visit)
{
    // The grid and the prepared wall list must assign IDs in the same order.
    for (const auto& sector : level.sectors) {
        for (const auto& wall : sector.walls) {
            if (!isStaticRayWall(wall)) continue;
            const auto a = game_lab::worldVertex(sector, wall.vertexA);
            const auto b = game_lab::worldVertex(sector, wall.vertexB);
            visit(a,b,wall.type);
        }
    }
}

} // namespace

void loadRayWorld(vortex::first_person::RayWorld& world,const game_lab::Level& level,vortex::first_person::RayIndex mode)
{
    world.replace([&](auto emit){forEachStaticRayWall(level,emit);},mode);
}

// One-shot camera and diagnostic queries do not need a resident index.
vortex::PreparedRayScene prepareRayScene(const game_lab::Level& level, const Camera& camera,
                                 const std::vector<doors::Door>* doors)
{
    vortex::PreparedRayScene scene;
    // Preserve the original sector/wall traversal order for exact tie-breaking.
    std::size_t count = 0;
    for (const auto& sector : level.sectors) count += sector.walls.size();
    const Point origin{camera.x,camera.y};
    vortex::prepareStaticSurfaces(scene,origin,[&](auto emit){forEachStaticRayWall(level,emit);},count);
    if (doors) vortex::prepareOpeningSurfaces(scene,origin,*doors,
        vortex::OpeningStateView{doors::dos::phases,level.connectionStates});
    return scene;
}

StaticRayGrid::StaticRayGrid(const game_lab::Level& level, bool force)
    : level_(&level), index([&](auto emit) {
        forEachStaticRayWall(level,[&](Point a, Point b, std::uint16_t) { emit(a,b); });
    },force) {}

bool StaticRayGrid::matches(const game_lab::Level& level) const { return level_ == &level; }
bool StaticRayGrid::valid() const { return index.valid(); }
std::size_t StaticRayGrid::bytes() const { return index.bytes() - sizeof(index) + sizeof(*this); }

double StaticRayGrid::backtrack(const Camera& camera) const { return index.backtrack({camera.x,camera.y}); }
vortex::RayHit StaticRayGrid::cast(const vortex::PreparedRayScene& scene, const Camera& camera, Point direction,
             double backtrack, unsigned* visitedCells, std::size_t* testedWalls)
{
    return index.cast(scene,{camera.x,camera.y},direction,backtrack,visitedCells,testedWalls);
}

} // namespace extremis::render_detail
