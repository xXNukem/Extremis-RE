#pragma once

#include "extremis/world/door.h"
#include "extremis/world/player_collision.h"

#include <vortex/effects/effect_system.h>
#include <vortex/effects/surface_query.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace enemies::gore {

// Use static walls for impacts. A separate set of movement barriers can be
// closed even after the visible leaves have retracted. The level, static
// walls and optional doors are borrowed by the returned query object.
inline auto world(const game_lab::Level& level,const collision::World& walls,
                  const std::vector<doors::Door>* moving=nullptr) {
    return vortex::effects::ParticleWorld{walls,0.,256.,
        [&level](auto point){return collision::locate(level,point).has_value();},
        moving,2,vortex::OpeningStateView{doors::dos::phases,level.connectionStates}};
}

// Adapter between Extremis geometry and Vortex's game-independent effect API.
// The borrowed world separates static walls from the current visible leaves.
// All effects remain purely cosmetic.
struct Environment {
    const game_lab::Level* level = nullptr;
    // Static geometry only: do not mistake closed-door collision proxies for fixed walls.
    const collision::World* walls = nullptr;
    const std::vector<doors::Door>* movingDoors = nullptr;
};

struct DoorEnvironment {
    const game_lab::Level* level = nullptr;
    const std::vector<doors::Door>* doors = nullptr;
};
// Resolve a decal attached to a moving face; called after door state changes.
std::optional<vortex::effects::SurfacePose> resolveDoor(const void* context,
    std::uint32_t faceId, vortex::effects::Vec3 restPoint);

std::optional<vortex::effects::Impact> trace(void* context,
    vortex::effects::Vec3 from, vortex::effects::Vec3 to);

// Three directed, asymmetric bursts. Vortex owns trajectories,
// procedural decal variation, limits, and rendering; this is a game preset.
void emit(vortex::effects::System& system, collision::Point origin,
    double elevation, double height, collision::Point player,
    double enemyAngle, unsigned bank, unsigned tick, std::size_t enemyIndex);

// Confirmed projectile hits (including nonfatal hits) can cause a small,
// damage-weighted spray. The caller supplies the real world-space hit point.
void emitHit(vortex::effects::System& system, vortex::effects::Vec3 point,
    double shotAngle, unsigned damage, unsigned healthBefore,
    unsigned maxHealth, unsigned bank, unsigned tick, std::size_t enemyIndex);
} // namespace enemies::gore
