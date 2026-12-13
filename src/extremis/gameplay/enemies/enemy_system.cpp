#include <vortex/world/region_actor.h>
#include <vortex/render/first_person/sprites/actor_poses.h>
#include <vortex/core/frame_sequence.h>
#include <vortex/core/geometry/box_contact.h>
#include <vortex/render/first_person/sprites/billboard_query.h>
#include <cstddef>
#include <functional>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/world/door_control.h"
#include "vortex/core/math/constants.h"
#include "extremis/gameplay/enemies/enemy_profiles.h"
#include "extremis/gameplay/enemies/gore_palette.h"
#include "extremis/gameplay/enemies/enemy_navigation.h"

#include "extremis/world/objet_collision.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

namespace enemies {
namespace {
// Port normalization at the movement reference rate used in EXE 0xe02c.
// DOS animation counters were iteration-based, not an original fixed 18 Hz clock.
constexpr double stepSeconds=1.0/18;
constexpr unsigned waiting[]{4,4,4,4,5,5,5,5,4,4,4,4,5,5,5,5,
                             4,4,4,4,5,5,5,5,5,6,8,8,7,6,5,4};
constexpr unsigned attack[]{5,6,8,8,7,6,5};
constexpr unsigned damage[]{1,1,1,2,5,4};
void frame(game_lab::EnemyRecord& enemy, unsigned image)
{
    enemy.sprite=std::uint16_t(0x8000|(enemy.sprite&0x2000)|image);
}


}
void System::load(const game_lab::Level& level, const std::filesystem::path& directory)
{
    if(level.monsBank<1 || level.monsBank>original::profiles.size())
        throw std::runtime_error("Unsupported monster bank ID");
    const auto& profile=original::profiles[level.monsBank-1];
    auto assets=sprites::loadMonsterBank(directory,level.monsBank,level.palBank);
    auto& bank=assets.images;
    if (bank.images.size() != profile.frames)
        throw std::runtime_error("Invalid native monster action/effect image count");
    std::vector<collision::Point> origins;
    for (const auto& enemy:level.enemies) {
        const auto& sector=level.sectors.at(enemy.sector);
        if ((enemy.sprite&255)>=bank.images.size()) throw std::runtime_error("Invalid monster frame in bank "+std::to_string(level.monsBank));
        origins.push_back({double(sector.gx),double(sector.gy)});
    }
    scene_.objects.reserve(level.enemies.size());
    objectRecords_.reserve(level.enemies.size());

    bank_=level.monsBank; terminalDefeated_=false;
    directionalCycle_ = bank_!=1; // Preserve the established MONS1 presentation.
    baseHeight_=profile.height; speed_=profile.speed; baseElevation_=profile.elevation;
    recoil5_.assign(level.enemies.size(),0);
    records_=level.enemies; origins_=std::move(origins); masks_=std::move(assets.masks);
    doorRequestCandidates_.clear();
    scene_.bank=std::move(bank); accumulator_=0; reaction_=attackSound_=ticks_=0; intervals_.suspend();
    sounds_.clear(); effects_.reset(); gore_.clear();
    goreWorld_=collision::staticWorld(level);
    gore_.configure(gore::particleMaterials());
    rebuildScene();
}
void System::syncGoreSurfaces(const game_lab::Level& level, const std::vector<doors::Door>& doors)
{
    const auto environment=gore::world(level,goreWorld_,&doors);
    gore_.updateSurfaces(environment.attachments());
}
void System::setEnhancedGore(bool enabled)
{
    gore_.setEnabled(enabled);
}
void System::spawnEnhancedGore(std::size_t index, const Camera& camera)
{
    const auto& enemy=records_[index];
    const collision::Point origin{origins_[index].x+enemy.x,origins_[index].y+enemy.y};
    gore_.emissionBatch([&](auto& emitter) {
        gore::emit(emitter,origin,baseElevation_+(enemy.elevation&255),baseHeight_,
                   {camera.x,camera.y},enemy.angle*vortex::math::pi/360.0,bank_,ticks_,index);
    });
}
void System::rebuildScene()
{
    scene_.objects.clear();
    objectRecords_.clear();
    vortex::sprites::appendActorSprites(scene_.bank,records_.size(),[&](std::size_t i)->std::optional<sprites::Instance> {
        const auto& e=records_[i];
        if (e.health==0xffff) return {};
        const auto image=std::size_t(e.sprite&255);
        if (image >= scene_.bank.images.size()) throw std::runtime_error(
            "Invalid monster scene frame: MONS" + std::to_string(bank_) +
            " enemy=" + std::to_string(i) +
            " image=" + std::to_string(image) +
            " total=" + std::to_string(scene_.bank.images.size()) +
            " state=" + std::to_string(e.state) +
            " phase=" + std::to_string(e.phase) +
            " sprite=" + std::to_string(e.sprite));
        return sprites::Instance{origins_[i].x+e.x,origins_[i].y+e.y,baseElevation_+double(e.elevation&255),
                                 baseHeight_,image,(e.sprite&0x2000)!=0};
    },scene_.objects,0,&objectRecords_);
}
void System::update(const game_lab::Level& level, const Camera& camera, const collision::World& walls,
                    player::Vitals& vitals, double seconds, bool active,
                    const std::function<void(double)>& movePlayer,
                    const std::function<void()>& recoilPlayer,
                    const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets)
{
    doorRequestCandidates_.clear();
    if (!active || !vitals.alive() || !std::isfinite(seconds) || seconds<0) {
        intervals_.suspend(); accumulator_=0; return;
    }
    if (!intervals_.beginFrame(true)) return; // Discard modal/focus resume interval.
    vortex::advanceTimedMotion(accumulator_,std::min(seconds,.25),stepSeconds,1e-12,
        [&]{return vitals.alive() && !terminalDefeated_;},
        [&](double interval){if (movePlayer) movePlayer(interval);},
        [&]{step(level,camera,walls,vitals,recoilPlayer,dynamicDoors,objets);});
    rebuildScene(); effects_.compose(camera,scene_.bank);
}
void System::step(const game_lab::Level& level, const Camera& camera, const collision::World& walls,
                  player::Vitals& vitals, const std::function<void()>& recoilPlayer,
                    const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets)
{
    ++ticks_; effects_.step(camera,walls);
    auto environment=gore::world(level,goreWorld_,&dynamicDoors);
    gore_.update(stepSeconds,environment.collision());
    const auto location=collision::locate(level,{camera.x,camera.y},camera.sector);
    const auto visible=doors::connectedSectors(level,camera.sector.value_or(location ? location->sector : level.sectors.size()));
    for (std::size_t i=0;i<records_.size();++i) {
        auto& e=records_[i];
        if (e.health==0xffff) continue;
        if (e.behavior==2 && e.sector<visible.size() && visible[e.sector]) e.behavior=3;
        if (bank_==5) { advance5(i,level,camera,walls,location,dynamicDoors,objets); continue; }
        if (e.state==5) {
            frame(e,(e.phase&1)?9:5);
            if (vortex::stepUntil(e.phase,8)) {
                e.health=0xffff;
                if (bank_==9) terminalDefeated_=true; // EXE 0xe25e: ending, no explosion.
                else {
                    sounds_.push_back(17);
                    effects_.begin({origins_[i].x+e.x,origins_[i].y+e.y},
                        baseElevation_+(e.elevation&255),camera,baseHeight_,true,bank_);
                    spawnEnhancedGore(i,camera);
                }
            }
        } else if (e.state==4 && e.phase<(bank_==6?3u:1u)) {
            ++e.phase; frame(e,(e.phase&1)?9:5);
        }
        else if (e.state==2) {
            if (vortex::stepUntil(e.phase,7)) {
                e.phase=0; e.state=0; advance(i,level,camera,walls,location,dynamicDoors,objets);
            }
            else {
                frame(e,bank_==6?original::attack6[e.phase]:attack[e.phase]);
                const collision::Point p{origins_[i].x+e.x,origins_[i].y+e.y};
                const double dx=camera.x-p.x,dy=camera.y-p.y,d=std::hypot(dx,dy);
                if (e.phase==2 && (bank_!=6 || !reaction_) && location && location->sector==e.sector &&
                    (bank_==6 || d<1e-6 || !collision::rayDistance(walls,p,{dx/d,dy/d},d))) {
                    reaction_=8; sounds_.push_back(9+(attackSound_++&1));
                }
            }
        } else {
            if (e.state==4) { e.state=0; e.phase=0; }
            advance(i,level,camera,walls,location,dynamicDoors,objets);
        }
    }
    // EXE 0x165db..0x166b5: one shared reaction, 2 health units × 8 updates.
    if (reaction_) {
        if (recoilPlayer) {
            rebuildScene(); // Enemy collision boxes must use this tick's positions.
            recoilPlayer();
        }
        vitals.applyDamage(2); --reaction_;
    }
}
void System::advance(std::size_t i, const game_lab::Level& level, const Camera& camera,
                     const collision::World& walls, std::optional<collision::Location> playerLocation,
                     const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets)
{
    auto& e=records_[i];
    const collision::Point p{origins_[i].x+e.x,origins_[i].y+e.y};
    if (bank_==6) {
        // EXE 0xe90b..0xe9f0: stationary, same-sector Chebyshev proximity.
        if (playerLocation && playerLocation->sector==e.sector &&
            std::max(std::abs(camera.x-p.x),std::abs(camera.y-p.y))<original::profiles[5].reach) {
            e.state=2; e.phase=1; frame(e,original::attack6[1]);
        } else {
            e.state=6; e.phase=vortex::FrameSequence{32,vortex::Playback::loop}.sample(e.phase+1).frame; frame(e,original::waiting6[e.phase]);
        }
        return;
    }
    auto location=collision::locate(level,p,e.sector);
    if (!location) return;
    e.polygon=std::uint16_t(location->polygon);
    std::optional<collision::Point> destination;
    const bool pursuing=playerLocation &&
        (e.behavior>=3 || (e.behavior==1 && location->sector==playerLocation->sector));
    if (pursuing)
        destination=waypoint(level,*location,p,*playerLocation,{camera.x,camera.y});
    else if (e.behavior>=1) {
        const collision::Point home{origins_[i].x+e.homeX,origins_[i].y+e.homeY};
        const auto homeLocation=collision::locate(level,home,location->sector);
        if (homeLocation) destination=waypoint(level,*location,p,*homeLocation,home);
    }
    if (!destination) { e.state=6; e.phase=vortex::FrameSequence{32,vortex::Playback::loop}.sample(e.phase+1).frame; frame(e,waiting[e.phase]); return; }
    const double dx=destination->x-p.x,dy=destination->y-p.y;
    const bool samePlayerPolygon=playerLocation && location->sector==playerLocation->sector &&
                                 location->polygon==playerLocation->polygon;
    const double distance=std::hypot(camera.x-p.x,camera.y-p.y);
    if (samePlayerPolygon && pursuing && std::abs(camera.x-p.x)<100 && std::abs(camera.y-p.y)<100 &&
        (distance<1e-6 || !collision::rayDistance(walls,p,{(camera.x-p.x)/distance,(camera.y-p.y)/distance},distance))) {
        e.state=2; e.phase=1; e.sprite^=0x2000; frame(e,attack[1]); return;
    }
    if (!pursuing && std::max(std::abs(dx),std::abs(dy))<50) {
        e.state=6; e.phase=vortex::FrameSequence{32,vortex::Playback::loop}.sample(e.phase+1).frame;
        if (!e.phase) e.sprite^=0x2000;
        frame(e,waiting[e.phase]); return;
    }
    const bool connectionMode=e.behavior>=3 && playerLocation && e.sector!=playerLocation->sector;
    // MONS1 keeps forward-only playback. The other walking banks use the
    // direction-dependent cycle of EXE 0xe696, including blocked attempts.
    vortex::MovementCycle walk{vortex::PhaseTrigger::attempt,0,5};
    if (directionalCycle_) walk.viewAngle=camera.angle;
    walk.mirror=vortex::MirrorOnWrap::forward;
    move(i,level,{speed_,destination,true,walk},walls,connectionMode,dynamicDoors,objets);
}
void System::move(std::size_t i,const game_lab::Level& level,const vortex::RegionActorOrder& order,
                  const collision::World& walls,bool connectionMode,
                  const std::vector<doors::Door>& dynamicDoors,const sprites::Scene* objets)
{
    auto& e=records_[i];
    const bool jump=bank_==5;
    const int phase=jump ? original::signedPhase(e.phase)
                         : (e.state==0 && e.phase<5 ? e.phase : 0);
    vortex::RegionActorPose pose{{origins_[i].x+e.x,origins_[i].y+e.y},
                                  e.sector,e.polygon,e.angle,phase,(e.sprite&0x2000)!=0};
    const collision::Settings settings;
    const vortex::RegionActorMotion motion{walls,settings.slide(),720,
        jump ? vortex::PoseSampling::roundedBeforeLookup : vortex::PoseSampling::roundedLocalOnCommit};
    const doors::EnemyClearance portals{level,dynamicDoors,e.sector,pose.position,connectionMode};
    const auto result=motion.advance(pose,order,
        [&](auto position,std::size_t sector)->std::optional<vortex::ActorRegion> {
            const auto location=collision::locate(level,position,unsigned(sector));
            if (!location) return {};
            const auto& s=level.sectors[location->sector];
            return vortex::ActorRegion{location->sector,location->polygon,{double(s.gx),double(s.gy)}};
        },[jump](double arc) {
            // MONS5 truncates its half-turn and does not use the walking gate.
            const double half=jump ? std::floor(arc/2) : arc*.5;
            return vortex::ActorTurn{arc>1e-6 ? std::max(4.,half) : 0.,jump || arc<180};
        },portals,[&](auto position,std::size_t sector,unsigned& heading) {
            auto record=e;
            record.angle=std::uint16_t(heading);
            position=collision::constrainEnemyObjets(level,unsigned(sector),record,position,objets);
            heading=record.angle;
            return position;
        },[&](const auto& attempt) {
            if (!connectionMode || *order.distance<=0) return;
            auto record=e;
            record.angle=std::uint16_t(attempt.heading);
            doorRequestCandidates_.push_back({record,*order.distance});
        });
    e.angle=std::uint16_t(pose.heading);
    if (result.motion.committed) {
        const auto& s=level.sectors[pose.sector];
        e.sector=std::uint16_t(pose.sector);
        e.polygon=std::uint16_t(pose.polygon);
        origins_[i]={double(s.gx),double(s.gy)};
        e.x=std::uint16_t(int(pose.position.x-s.gx));
        e.y=std::uint16_t(int(pose.position.y-s.gy));
    }
    if (result.advanced) {
        e.phase=std::uint16_t(pose.phase);
        e.sprite=std::uint16_t(pose.mirrored ? 0x2000 : 0);
        e.state=0;
        if (!jump) frame(e,e.phase);
    }
}
std::optional<ShotHit> System::trace(const Camera& view, collision::Point origin,
                                    collision::Point direction, double range) const
{
    const auto hit=vortex::sprites::nearestBillboard(scene_.objects,scene_.bank,origin,direction,
        {std::cos(view.angle),std::sin(view.angle)},view.viewHeight(),range,
        [&](const auto& object,const auto& image,const auto& sample) {
            const auto [column,row]=sample.maskCell(image,8,8);
            return !(masks_.at(object.image)[row]&(1u<<column)); // SPT bit 1 means MISS.
        });
    if (!hit) return {};
    return ShotHit{objectRecords_[hit->instance],hit->hit.distance};
}
void System::hit(std::size_t index, unsigned weapon, double angle,
                 std::optional<vortex::effects::Vec3> impact)
{
    if (index>=records_.size() || weapon>=6 || !std::isfinite(angle)) return;
    auto& e=records_[index];
    if (e.health==0xffff) return;
    sounds_.push_back(16);
    if (e.state==5) return;
    e.angle=std::uint16_t((vortex::quantizedHeading(angle,720)+360)%720);
    // MONS5 0xeaa9: (weapon descriptor +30 - 2)*10. The port retains the
    // impacting weapon; DOS rereads the selected weapon during hurt/death.
    if (bank_==5) recoil5_[index]=damage[weapon]>2 ? (damage[weapon]-2)*10 : 0;
    // Visual-only damage response, separate from the native DOS hit state.
    // The bullet provides a world-space point; synthetic callers fall back to
    // the enemy's approximate centre without changing gameplay semantics.
    gore_.emissionBatch([&](auto& emitter) {
        const vortex::effects::Vec3 point=impact.value_or(vortex::effects::Vec3{
            origins_[index].x+e.x,origins_[index].y+e.y,
            baseElevation_+(e.elevation&255)+baseHeight_*.50});
        gore::emitHit(emitter,point,angle,damage[weapon],e.health,
            std::max<unsigned>(e.health,damage[weapon]),bank_,ticks_,index);
    });
    e.phase=0; e.health=std::uint16_t(std::max(0,int(e.health)-int(damage[weapon])));
    e.state=e.health?4:5; frame(e,5);
    if (e.behavior==2) e.behavior=3;
    rebuildScene();
}
void System::constrainPlayer(const game_lab::Level& level, const Camera& before, Camera& after,
                              const collision::World& walls) const
{
    const auto location=collision::locate(level,{before.x,before.y});
    if (!location) return;
    // EXE 0x11029..0x11173: same-sector boxes with half-extent 100.
    // Dying bodies remain in the scene until the removed sentinel.
    const collision::Settings settings;
    const auto corrected=vortex::resolveActorBoxes(walls,{before.x,before.y},{after.x,after.y},
        settings.slide(),scene_.objects.size(),vortex::BoxBoundary::closed,
        [&](std::size_t i)->std::optional<vortex::BoxBounds> {
            if (records_[objectRecords_[i]].sector!=location->sector) return {};
            const auto& object=scene_.objects[i];
            return vortex::BoxBounds{{object.x-100,object.y-100},{object.x+100,object.y+100}};
        });
    after.x=corrected.x; after.y=corrected.y;
}
bool System::blocksInterface(const game_lab::Level& level, const Camera& camera,
                             const std::vector<doors::Door>& dynamicDoors) const
{
    const auto location=collision::locate(level,{camera.x,camera.y},camera.sector);
    const auto visible=doors::connectedSectors(level,camera.sector.value_or(location ? location->sector : level.sectors.size()));
    for (const auto& e:records_) {
        if (e.health==0xffff || e.sector>=level.sectors.size()) continue;
        if (visible[e.sector]) return true;
    }
    return false;
}
std::vector<unsigned> System::takeSounds()
{
    // EXE0x13103 marks one pending byte per sound ID: same-frame calls coalesce.
    std::vector<unsigned> result;
    for (auto id:sounds_) if (std::find(result.begin(),result.end(),id)==result.end()) result.push_back(id);
    sounds_.clear(); return result;
}
} // namespace enemies

namespace enemies {
bool System::terminalDefeated() const
{
    return terminalDefeated_;
}

void System::clearPlayerImpact()
{
    reaction_=0;
}

bool System::reacting() const
{
    return reaction_ != 0;
}

unsigned System::simulationTicks() const
{
    return ticks_;
}

const DeathEffects& System::effects() const
{
    return effects_;
}

const sprites::Scene& System::scene() const
{
    return scene_;
}

const std::vector<game_lab::EnemyRecord>& System::records() const
{
    return records_;
}
} // namespace enemies
