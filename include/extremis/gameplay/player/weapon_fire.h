#pragma once
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/world/player_collision.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"

#include <vortex/core/frame_metrics.h>
#include <vortex/core/rational_time.h>
#include <vortex/effects/ray_projectiles.h>
#include <vortex/input/pointer.h>

#include <cstddef>
#include <filesystem>

namespace enemies { class System; }

namespace player {
using FireTrigger = vortex::input::ButtonState;
enum class FireResult { None, Fired, Empty, Full };

// Receives monotonic elapsed time from the gameplay loop; rendering reads the latest state.
class WeaponFire {
public:
    WeaponFire();
    void loadGraphics(const std::filesystem::path& directory, unsigned paletteBank);
    FireResult update(const Camera& camera, const collision::World& walls, Inventory& inventory,
                      FireTrigger trigger, bool active, double seconds, enemies::System* enemies = nullptr,
                      const collision::World& doorLeaves = {});
    bool firing() const;
    unsigned barrelPhase() const;
    unsigned estimatedRate() const;
    unsigned cooldown() const; // Remaining iteration delay for single-shot weapons.
    std::size_t activeProjectiles() const;
    const sprites::Scene& scene() const;
private:
    vortex::effects::RayProjectiles<20> projectiles_;
    sprites::Scene scene_;
    vortex::WindowCounter updates_;
    vortex::ActiveIntervals intervals_;
    vortex::input::ButtonRepeat action_;
    unsigned rate_=9, phase_=0, weapon_=0;
    double flashTime_=0;
    double repeatSeconds_=0;
    FireResult attempt(const Camera& camera, Inventory& inventory);
};
}
