#pragma once

#include "extremis/world/player_collision.h"
#include "extremis/world/door.h"
#include "vortex/effects/effect_system.h"

#include <cstddef>
#include <optional>

namespace enemies::gore {

// Adapter between Extremis geometry and Vortex's game-independent effect API.
// The borrowed world includes currently closed/solid doors; portal faces are
// deliberately not synthesized here. All effects remain purely cosmetic.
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

// A directed, asymmetric pair of material bursts. Vortex owns trajectories,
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
