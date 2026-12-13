#include "extremis/gameplay/enemies/enhanced_gore.h"
#include "vortex/effects/impact_response.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace enemies::gore {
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
    const std::uint32_t seed=0x9e3779b9u*std::uint32_t(enemyIndex+1) ^
        0x85ebca6bu*std::uint32_t(tick+1) ^
        (std::uint32_t(std::lround(origin.x))<<13) ^
        std::uint32_t(std::lround(origin.y)) ^ std::uint32_t(bank*97);

    std::array<vortex::effects::Burst,3> jets;
    auto& slime=jets[0];
    // Main spray is partly camera-facing so it reads on screen immediately.
    slime.direction={-1,0,.35};
    slime.count=46;slime.coneRadians=1.05;
    slime.speedMin=520;slime.speedMax=930;
    slime.lifetime=1.10;slime.gravity=230;
    slime.markSizeMin=28;slime.markSizeMax=78;
    slime.decalChance=.94;slime.material=0;slime.materialVariants=8;slime.seed=seed|1u;

    // Separate jets break the symmetry without spraying in a 360° wall ring.
    auto& left=jets[1];
    left.direction={.32,.95,.34};
    left.count=18;left.coneRadians=.82;
    left.speedMin=720;left.speedMax=1260;
    left.lifetime=.86;left.gravity=240;
    left.markSizeMin=12;left.markSizeMax=41;
    left.decalChance=.92;left.materialVariants=8;
    left.seed=(seed^0x6a09e667u)|1u;

    auto& right=jets[2];
    right.direction={.78,-.40,.48};
    right.count=12;right.coneRadians=1.05;
    right.speedMin=650;right.speedMax=1130;
    right.lifetime=.94;right.gravity=210;
    right.markSizeMin=13;right.markSizeMax=49;
    right.decalChance=.87;right.materialVariants=8;
    right.seed=(seed^0xbb67ae85u)|1u;
    system.emitJets({origin.x,origin.y,z},{origin.x-player.x,origin.y-player.y},
                    enemyAngle,1e-5,jets.data(),jets.size());
}

// Outpost 33-style nonfatal blood spray: one burst per confirmed enemy hit,
// with directional jets, damage-weighted intensity and genuine impact stains.
void emitHit(vortex::effects::System& system, vortex::effects::Vec3 point,
    double shotAngle, unsigned damage, unsigned healthBefore,
    unsigned maxHealth, unsigned bank, unsigned tick, std::size_t enemyIndex)
{
    vortex::effects::DamageEvent event;
    event.point=point;
    event.direction={std::cos(shotAngle),std::sin(shotAngle),.16};
    event.damage=damage;event.healthBefore=healthBefore;
    event.maximumHealth=std::max(1u,maxHealth);
    event.impulse=double(damage)*.65;
    event.radiality=.09;event.intensity=damage>=healthBefore?1.40:1.0;
    event.seed=(0x9e3779b9u*std::uint32_t(enemyIndex+1)) ^
        (0x85ebca6bu*std::uint32_t(tick+1)) ^
        (std::uint32_t(std::lround(point.x))<<13) ^
        std::uint32_t(std::lround(point.y)) ^
        (std::uint32_t(healthBefore)*41u) ^ std::uint32_t(bank*97);
    vortex::effects::ImpactPreset preset;
    preset.minParticles=22;preset.maxParticles=48;preset.hardCap=56;
    preset.backSprayFraction=.45;preset.originJitter=8;preset.maxProjectedPixels=5;
    preset.speedMin=170;preset.speedMax=420;
    preset.lifetime=.62;preset.gravity=260;preset.horizontalDamping=2.3;
    preset.markSizeMin=10;preset.markSizeMax=29;preset.decalChance=.92;
    preset.coneMin=.08;preset.coneMax=.60;
    preset.firstMaterial=0;preset.materialVariants=8;
    vortex::effects::emitImpact(system,event,preset);
}
} // namespace enemies::gore
