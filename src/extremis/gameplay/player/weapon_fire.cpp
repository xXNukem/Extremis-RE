#include "extremis/gameplay/player/weapon_fire.h"

#include "extremis/world/pit_clock.h"
#include "extremis/diagnostics/shot_trace.h"
#include "extremis/gameplay/player/weapon_definitions.h"
#include "extremis/resources/spr_format.h"
#include "extremis/gameplay/enemies/enemy_system.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace player {
namespace trace = extremis::shot_trace;
namespace {
// Port reference cadence. The original loop does not establish a fixed wall-clock period.
constexpr double shotStep=1.0/60;
constexpr double maxShotElapsed=8*shotStep;
constexpr double timeEpsilon=1e-12;
constexpr double halfSecond=80.0*extremis::pit::divisor/extremis::pit::inputHz; // EXE PIT divisor and 80 IRQ window.
}

// [1424] samples before the current update and resets the frame count to ONE.
WeaponFire::WeaponFire() : updates_(halfSecond,1) {}

void WeaponFire::loadGraphics(const std::filesystem::path& directory, unsigned paletteBank)
{
    const auto palette=wall_textures::loadPalette(directory/("PAL"+std::to_string(paletteBank)+".PAL"));
    sprites::Bank bank;
    for (unsigned weapon=0;weapon<6;++weapon) {
        const auto source=spr_format::load(directory/("BALLE"+std::to_string(weapon)+".SPR"));
        if (source.size()!=(weapon==5?6u:4u)) throw std::runtime_error("Unexpected original BALLE bank");
        bank.appendIndexed(source,[&](const auto& s,auto i) {
            const auto& f=weaponDefinitions[weapon].frames[i];
            // DOS scales using descriptor dimensions, which differ from BALLE3[0].
            return vortex::sprites::IndexedImageSource{{s.indices.data(),s.indices.size(),s.width,s.height},
                                                      f.anchorX,f.anchorY,f.width,f.height};
        },&palette);
    }
    scene_.bank=std::move(bank); scene_.objects.reserve(20);
}

std::size_t WeaponFire::activeProjectiles() const
{
    return projectiles_.size();
}

FireResult WeaponFire::attempt(const Camera& camera, Inventory& inventory)
{
    if (inventory.ammunition()<=0) return FireResult::Empty;
    const auto& d=weaponDefinitions[weapon_];
    const unsigned phase=(phase_+1)&3;
    // Project the center of the ORIGINAL ARME[2] firing layer back into world
    // coordinates at the first native projectile step. No guessed world offset.
    constexpr std::array<std::array<int,2>,6> flashSizes{{{14,11},{13,12},{13,13},{14,21},{28,18},{15,25}}};
    const unsigned barrel=phase==3?1:phase;
    const auto offset=d.muzzle[d.alternating?barrel:0];
    const double muzzleX=d.gunX+offset[0]+flashSizes[weapon_][0]*0.5;
    const double muzzleY=d.gunY+5+offset[1]+flashSizes[weapon_][1]*0.5;
    const double focal=160/std::tan(Camera::horizontalFov*.5);
    // Port aiming convention: impacts stay on the optical axis. The ARME
    // offsets affect only the initial sprite, not the physical launch.
    const auto visual=vortex::sprites::unprojectOffset({muzzleX,muzzleY},{160,75},d.speed,focal);
    const auto slot=projectiles_.launch({{camera.x,camera.y,camera.viewHeight()},camera.angle,
                                         double(d.speed),unsigned(d.stages.size()-1),0,weapon_,visual});
    if (!slot) return FireResult::Full;
    inventory.consumeShot();
    phase_=phase;
    trace::event("create", "slot=%td weapon=%u x=%.6f y=%.6f angle=%.6f",
                 std::ptrdiff_t(*slot),weapon_,camera.x,camera.y,camera.angle);
    flashTime_=shotStep;
    return FireResult::Fired;
}

namespace {
using namespace vortex::effects;

// BALLE frame selection, enemy consequences and the optional port trace.
// Vortex owns contact ordering, phase progression and complete sprite poses.
struct ShotRules : RayPolicy {
    const Camera& camera;
    enemies::System* enemies;

    std::optional<RayTarget> target(const RayProjectile& p,vortex::Point origin,
                                    vortex::Point direction,double range) const {
        if (!enemies) return {};
        auto view=camera;
        view.postureHeight=p.z;
        view.bobPhase=0;
        const auto hit=enemies->trace(view,origin,direction,range);
        if (!hit) return {};
        return RayTarget{hit->enemy,hit->distance};
    }
    ProjectileImage image(const RayProjectile& p) const {
        const auto& d=weaponDefinitions[p.style];
        const unsigned frame=d.stages[p.phase];
        return {p.style*4+frame,double(d.frames[frame].worldHeight)};
    }
    void impact(std::size_t slot,const RayProjectile& p,const RayContact& hit) const {
        if (hit.surface!=RaySurface::target) return;
        const auto index=hit.target;
        const unsigned before=trace::mode ? enemies->records()[index].health : 0;
        enemies->hit(index,p.style,p.angle,Vec3{p.x,p.y,p.z});
        if (trace::mode)
            trace::event("damage", "slot=%td enemy=%zu before=%u after=%u",
                         std::ptrdiff_t(slot),index,before,unsigned(enemies->records()[index].health));
    }
    void sampled(std::size_t slot,const RayProjectile& p,double forward) const {
        if (!trace::mode) return;
        if (p.phase==1)
            trace::event("impact", "slot=%td target=%s x=%.6f y=%.6f", std::ptrdiff_t(slot),
                         p.contact->surface==RaySurface::target?"enemy":
                         p.contact->surface==RaySurface::leaf?"door":"wall",p.x,p.y);
        trace::event("step", "slot=%td state=%u phase=%u x=%.6f y=%.6f traveled=%.6f forward=%.6f",
                     std::ptrdiff_t(slot),p.contact?2u:1u,p.phase,p.x,p.y,p.traveled,forward);
    }
    void published(std::size_t slot,const RayProjectile& p,const sprites::Instance& pose) const {
        trace::event("sprite", "slot=%td state=%u phase=%u image=%u x=%.6f y=%.6f height=%.6f",
                     std::ptrdiff_t(slot),p.contact?2u:1u,p.phase,unsigned(pose.image),pose.x,pose.y,pose.z);
    }
    void retired(std::size_t slot,RayExit reason) const {
        trace::event("remove", "slot=%td reason=%s",std::ptrdiff_t(slot),
            reason==RayExit::outsideWidth?"horizontal_cull":
            reason==RayExit::outsideRange?"forward_or_range":"last_phase_queued");
    }
};
}

FireResult WeaponFire::update(const Camera& camera, const collision::World& walls, Inventory& inventory,
                             FireTrigger trigger, bool active, double seconds, enemies::System* enemies,
                             const collision::World& doorLeaves)
{
    if (!active || !std::isfinite(seconds) || seconds<0 ||
        !std::isfinite(camera.x) || !std::isfinite(camera.y) || !std::isfinite(camera.angle)) {
        action_.suspend();
        intervals_.suspend();
        return FireResult::None;
    }
    if (inventory.weapon()>=weaponDefinitions.size()) return FireResult::None;
    if (weapon_!=inventory.weapon()) {
        weapon_=inventory.weapon();
        action_.cancelDelay();
        // A held automatic trigger can still have a pending press in ButtonRepeat.
        if (!weaponDefinitions[weapon_].automatic) action_.suspend();
        repeatSeconds_=0;
        phase_=0;
        flashTime_=0;
    }
    const double elapsed=intervals_.beginFrame(true) ? seconds : 0;
    if (const auto count=updates_.record(elapsed)) rate_=std::max(9u,*count*2);
    // Keep trigger gating in ButtonRepeat. Automatic delays use active seconds,
    // including the fractional overshoot of a continuous, on-time burst.
    const double previousDelay=repeatSeconds_;
    repeatSeconds_=std::max(0.,previousDelay-elapsed);
    const double shotElapsed=std::min(elapsed,maxShotElapsed);
    flashTime_=std::max(0.0,flashTime_-shotElapsed);
    // EXE 0x17d1d..0x17d5c: signed-word domain and offscreen retirement.
    const RayScene world{&walls,&doorLeaves,vortex::Point{camera.x,camera.y},collision::Settings{}.skin,
                         32767,vortex::sprites::BillboardWindow{camera.renderPose(),320,200,50,32768}};
    FireResult result=FireResult::None;
    projectiles_.update(shotElapsed,shotStep,timeEpsilon/shotStep,world,scene_.objects,
                        ShotRules{{},camera,enemies},[&] {
        // Trigger and cooldown run once per gameplay update, after due sweeps.
        const auto& d=weaponDefinitions[weapon_];
        using vortex::input::RepeatMode;
        action_.submit(trigger,d.automatic ? RepeatMode::held : RepeatMode::press,[&]() -> std::optional<unsigned> {
            if (repeatSeconds_>timeEpsilon) return {};
            result=attempt(camera,inventory);
            if (result==FireResult::Full) return {};
            if (result!=FireResult::Fired) return 0u;
            if (!d.automatic) return d.wait*rate_/18+1;
            // Port calibration from the high-rate limit of the DOS expression.
            // Never queue missed shots after a stall or credit time spent idle.
            const double period=d.wait/18.;
            const bool continuous=previousDelay>timeEpsilon && trigger.held && !trigger.pressed;
            // A 30 Hz frame can span 34 whole SDL milliseconds, more than
            // half a period at 18 shots/s. Preserve that quantization error
            // even across alternating short and long updates.
            constexpr double frameAt30Hz=34./1000;
            const double late=std::max(0.,elapsed-previousDelay);
            const bool onTime=elapsed<period && late<std::max(period*.5,frameAt30Hz);
            repeatSeconds_=period-(continuous && onTime ? late : 0.);
            return 0u;
        });
    });
    return result;
}
bool WeaponFire::firing() const
{
    return flashTime_>timeEpsilon;
}

unsigned WeaponFire::barrelPhase() const
{
    return phase_;
}

unsigned WeaponFire::estimatedRate() const
{
    return rate_;
}

unsigned WeaponFire::cooldown() const
{
    return action_.remaining();
}

const sprites::Scene& WeaponFire::scene() const
{
    return scene_;
}
} // namespace player
