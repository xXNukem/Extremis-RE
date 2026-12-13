#include "extremis/gameplay/enemies/enemy_navigation.h"
#include "extremis/gameplay/enemies/enemy_profiles.h"
#include "extremis/gameplay/enemies/enemy_system.h"

#include <vortex/core/frame_sequence.h>
#include <vortex/world/region_actor.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <vector>

namespace enemies {
namespace {
using original::signedPhase;
// EXE 0xec08 / 0xf0cc. Both animations share the negative angular phases.
unsigned poseImage(int phase, bool attack)
{
    if (phase < -80) return 0;
    if (phase < -40) return 1;
    if (phase < 0) return 2;
    if (attack) {
        if (phase < 60) return 6;
        return phase < 120 ? 7 : 8;
    }
    if (phase < 120) return 3;
    if (phase < 240) return 4;
    if (phase < 360) return 3;
    return phase < 400 ? 2 : 1;
}

void pose(game_lab::EnemyRecord& e, bool attack)
{
    const int phase = signedPhase(e.phase);
    const unsigned image = poseImage(phase, attack);
    e.sprite=std::uint16_t(0x8000|(e.sprite&0x2000)|image);
    const int angle=std::clamp(phase,0,360);
    constexpr vortex::FrameSequence jump{std::size(original::elevation5),vortex::Playback::reflect};
    e.elevation=std::uint16_t((e.elevation&0xff00)|original::elevation5[jump.sample(angle).frame]);
}
}
void System::advance5(std::size_t i, const game_lab::Level& level, const Camera& camera,
                      const collision::World& walls, std::optional<collision::Location> playerLocation,
                      const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets)
{
    auto& e=records_[i];
    const auto p = position(i);
    const auto location=collision::locate(level,p,e.sector);
    e.polygon=location ? std::uint16_t(location->polygon) : 0xffff;
    // EXE 0xf1bd: the high byte is an invalid-polygon timeout, not altitude.
    const unsigned missing=location ? 0 : (e.elevation>>8)+1;
    e.elevation=std::uint16_t((e.elevation&255)|(missing<<8));
    if (missing>=100) { e.health=0xffff; return; }
    // EXE 0xea34..0xebcc: interrupt the jump, halve height, then land on recovery.
    if (e.state==4 && e.phase>=1) {
        e.state=0; e.phase=0; e.elevation&=0xff00;
    } else if (e.state==4 || e.state==5) {
        const bool dying=e.state==5;
        if (!dying) ++e.phase;
        e.sprite=std::uint16_t(0x8000|(dying ? 0 : e.sprite&0x2000)|((e.phase&1)?9:5));
        e.elevation=std::uint16_t((e.elevation&255)/2);
        if (e.behavior) move(i,level,{-double(recoil5_[i])},walls,false,dynamicDoors,objets);
        if (dying && vortex::stepUntil(e.phase, 8)) finishDeath(i, camera);
        return;
    }
    const auto attackStep=[&]() {
        // 0xebdb..0xed0c: no horizontal travel during the attack.
        const int phase=signedPhase(e.phase)+40;
        e.phase=std::uint16_t(phase);
        if (phase>=360) {
            e.state=e.phase=std::uint16_t(-60); // Native landing sentinel.
            e.elevation&=0xff00;
            return false;
        }
        pose(e,true);
        if (phase>60 && playerLocation && playerLocation->sector==e.sector) {
            startReaction();
        }
        return true;
    };
    if (e.state==2 && attackStep()) return;

    const bool pursuing = playerLocation && (e.behavior >= 3 || playerLocation->sector == e.sector);
    std::optional<collision::Point> destination;
    auto target = playerLocation;
    if (location && pursuing) {
        destination = waypoint(level, *location, p, *target, {camera.x, camera.y});
    } else if (location && e.behavior) {
        const collision::Point home{origins_[i].x + e.homeX, origins_[i].y + e.homeY};
        target = collision::locate(level, home, e.sector);
        if (target) destination = waypoint(level, *location, p, *target, home);
    }

    bool travel = false;
    if (destination) {
        const double distance = std::max(std::abs(destination->x - p.x), std::abs(destination->y - p.y));
        const bool close = distance < 100 && samePolygon(*location, *target);
        travel = !close && e.behavior >= 1;
        // 0xef0a reads the signed sprite word (+0x14), including its flags.
        const int image = signedPhase(e.sprite);
        if (close && pursuing && (image < 0 || image >= 360)) {
            if (image >= 360) e.sprite = std::uint16_t(image - (image < 400 ? 200 : 240));
            const auto beginAttack = [&] {
                e.state = 2;
                e.sprite = (e.sprite & 0x2000) ^ 0x2000;
                return attackStep();
            };
            // Landing re-enters navigation immediately in the DOS routine.
            if (!beginAttack()) beginAttack();
            return;
        }
    }
    if (!travel && !(e.elevation&255)) {
        waitFrame(e, true);
        return;
    }
    // 0xf062..0xf156 advances in flight even on a veto or without a target.
    vortex::RegionActorOrder order{};
    order.cycle={vortex::PhaseTrigger::tick,-120,440,40,camera.angle,vortex::MirrorOnWrap::both};
    const bool connectionMode=travel && e.behavior>=3 && playerLocation && e.sector!=playerLocation->sector;
    if (travel) {
        const int phase=signedPhase(e.phase);
        order.distance=phase>=0 && phase<360 ? speed_ : speed_/2;
        order.target=destination;
        order.allowCross=connectionMode || (e.behavior>=3 && !playerLocation);
    }
    move(i,level,order,walls,connectionMode,dynamicDoors,objets);
    pose(e,false);
}
} // namespace enemies
