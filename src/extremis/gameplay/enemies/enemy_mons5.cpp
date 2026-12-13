#include <vortex/core/frame_sequence.h>
#include <vortex/world/region_actor.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/gameplay/enemies/enemy_navigation.h"
#include "extremis/gameplay/enemies/enemy_profiles.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace enemies {
namespace {
using original::signedPhase;
void pose(game_lab::EnemyRecord& e, bool attack)
{
    // EXE 0xec08 / 0xf0cc: signed angular phase, not a sprite counter.
    const int phase=signedPhase(e.phase);
    const unsigned image=phase<-80 ? 0 : phase<-40 ? 1 : phase<0 ? 2 :
        attack ? (phase<60 ? 6 : phase<120 ? 7 : 8) :
        (phase<120 ? 3 : phase<240 ? 4 : phase<360 ? 3 : phase<400 ? 2 : 1);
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
    const collision::Point p{origins_[i].x+e.x,origins_[i].y+e.y};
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
        if (dying && vortex::stepUntil(e.phase,8)) {
            e.health=0xffff; sounds_.push_back(17);
            effects_.begin({origins_[i].x+e.x,origins_[i].y+e.y},e.elevation&255,
                           camera,baseHeight_,true,bank_);
            spawnEnhancedGore(i,camera);
        }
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
            reaction_=8; sounds_.push_back(9+(attackSound_++&1));
        }
        return true;
    };
    if (e.state==2 && attackStep()) return;

    const bool pursuing=playerLocation &&
        (e.behavior>=3 || playerLocation->sector==e.sector);
    std::optional<collision::Point> destination;
    std::optional<collision::Location> homeLocation;
    if (location && (pursuing || e.behavior)) {
        if (pursuing) destination=waypoint(level,*location,p,*playerLocation,{camera.x,camera.y});
        else {
            const collision::Point home{origins_[i].x+e.homeX,origins_[i].y+e.homeY};
            homeLocation=collision::locate(level,home,e.sector);
            if (homeLocation) destination=waypoint(level,*location,p,*homeLocation,home);
        }
    }
    bool travel=false;
    if (destination) {
        const double dx=destination->x-p.x,dy=destination->y-p.y;
        const bool same=playerLocation && location->sector==playerLocation->sector &&
                        location->polygon==playerLocation->polygon;
        const bool close=std::max(std::abs(dx),std::abs(dy))<100 &&
            (pursuing ? same : (homeLocation && homeLocation->sector==location->sector &&
                               homeLocation->polygon==location->polygon));
        if (close && pursuing && same) {
            // 0xef0a really reads sprite (+0x14), including its signed flag.
            // Preserve that native gate rather than substituting the jump phase.
            const int image=signedPhase(e.sprite);
            if (image<0 || image>=360) {
                if (image>=360) e.sprite=std::uint16_t(image-(image<400?200:240));
                e.state=2; e.sprite=(e.sprite&0x2000)^0x2000;
                if (!attackStep()) {
                    // Landing re-enters navigation immediately in the DOS routine.
                    e.state=2; e.sprite=(e.sprite&0x2000)^0x2000;
                    attackStep();
                }
                return;
            }
        } else if (!close && e.behavior>=1) travel=true;
    }
    if (!travel && !(e.elevation&255)) {
        e.state=6; e.phase=vortex::FrameSequence{32,vortex::Playback::loop}.sample(e.phase+1).frame;
        if (!e.phase) e.sprite^=0x2000;
        e.sprite=std::uint16_t(0x8000|(e.sprite&0x2000)|original::waiting5[e.phase]);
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
