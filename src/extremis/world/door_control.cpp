#include "extremis/world/door_control.h"
#include "extremis/world/original_angle_tables.h"
#include <vortex/core/math/heading.h>
#include <vortex/world/opening_passages.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace {
// 0x3ee8 and 0x1117a use 720 headings, the recovered first-octant table
// and Q14 rotation. 0x107db..0x10a4a select the connection clearances.
constexpr vortex::TabulatedPassages<16384, detector::cosine.size(), detector::arctangent.size()> passages{
    doors::dos::phases,{300,180,200,80,10,2,80,30},detector::cosine,detector::arctangent};

// Unpaired and unknown records remain ordinary open connections.
struct Paired {
    const std::vector<doors::Door>& doors;
    bool operator()(std::size_t id) const {
        return std::any_of(doors.begin(),doors.end(),[&](const auto& door){return door.stateIndex==id;});
    }
};

std::optional<vortex::OpeningPortal> portal(const game_lab::Level& level,
        const game_lab::Sector& sector,std::size_t edge)
{
    if (edge>=sector.walls.size()) return {};
    const auto& wall=sector.walls[edge];
    if (!wall.verticesInRange(sector.vertices.size())) return {};
    const auto a=sector.vertices[wall.vertexA],b=sector.vertices[wall.vertexB];
    vortex::OpeningPortal face{{double(sector.gx),double(sector.gy)},a.x,a.y,b.x,b.y};
    if (game_lab::isConnectionWall(wall.type) && wall.extra < level.connectionStates.size()) {
        face.stateIndex=wall.extra;
        face.automatic=!(wall.type&0x0800);
        face.permitted=!(level.connectionStates[wall.extra]&doors::dos::locked);
    }
    return face;
}
}

collision::Point doors::moveEnemy(const game_lab::Level& level, const std::vector<Door>& doors,
                                  const collision::World& walls, unsigned sectorIndex,
                                  collision::Point before, collision::Point displacement,
                                  bool connectionMode)
{
    const EnemyClearance query{level,doors,sectorIndex,before,connectionMode};
    const collision::Settings settings;
    return vortex::sweepActor(walls,before,displacement,settings.slide(),
                              query.count(),query);
}

std::size_t doors::EnemyClearance::count() const {
    if (doors.empty() || sectorIndex>=level.sectors.size()) return 0;
    const auto& sector=level.sectors[sectorIndex];
    return sector.neighborWallCount();
}

void doors::EnemyClearance::operator()(std::size_t i,collision::Point& candidate) const {
    const auto& sector=level.sectors[sectorIndex];
    if (const auto face=portal(level,sector,i))
        passages.constrain(*face,before,candidate,level.connectionStates,connectionMode ? 180 : 80,connectionMode,Paired{doors});
}

DoorControl::DoorControl(const collision::World& world, const std::vector<doors::Door>& doors,
                         game_lab::Level& level, Time now)
    : staticWorld_(world), doors_(doors), level_(level), counter_(now)
{
    resetLevel(now);
}
void DoorControl::resetLevel(Time now)
{
    counter_.inhibit(true,now); counter_.reset();
    rebuildWorld();
}
bool DoorControl::beginFrame(bool active, Time now)
{
    return counter_.beginFrame(active,now);
}
void DoorControl::updateDoors(Time now)
{
    counter_.advance(now);
    rebuildWorld(counter_.active() ? std::optional{doors::dos::increment(counter_.value())} : std::nullopt);
}
void DoorControl::requestEnemyDoors(const std::vector<doors::EnemyDoorAttempt>& attempts, const Camera& player)
{
    const auto playerLocation=collision::locate(level_,{player.x,player.y},player.sector);
    if (!playerLocation) return;
    struct Approach { std::size_t connections; vortex::Point start,target; };
    const auto approach = [&](const auto& attempt) -> std::optional<Approach> {
        const auto& enemy=attempt.enemy;
        if (!std::isfinite(attempt.distance) || attempt.distance<=0 ||
            enemy.health==0xffff || enemy.state==5 || enemy.behavior<3 ||
            enemy.sector>=level_.sectors.size() || enemy.sector==playerLocation->sector) return {};
        const auto& sector=level_.sectors[enemy.sector];
        const auto delta=vortex::headingDisplacement(enemy.angle,720,attempt.distance);
        return Approach{sector.neighborWallCount(),
                        {double(enemy.x),double(enemy.y)},{enemy.x+delta.x,enemy.y+delta.y}};
    };
    const auto request = [&](const auto& attempt, const Approach& proposal, std::size_t i) {
        const auto& sector=level_.sectors[attempt.enemy.sector];
        if (sector.neighbors[i]>=level_.sectors.size()) return;
        if (auto face=portal(level_,sector,i)) {
            face->origin={}; // Movement attempts are recorded in sector-local coordinates.
            passages.approach(*face,proposal.start,proposal.target,level_.connectionStates,Paired{doors_});
        }
    };
    vortex::requestApproachedOpenings(attempts, approach, request);
}

void DoorControl::resetCounter(Time now)
{
    counter_.advance(now); counter_.reset();
}
void DoorControl::rebuildWorld(std::optional<std::uint8_t> delta)
{
    geometry_.update(doors::dos::phases,level_.connectionStates,delta,staticWorld_,doors_);
}
DoorControl::CardResult DoorControl::useCardReader(std::uint16_t parameter,
                                                  std::optional<std::uint16_t> card)
{
    const std::size_t index = parameter & 0xff;
    if (index>=level_.connectionStates.size()) return CardResult::InvalidTarget;
    auto& state=level_.connectionStates[index];
    if (!(state&doors::dos::locked)) return CardResult::AlreadyDisabled;
    if (!card) return CardResult::NoCard;
    if ((*card&0xf000)!=0x1000 || (*card&0xff)!=(parameter>>8)) return CardResult::Rejected;
    state^=doors::dos::locked;
    return CardResult::Unlocked;
}

bool DoorControl::constrainPlayer(const Camera& before, Camera& proposed)
{
    // Global doubles remain the port's movement representation. Quantization is
    // only at this DOS boundary; untouched movement retains its fractional part.
    if (!std::isfinite(proposed.x) || !std::isfinite(proposed.y) || !std::isfinite(proposed.angle)) return false;
    if (!proposed.sector || *proposed.sector>=level_.sectors.size()) {
        const auto location=collision::locate(level_,{before.x,before.y},before.sector);
        if (!location) return false;
        proposed.sector=location->sector;
    }
    const int heading=int(vortex::quantizedHeading(proposed.angle,720));
    const auto result=passages.traverse({before.x,before.y},{proposed.x,proposed.y},*proposed.sector,
        level_.sectors,level_.connectionStates,
        [](const auto& sector)->const auto& { return sector.neighbors; },
        [&](const auto& sector,std::size_t edge) { return portal(level_,sector,edge); },
        [&](int angle) {
            const int relative=vortex::signedHeadingDelta(heading,angle,720);
            return relative>=120 && relative<240;
        },Paired{doors_});
    proposed.x=result.movement.position.x;
    proposed.y=result.movement.position.y;
    proposed.sector=result.movement.region;
    return result.denied;
}

const collision::World& DoorControl::movementWorld() const
{
    return geometry_.barriers();
}

const collision::World& DoorControl::staticWorld() const
{
    return staticWorld_;
}

const collision::World& DoorControl::projectileLeaves() const
{
    return geometry_.leaves();
}

std::uint16_t DoorControl::gameplayTicks(Time now)
{
    counter_.advance(now);
    return counter_.value();
}
