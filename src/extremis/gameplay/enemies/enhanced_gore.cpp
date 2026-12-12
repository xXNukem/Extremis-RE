#include <vortex/effects/surface_query.h>
#include "extremis/gameplay/enemies/enhanced_gore.h"
#include "vortex/effects/impact_response.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace enemies::gore {
namespace {
constexpr double ceiling = 256.0;
vortex::effects::LeafTravel leafTravel(std::uint16_t state) {
    return {doors::visibleFraction(state),std::min<unsigned>(doors::dos::phase(state),60)/60.0};
}

}

std::optional<vortex::effects::Impact> trace(void* context,
    vortex::effects::Vec3 from, vortex::effects::Vec3 to)
{
    const auto* env=static_cast<const Environment*>(context);
    if (!env || !env->level || !env->walls) return {};
    return vortex::effects::traceOpeningWorld(from,to,0,ceiling,*env->walls,env->movingDoors,
        [&](auto point){return collision::locate(*env->level,point).has_value();},
        [&](const auto& door)->std::optional<vortex::effects::LeafTravel> {
            if (door.stateIndex>=env->level->connectionStates.size()) return {};
            return leafTravel(env->level->connectionStates[door.stateIndex]);
        },[](std::size_t door,std::size_t face)->std::optional<std::uint32_t> {
            if (door>(UINT32_MAX-face)/2) return {};
            return std::uint32_t(2*door+face);
        });
}

std::optional<vortex::effects::SurfacePose> resolveDoor(const void* context,
    std::uint32_t faceId, vortex::effects::Vec3 restPoint)
{
    const auto* env=static_cast<const DoorEnvironment*>(context);
    if (!env || !env->level || !env->doors ||
        faceId/2>=env->doors->size()) return {};
    const auto& door=(*env->doors)[faceId/2];
    if (door.stateIndex>=env->level->connectionStates.size()) return {};
    const auto& closed=door.faces[faceId%2];
    return vortex::effects::openingMarkPose(restPoint,{closed.a,closed.b},
                                            leafTravel(env->level->connectionStates[door.stateIndex]));
}

void emit(vortex::effects::System& system, collision::Point origin,
    double elevation, double height, collision::Point player,
    double enemyAngle, unsigned bank, unsigned tick, std::size_t enemyIndex)
{
    // One world-space emission point: the geometric centre of the dying actor.
    // All trajectories originate here, and marks appear ONLY after a collision.
    const double z=std::clamp(elevation+height*.50,14.0,242.0);
    double dx=origin.x-player.x,dy=origin.y-player.y;
    const double distance=std::hypot(dx,dy);
    if (distance>1e-5) {dx/=distance;dy/=distance;}
    else {dx=std::cos(enemyAngle);dy=std::sin(enemyAngle);}
    const std::uint32_t seed=0x9e3779b9u*std::uint32_t(enemyIndex+1) ^
        0x85ebca6bu*std::uint32_t(tick+1) ^
        (std::uint32_t(std::lround(origin.x))<<13) ^
        std::uint32_t(std::lround(origin.y)) ^ std::uint32_t(bank*97);

    vortex::effects::Burst slime;
    slime.origin={origin.x,origin.y,z};
    // Main spray is partly camera-facing so it reads on screen immediately.
    slime.direction={-dx,-dy,.35};
    slime.count=46;slime.coneRadians=1.05;
    slime.speedMin=520;slime.speedMax=930;
    slime.lifetime=1.10;slime.gravity=230;
    slime.markSizeMin=28;slime.markSizeMax=78;
    slime.decalChance=.94;slime.material=0;slime.materialVariants=8;slime.seed=seed|1u;
    system.emit(slime);

    // Separate jets break the symmetry without spraying in a 360° wall ring.
    slime.direction={dx*.32-dy*.95,dy*.32+dx*.95,.34};
    slime.count=18;slime.coneRadians=.82;
    slime.speedMin=720;slime.speedMax=1260;
    slime.lifetime=.86;slime.gravity=240;
    slime.markSizeMin=12;slime.markSizeMax=41;
    slime.decalChance=.92;slime.material=0;slime.materialVariants=8;
    slime.seed=(seed^0x6a09e667u)|1u;
    system.emit(slime);

    slime.direction={dx*.78+dy*.40,dy*.78-dx*.40,.48};
    slime.count=12;slime.coneRadians=1.05;
    slime.speedMin=650;slime.speedMax=1130;
    slime.lifetime=.94;slime.gravity=210;
    slime.markSizeMin=13;slime.markSizeMax=49;
    slime.decalChance=.87;slime.material=0;slime.materialVariants=8;
    slime.seed=(seed^0xbb67ae85u)|1u;
    system.emit(slime);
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
