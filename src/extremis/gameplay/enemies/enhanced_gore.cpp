#include "extremis/gameplay/enemies/enhanced_gore.h"
#include "vortex/effects/impact_response.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace enemies::gore {
namespace {
constexpr double ceiling = 256.0;
struct Candidate {
    double time = 2.0;
    vortex::effects::Impact impact{};
};
void consider(Candidate& best, double time, vortex::effects::Impact impact)
{
    if (time >= 0.0 && time <= 1.0 && time < best.time) {
        best.time=time;best.impact=impact;
    }
}
}

std::optional<vortex::effects::Impact> trace(void* context,
    vortex::effects::Vec3 from, vortex::effects::Vec3 to)
{
    const auto* env=static_cast<const Environment*>(context);
    if (!env || !env->level || !env->walls) return {};
    const double dx=to.x-from.x,dy=to.y-from.y,dz=to.z-from.z;
    Candidate best;
    const auto horizontal=[&](double z,vortex::effects::Surface surface,double nz) {
        if (std::abs(dz)<1e-12) return;
        const double t=(z-from.z)/dz;
        if (!(t>=0 && t<=1) || t>=best.time) return;
        const collision::Point p{from.x+dx*t,from.y+dy*t};
        if (!collision::locate(*env->level,p)) return;
        consider(best,t,{{p.x,p.y,z},{0,0,nz},0,surface});
    };
    if (from.z>0 && to.z<=0) horizontal(0,vortex::effects::Surface::Floor,1);
    if (from.z<ceiling && to.z>=ceiling) horizontal(ceiling,vortex::effects::Surface::Ceiling,-1);
    if (dx*dx+dy*dy>1e-16) {
        const collision::Point start{from.x,from.y},direction{dx,dy};
        for (std::size_t i=0;i<env->walls->size();++i) {
            const auto& segment=(*env->walls)[i];
            const auto t=collision::rayDistance(segment,start,direction,best.time);
            if (!t || *t>=best.time) continue;
            const double z=from.z+dz*(*t);
            if (z<0 || z>ceiling) continue;
            const double ex=segment.b.x-segment.a.x,ey=segment.b.y-segment.a.y;
            const double extent=std::hypot(ex,ey);
            if (extent<1e-9) continue;
            double nx=-ey/extent,ny=ex/extent;
            if (nx*dx+ny*dy>0) {nx=-nx;ny=-ny;}
            consider(best,*t,{{from.x+dx*(*t),from.y+dy*(*t),z},
                              {nx,ny,0},static_cast<std::uint32_t>(i),vortex::effects::Surface::Wall});
        }
    }
    // Moving leaves are NOT part of the static wall list. Trace against their
    // currently visible faces and store a stable attachment ID + rest position.
    if (env->movingDoors && dx*dx+dy*dy>1e-16) {
        for (std::size_t doorIndex=0;doorIndex<env->movingDoors->size();++doorIndex) {
            const auto& door=(*env->movingDoors)[doorIndex];
            if (door.stateIndex>=env->level->connectionStates.size()) continue;
            const double fraction=std::min<unsigned>(doors::dos::phase(
                env->level->connectionStates[door.stateIndex]),60u)/60.0;
            for (unsigned faceIndex=0;faceIndex<2;++faceIndex) {
                const auto& closed=door.faces[faceIndex];
                const auto moving=doors::visibleFace(*env->level,door,closed);
                if (!moving) continue;
                const double ex=moving->b.x-moving->a.x,ey=moving->b.y-moving->a.y;
                const double length=std::hypot(ex,ey);
                if (length<1e-9) continue;
                // The two opposed faces are one-sided, like the world renderer.
                if (ex*(from.y-moving->a.y)-ey*(from.x-moving->a.x)>=-1e-8) continue;
                const auto t=collision::rayDistance({moving->a,moving->b},
                    {from.x,from.y},{dx,dy},best.time);
                if (!t || *t>=best.time) continue;
                const double z=from.z+dz*(*t);
                if (z<0 || z>ceiling) continue;
                const vortex::effects::Vec3 point{from.x+dx*(*t),from.y+dy*(*t),z};
                const auto shift=vortex::effects::Vec3{
                    (closed.b.x-closed.a.x)*fraction,(closed.b.y-closed.a.y)*fraction,0};
                const auto rest=vortex::effects::Vec3{point.x-shift.x,point.y-shift.y,z};
                const std::uint32_t faceId=static_cast<std::uint32_t>(doorIndex*2+faceIndex);
                if (doorIndex*2+faceIndex>0xffffffffu) continue;
                vortex::effects::Impact impact{point,{ey/length,-ex/length,0},faceId,
                    vortex::effects::Surface::Wall,true,rest};
                consider(best,*t,impact);
            }
        }
    }
    if (best.time>1) return {};
    return best.impact;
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
    const double ex=closed.b.x-closed.a.x,ey=closed.b.y-closed.a.y;
    const double squared=ex*ex+ey*ey;
    if (squared<1e-12) return {};
    const unsigned phase=doors::dos::phase(env->level->connectionStates[door.stateIndex]);
    const double fraction=std::min(phase,60u)/60.0;
    const vortex::effects::Vec3 point{restPoint.x+ex*fraction,
        restPoint.y+ey*fraction,restPoint.z};
    const double along=((point.x-closed.a.x)*ex+(point.y-closed.a.y)*ey)/squared;
    // A sliding mark disappears only after it moves behind the jamb. It is
    // not erased: closing the door reveals it again at its attached location.
    const bool visible=phase<60 && along>=fraction-1e-6 && along<=1.0+1e-6;
    const double length=std::sqrt(squared);
    return vortex::effects::SurfacePose{point,{ey/length,-ex/length,0},visible};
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
