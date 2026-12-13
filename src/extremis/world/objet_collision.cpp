#include "extremis/world/objet_collision.h"

#include "extremis/resources/sector_coordinates.h"
#include "extremis/resources/sprite_bank.h"

#include <vortex/core/geometry/box_contact.h>
#include <vortex/core/math/heading.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace collision {
namespace {
// Original uint16 tables, file offsets 0x5d4f, 0x5da5, 0x5e09, 0x5e7f,
// 0x5ed7, 0x5f31, 0x5fa5, 0x6009, 0x606d, 0x60c9.
constexpr std::array<std::array<unsigned,31>,10> extents{{
    {{200,200,200,200,80,80,80,0,0,80,80,80,0,0,0,80,80,80,80,80,80,150}},
    {{200,200,0,0,100,80,80,80,100,100,100,100,80,0,80,150,0,80,80,100,0}},
    {{200,200,150,0,0,0,0,80,80,100,100,80,0,150,80,80,80,80,80,80,100,100,0,0,0,0,0,0,0}},
    {{200,200,80,80,100,0,80,80,0,100,80,0,0,0,0,0,0,80,80,80,100,100,0,0,0,0,80,80,80,80}},
    {{200,200,100,100,100,80,80,80,150,80,100,80,100,100}},
    {{200,200,0,0,0,0,0,80,80,80,80,0,0,0,0,0,0,0,0,0,0,0,0,100,150,100,80,80,80,100,100}},
    {{200,200,0,0,0,150,80,80,80,0,0,100,80,80,100,80,0,150,100,80,80,100,0,0,0,80,80}},
    {{200,200,100,80,80,80,80,80,0,100,80,0,0,0,0,0,0,80,100,100,80,100,80}},
    {{80,80,80,80,80,100,100,100,80,100,100,120,100,100,100,100,100,80,80,100,100,100,100,100,100,100,100}},
    {{120,100,100,80,100,80,100,80,100,100,100,120,100,100,80,120,100,80,120}}
}};

std::size_t currentImage(const sprites::Scene* scene, unsigned sector, std::size_t entity,
                         std::size_t original)
{
    if (!scene) return original;
    for (std::size_t i = 0; i < scene->placements.size(); ++i) {
        const auto& placement = scene->placements[i];
        if (placement.sourceSector == sector && placement.sourceEntity == entity)
            return scene->objects[i].image;
    }
    return original;
}
} // namespace

unsigned objetExtent(unsigned bank, std::size_t image)
{
    static_assert(extents.size() == sprites::detail::objetCounts.size());
    if (!sprites::detail::hasObjetDimensions(bank, image)) return 0;
    return extents[bank - 1][image];
}

Point constrainObjets(const game_lab::Level& level, unsigned sectorIndex,
                      Point before, Point candidate, const sprites::Scene* scene,
                      std::uint16_t* enemyAngle)
{
    if (sectorIndex >= level.sectors.size()) return candidate;
    const auto& sector = level.sectors[sectorIndex];
    // Only a matching scene with one placement per object can override the native image.
    if (scene && (scene->objetBank != level.objetBank || scene->placements.size() != scene->objects.size()))
        scene = nullptr;
    const auto bounds = [&](std::size_t i) -> std::optional<vortex::BoxBounds> {
        const auto& entity = sector.entitiesA[i];
        if ((entity.type & 0x2000) || !(entity.type & 0x1000) ||
            entity.vertex >= sector.vertices.size()) return {};
        const auto image = currentImage(scene, sectorIndex, i, entity.type & 0xff);
        const double radius = objetExtent(level.objetBank, image);
        if (radius == 0) return {};
        const auto [x, y] = game_lab::worldVertex(sector, entity.vertex);
        return vortex::BoxBounds{{x - radius, y - radius}, {x + radius, y + radius}};
    };
    const auto onContact = [enemyAngle](std::size_t, vortex::BoxFace face) {
        if (!enemyAngle) return;
        constexpr int normals[]{0, 180, 360, 540};
        const int normal = normals[static_cast<unsigned>(face)];
        // DOS 0x10ff7 / 0x3e9e: normalize each angle to [-360,360]
        // before subtracting. Preserve the sign at the antipodal tie.
        const int delta = vortex::signedHeadingDelta(*enemyAngle, normal, 720);
        const int turn = delta < 0 ? -80 : 80;
        *enemyAngle = static_cast<std::uint16_t>((*enemyAngle + turn + 720) % 720);
    };
    return vortex::resolveBoxEntries(before, candidate, sector.entitiesA.size(),
                                     vortex::BoxBoundary::halfOpen, bounds, onContact);
}

Point constrainEnemyObjets(const game_lab::Level& level, unsigned destinationSector,
                           game_lab::EnemyRecord& enemy, Point candidate,
                           const sprites::Scene* scene)
{
    if (destinationSector >= level.sectors.size()) return candidate;
    const auto& sector = level.sectors[destinationSector];
    // DOS 0xe676/0xeb37/0xf042: after a sector change, the candidate and
    // objects are destination-local, but the previous XY are the actor's
    // stored words from its old sector. Express those words in the box's frame.
    const Point previous = game_lab::detail::worldPoint(sector, {enemy.x, enemy.y});
    return constrainObjets(level,destinationSector,previous,candidate,scene,&enemy.angle);
}
}
