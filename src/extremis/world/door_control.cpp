#include <vortex/world/actor_motion.h>
#include <vortex/core/math/tabulated_angle.h>
#include <vortex/world/navigation.h>
#include <vortex/core/geometry/box_contact.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>
#include "extremis/world/door_control.h"
#include "extremis/resources/sector_coordinates.h"
#include "vortex/core/math/constants.h"
#include "extremis/world/original_angle_tables.h"

#include <algorithm>
#include <cmath>

namespace {
// 0x3ee8: existing recovered atan table, 720 units per turn.
int word(int value)
{
    const auto bits=static_cast<std::uint16_t>(value);
    return bits<0x8000 ? int(bits) : int(bits)-65536;
}
struct Local { int normal, tangent; };
Local rotate(int x, int y, int angle)
{
    const int c=detector::cosine[angle], s=detector::cosine[(angle+540)%720];
    // 0x1117a: high word after two shifts, including negative floor rounding.
    const auto local=vortex::math::rotateFixed<16384>(x,y,c,s);
    return {word(int(local[0])),word(int(local[1]))};
}

bool nearDoor(Local old, Local next)
{
    return vortex::BoxBounds{{-180,0},{180,200}}.overlapsMotion(
        {double(old.normal),double(old.tangent)},{double(next.normal),double(next.tangent)});
}

bool insideDoorWindow(const game_lab::Vertex& a,const game_lab::Vertex& b,int x,int y)
{
    const vortex::BoxBounds box{{x-300.,y-300.},{x+300.,y+300.}};
    return box.contains({double(a.x),double(a.y)}) && box.contains({double(b.x),double(b.y)});
}

bool hitsClearance(Local old, Local next, int clearance, int extent, int margin)
{
    return vortex::crossesClearance(old.normal,old.tangent,next.normal,next.tangent,
                                    clearance,-margin,extent+margin);
}

std::optional<double> crossingDistance(const game_lab::Sector& sector, const game_lab::Wall& wall,
                                       collision::Point start, collision::Point motion)
{
    const auto a=game_lab::worldVertex(sector,wall.vertexA);
    const auto b=game_lab::worldVertex(sector,wall.vertexB);
    return vortex::forwardCrossing(a,b,start,motion);
}

// Only follow connections intersected along the same proposal. A full-world
// sweep could stop movement at a door in an unrelated overlapping sector.
bool blockedBeyond(const game_lab::Level& level, const std::vector<doors::Door>& doors,
                   unsigned sectorIndex, collision::Point start, collision::Point motion,
                   double after)
{
    return vortex::navigation::blockedAlongSegment(level.sectors.size(),sectorIndex,after,
        [&](std::size_t node) {
            const auto& sector=level.sectors[node];
            return std::min(sector.neighbors.size(),sector.walls.size());
        },[&](std::size_t node,std::size_t i)->std::optional<vortex::navigation::Crossing> {
            const auto& sector=level.sectors[node];
            const auto& wall=sector.walls[i];
            if (wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size()) return {};
            if (const auto hit=crossingDistance(sector,wall,start,motion))
                return vortex::navigation::Crossing{sector.neighbors[i],*hit};
            return {};
        },[&](std::size_t node,std::size_t edge) {
            const auto& wall=level.sectors[node].walls[edge];
            return (wall.type&0xf000)==0x1000 && wall.extra<level.connectionStates.size() &&
                !doors::dos::passageBranchEnabled(level.connectionStates[wall.extra]) &&
                std::any_of(doors.begin(),doors.end(),[&](const auto& door) {
                    return door.stateIndex==wall.extra;
                });
        });
}
}

collision::Point doors::moveEnemy(const game_lab::Level& level, const std::vector<Door>& doors,
                                  const collision::World& walls, unsigned sectorIndex,
                                  collision::Point before, collision::Point displacement,
                                  bool connectionMode)
{
    const EnemyClearance query{level,doors,sectorIndex,before,connectionMode};
    const collision::Settings settings;
    return vortex::sweepActor(walls,before,displacement,{settings.radius,settings.skin,settings.maxContacts},
                              query.count(),query);
}

std::size_t doors::EnemyClearance::count() const {
    if (doors.empty() || sectorIndex>=level.sectors.size()) return 0;
    const auto& sector=level.sectors[sectorIndex];
    return std::min(sector.neighbors.size(),sector.walls.size());
}

void doors::EnemyClearance::operator()(std::size_t i,collision::Point& candidate) const {
    const auto& sector=level.sectors[sectorIndex];
    const int oldX=word(int(std::lround(before.x-sector.gx)));
    const int oldY=word(int(std::lround(before.y-sector.gy)));
    int x=word(int(std::lround(candidate.x-sector.gx)));
    int y=word(int(std::lround(candidate.y-sector.gy)));
    const auto& wall=sector.walls[i];
    if ((wall.type&0xf000)!=0x1000 || wall.extra>=level.connectionStates.size() ||
        wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size()) return;
    const auto state=level.connectionStates[wall.extra];
    if (dos::passageBranchEnabled(state)) return;
    const auto a=sector.vertices[wall.vertexA], b=sector.vertices[wall.vertexB];
    const int dx=word(int(b.x)-a.x), dy=word(int(b.y)-a.y);
    if (!(dx || dy) || !insideDoorWindow(a,b,x,y)) return;
    if (std::none_of(doors.begin(),doors.end(),[&](const auto& door) {
            return door.stateIndex==wall.extra;
        })) return;
    const int rotation=(900-vortex::math::tabulatedAngle(dx,dy,detector::arctangent,180))%720;
    const auto old=rotate(word(oldX-a.x),word(oldY-a.y),rotation);
    const auto next=rotate(word(x-a.x),word(y-a.y),rotation);
    if (connectionMode && (!nearDoor(old,next) || next.normal<0)) return;
    // 0x108b1, 0x10a4a: normal clearance is 80 in generic actor mode
    // and 180 in the connection branch. Only player mode centers tangent.
    const int clearance=connectionMode?180:80;
    const bool activeConnection=connectionMode && dos::connected(state);
    if (!activeConnection && !hitsClearance(old,next,clearance,rotate(dx,dy,rotation).tangent,
                                          dx==0 || dy==0 ? 80 : 30)) return;
    const auto corrected=rotate(clearance+(activeConnection?0:2),next.tangent,(720-rotation)%720);
    x=word(corrected.normal+a.x);
    y=word(corrected.tangent+a.y);
    candidate={double(sector.gx)+x,double(sector.gy)+y};
}

DoorControl::DoorControl(const collision::World& world, const std::vector<doors::Door>& doors,
                         game_lab::Level& level, Time now)
    : staticWorld_(world), doors_(doors), level_(level), counter_(now)
{
    resetLevel(now);
}
void DoorControl::resetLevel(Time now)
{
    counter_.inhibit(true,now); counter_.reset(); active_=false;
    rebuildWorld();
}
bool DoorControl::beginFrame(bool active, Time now)
{
    counter_.inhibit(!active,now);
    if (!active || !active_) {
        counter_.reset(); active_=active;
        return false; // Discard entry/resume intervals, preserving PIT phase.
    }
    return true;
}
void DoorControl::updateDoors(Time now)
{
    counter_.advance(now);
    rebuildWorld(active_ ? std::optional{doors::dos::increment(counter_.value())} : std::nullopt);
}
void DoorControl::requestEnemyDoors(const std::vector<doors::EnemyDoorAttempt>& attempts, const Camera& player)
{
    const auto playerLocation=collision::locate(level_,{player.x,player.y},player.sector);
    if (!playerLocation) return;
    struct Approach { std::size_t connections; int x,y; };
    vortex::requestApproachedOpenings(attempts,[&](const auto& attempt)->std::optional<Approach> {
        const auto& enemy=attempt.enemy;
        if (!std::isfinite(attempt.distance) || attempt.distance<=0 ||
            enemy.health==0xffff || enemy.state==5 || enemy.behavior<3 ||
            enemy.sector>=level_.sectors.size() || enemy.sector==playerLocation->sector) return {};
        const auto& sector=level_.sectors[enemy.sector];
        const double angle=double(enemy.angle)*vortex::math::pi/360.;
        // Use the attempted movement's real distance (MONS9=10, common=30,
        // MONS5 varies), matching the DOS old/proposed position gate.
        const int x=word(int(std::lround(double(enemy.x)+attempt.distance*std::cos(angle))));
        const int y=word(int(std::lround(double(enemy.y)+attempt.distance*std::sin(angle))));
        return Approach{std::min(sector.neighbors.size(),sector.walls.size()),x,y};
    },[&](const auto& attempt,const Approach& proposal,std::size_t i) {
        const auto& enemy=attempt.enemy;
        const auto& sector=level_.sectors[enemy.sector];
        const int x=proposal.x,y=proposal.y;
        const auto& wall=sector.walls[i];
        if ((wall.type&0xf000)!=0x1000 || (wall.type&0x0800) ||
            wall.extra>=level_.connectionStates.size() ||
            wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size() ||
            sector.neighbors[i]>=level_.sectors.size()) return;
        if (std::none_of(doors_.begin(),doors_.end(),[&](const auto& door) {
            return door.stateIndex==wall.extra;
        })) return;
        auto& state=level_.connectionStates[wall.extra];
        if (state&doors::dos::locked) return;
        const auto a=sector.vertices[wall.vertexA],b=sector.vertices[wall.vertexB];
        const int dx=word(int(b.x)-a.x),dy=word(int(b.y)-a.y);
        if (!(dx || dy) || !insideDoorWindow(a,b,x,y)) return;
        const int rotation=(900-vortex::math::tabulatedAngle(dx,dy,detector::arctangent,180))%720;
        const auto old=rotate(word(int(enemy.x)-a.x),word(int(enemy.y)-a.y),rotation);
        const auto next=rotate(word(x-a.x),word(y-a.y),rotation);
        // Require a genuine approach from the source side, not a nearby idle actor.
        // The forward proposal may already be beyond the portal while
        // the actor's center is still on the source side. Keep the request
        // until the center crosses; otherwise slow enemies hit phase 90.
        if (next.normal>=old.normal || old.normal<0 || !nearDoor(old,next)) return;
        // Re-requesting at the 90-phase peak keeps the door at 0x005a forever:
        // DOS update immediately clears the opening bit again.
        if (doors::dos::phase(state)>=90) return;
        state|=doors::dos::opening;
        // Like the player's passable connection branch, keep the 0x0140
        // phase while an approaching actor is within the 180-unit threshold.
        // Without this, slow enemies cannot finish crossing before closure.
        if (doors::dos::passageBranchEnabled(state) && old.normal<=180 &&
            old.normal>=-180 && next.normal>=-180)
            state=(state&doors::dos::locked)|0x0140;
    });
}

void DoorControl::resetCounter(Time now)
{
    counter_.advance(now); counter_.reset();
}
void DoorControl::rebuildWorld(std::optional<std::uint8_t> delta)
{
    geometry_.update({90,doors::dos::opening},level_.connectionStates,delta,staticWorld_,doors_,[&](const auto& door)->std::optional<vortex::OpeningCoverage> {
        if (door.stateIndex>=level_.connectionStates.size()) return {};
        const auto state=level_.connectionStates[door.stateIndex];
        return vortex::OpeningCoverage{!doors::dos::passageBranchEnabled(state),doors::visibleFraction(state)};
    });
}
DoorControl::CardResult DoorControl::useCardReader(std::uint16_t parameter,
                                                  std::optional<std::uint16_t> card)
{
    const auto index=parameter&0xff;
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
    const auto& sector=level_.sectors[*proposed.sector];
    const int oldX=word(int(std::lround(before.x-sector.gx)));
    const int oldY=word(int(std::lround(before.y-sector.gy)));
    int x=word(int(std::lround(proposed.x-sector.gx)));
    int y=word(int(std::lround(proposed.y-sector.gy)));
    const int heading=(int(std::lround(std::remainder(proposed.angle,2*vortex::math::pi)*360/vortex::math::pi))+720)%720;
    bool locked=false;
    const collision::Point start{before.x,before.y};
    using Choice=vortex::PassageChoice;
    const auto result=vortex::resolvePassages(start,{proposed.x,proposed.y},*proposed.sector,
        sector.neighbors,sector.walls.size(),[&](std::size_t i,auto& point) {
        const auto& wall=sector.walls[i];
        if (wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size() ||
            sector.neighbors[i]>=level_.sectors.size()) return Choice::proceed;
        const auto a=sector.vertices[wall.vertexA], b=sector.vertices[wall.vertexB];
        if (a.x==b.x && a.y==b.y) return Choice::proceed;
        const int angle=vortex::math::tabulatedAngle(word(int(b.x)-a.x),word(int(b.y)-a.y),detector::arctangent,180);
        const int rotation=(180-angle+720)%720;
        const auto old=rotate(word(oldX-a.x),word(oldY-a.y),rotation);
        auto next=rotate(word(x-a.x),word(y-a.y),rotation);
        const auto found=std::find_if(doors_.begin(),doors_.end(),[&](const auto& door) {
            return door.stateIndex==wall.extra;
        });
        const collision::Point motion{point.x-before.x,point.y-before.y};
        const auto hit=crossingDistance(sector,wall,start,motion);
        const auto hitsBlockedNeighbor=[&] {
            return hit && blockedBeyond(level_,doors_,sector.neighbors[i],start,motion,*hit);
        };
        if (found==doors_.end() || (wall.type&0xf000)!=0x1000 || wall.extra>=level_.connectionStates.size()) {
            // Ordinary open connections keep existing movement, but own the
            // sector transition. No guessed automatic requests for special walls.
            const auto extent=rotate(word(int(b.x)-a.x),word(int(b.y)-a.y),rotation).tangent;
            if (hitsBlockedNeighbor()) return Choice::reject;
            if (old.normal>=0 && next.normal<0 && next.tangent>=0 && next.tangent<=extent) {
                return Choice::cross;
            }
            return Choice::proceed;
        }
        // 0x107db..0x10823: wall endpoints within proposed-position bounds.
        const bool near=insideDoorWindow(a,b,x,y) && nearDoor(old,next);
        auto& state=level_.connectionStates[wall.extra];
        const int relative=(heading-angle+1080)%720-360;
        const bool facing=relative>=120 && relative<240;
        if (near && !(wall.type&0x0800) && facing) {
            if (state&doors::dos::locked) locked=true;
            else state|=doors::dos::opening;
        }
        // The aggregate port proposal can skip the DOS clearance line or the
        // endpoint bounds. Reject a crossing of the actual non-passable face
        // before committing coordinates with the source sector still selected.
        const bool passable=doors::dos::passageBranchEnabled(state);
        if (hit && (!passable || hitsBlockedNeighbor())) return Choice::reject;
        if (!near) return Choice::proceed;
        bool corrected=false, crossed=false, preserveFraction=false;
        if (passable) {
            crossed=next.normal<0;
            if (next.normal>=-180) state=(state&doors::dos::locked)|0x0140;
            if (next.tangent<80) next.tangent=82;
            else if (next.tangent>120) next.tangent=118;
            else preserveFraction=true;
            corrected=true;
        } else if (next.normal>=0) {
            if (state&0x01ff) {
                next.tangent+=next.tangent<100 ? std::min(10,100-next.tangent) : -std::min(10,next.tangent-100);
                next.normal=180; corrected=true;
            } else {
                // Closed/unrequested wall branch: intersect its clearance line.
                const int margin=(a.x==b.x || a.y==b.y)?80:30;
                const int extent=rotate(word(int(b.x)-a.x),word(int(b.y)-a.y),rotation).tangent;
                if (hitsClearance(old,next,180,extent,margin)) { next.normal=182; corrected=true; }
            }
        }
        if (corrected) {
            const auto result=rotate(next.normal,next.tangent,(720-rotation)%720);
            const int correctedX=word(result.normal+a.x), correctedY=word(result.tangent+a.y);
            if (preserveFraction) {
                // Keep the DOS integer correction and the port's sub-unit motion
                // through an open passage that has no tangential clamp.
                point.x+=word(correctedX-x);
                point.y+=word(correctedY-y);
            } else {
                point.x=double(sector.gx)+correctedX;
                point.y=double(sector.gy)+correctedY;
            }
            x=correctedX; y=correctedY;
        }
        if (crossed) { return Choice::cross; }
        return Choice::proceed;
    });
    proposed.x=result.position.x;
    proposed.y=result.position.y;
    proposed.sector=result.region;
    return locked;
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
