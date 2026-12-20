#include "extremis/gameplay/enemies/enhanced_gore.h"

#include <vortex/effects/impact_response.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace enemies::gore {
namespace {
std::uint32_t emissionSeed(collision::Point origin, unsigned bank, unsigned tick, std::size_t enemyIndex)
{
    return 0x9e3779b9u * std::uint32_t(enemyIndex + 1) ^ 0x85ebca6bu * std::uint32_t(tick + 1) ^
           (std::uint32_t(std::lround(origin.x)) << 13) ^ std::uint32_t(std::lround(origin.y)) ^
           std::uint32_t(bank * 97);
}
const vortex::effects::SplashProfile& splash()
{
    static const auto profile = vortex::effects::directedSplash();
    return profile;
}
} // namespace

std::optional<vortex::effects::Impact> trace(void* context,
    vortex::effects::Vec3 from, vortex::effects::Vec3 to)
{
    const auto* env=static_cast<const Environment*>(context);
    if (!env || !env->level || !env->walls) return {};
    return world(*env->level,*env->walls,env->movingDoors).trace(from,to);
}

std::optional<vortex::effects::SurfacePose> resolveDoor(const void* context,
    std::uint32_t faceId, vortex::effects::Vec3 restPoint)
{
    const auto* env=static_cast<const DoorEnvironment*>(context);
    if (!env || !env->level) return {};
    return world(*env->level,{},env->doors).resolve(faceId,restPoint);
}

void emit(vortex::effects::System& system, collision::Point origin,
    double elevation, double height, collision::Point player,
    double enemyAngle, unsigned bank, unsigned tick, std::size_t enemyIndex)
{
    // One world-space emission point: the geometric centre of the dying actor.
    // All trajectories originate here, and marks appear ONLY after a collision.
    const double z=std::clamp(elevation+height*.50,14.0,242.0);
    const auto seed = emissionSeed(origin, bank, tick, enemyIndex);

    splash().burst(system, {origin.x,origin.y,z}, {origin.x-player.x,origin.y-player.y},
                  enemyAngle,seed);
}

// The impact burst also runs on the hit that starts the death animation.
void emitHit(vortex::effects::System& system, vortex::effects::Vec3 point,
    double shotAngle, unsigned damage, unsigned healthBefore,
    unsigned maxHealth, unsigned bank, unsigned tick, std::size_t enemyIndex)
{
    const auto seed = emissionSeed({point.x, point.y}, bank, tick, enemyIndex) ^
                      (std::uint32_t(healthBefore) * 41u);
    // One confirmed hit, without a blast. Keep the native response and
    // rounding order independent of the later release animation.
    const auto& profile = splash();
    const double maximum = std::max(1u,maxHealth);
    const double relative = std::min(1.0,damage/maximum);
    const double excess = std::clamp((double(damage)-healthBefore)/maximum,0.0,1.0);
    const double impulse = std::min(1.0,damage*.65/5.0);
    vortex::effects::Spray event;
    event.point = point;
    event.direction = {std::cos(shotAngle),std::sin(shotAngle),profile.directionZ};
    // Preserve the single rounding of the old one-hit contribution.
    const double response = relative*.40+excess*.20+impulse*.15;
    event.strength = std::clamp(std::fma(.1,.10,response),0.0,1.0);
    event.radiality = profile.radiality;
    event.gain = damage>=healthBefore ? 1.40 : 1.0;
    event.seed = seed;
    vortex::effects::emitSpray(system,event,profile.contact);
}
} // namespace enemies::gore
