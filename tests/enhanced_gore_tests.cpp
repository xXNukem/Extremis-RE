#include "extremis/gameplay/enemies/enhanced_gore.h"

#include <cassert>
#include <cmath>
#include <vector>

namespace {
using namespace vortex::effects;

// No GAME.LAB is required: geometry, particle collisions and materials are synthetic.
game_lab::Level square()
{
    game_lab::Level level{};
    game_lab::Sector sector{};
    sector.gx=0;sector.gy=0;
    sector.vertices={{0,0},{400,0},{400,400},{0,400}};
    game_lab::Polygon polygon{};
    polygon.vertices={0,1,2,3};
    sector.polygons.push_back(polygon);
    level.sectors.push_back(sector);
    return level;
}
}

int main()
{
    auto level=square();
    collision::World walls={{{200,0},{200,400}}};
    enemies::gore::Environment env{&level,&walls};
    auto wall=enemies::gore::trace(&env,{100,100,100},{300,100,100});
    assert(wall && wall->surface==Surface::Wall);
    assert(std::abs(wall->point.x-200)<1e-9 && wall->normal.x<0);
    auto floor=enemies::gore::trace(&env,{100,100,60},{120,100,-10});
    assert(floor && floor->surface==Surface::Floor && floor->point.z==0);
    auto ceiling=enemies::gore::trace(&env,{100,100,200},{120,100,280});
    assert(ceiling && ceiling->surface==Surface::Ceiling && ceiling->point.z==256);
    auto missed=enemies::gore::trace(&env,{100,100,100},{110,100,100});
    assert(!missed);
    auto outside=enemies::gore::trace(&env,{600,600,100},{600,600,-10});
    assert(!outside); // No floor decals outside the game's sectors.

    System system({96,128});
    enemies::gore::emit(system,{100,100},0,220,{50,100},0,1,12,4);
    assert(system.particles().size()==76);
    assert(system.decals().empty()); // No teleporting marks at spawn time.
    for (const auto& particle:system.particles()) {
        assert(particle.point.x==100 && particle.point.y==100 && particle.point.z==110);
    }
    for (unsigned tick=0;tick<45;++tick)
        system.update(1.0/18,{enemies::gore::trace,&env});
    assert(system.particles().empty());
    assert(!system.decals().empty());
    assert(system.decals().size()<=128);
    // Dynamic door: collision occurs on its visible leaf, not on the
    // full-sized collision proxy. The mark follows the SAME moving face.
    {
        auto doorLevel=square();
        doorLevel.connectionStates={0};
        doors::Door door{};
        door.stateIndex=0;
        door.faces[0]={{200,0},{200,400},1};
        door.faces[1]={{200,400},{200,0},1};
        std::vector<doors::Door> moving{door};
        collision::World staticWalls;
        enemies::gore::Environment doorEnv{&doorLevel,&staticWalls,&moving};
        const auto impact=enemies::gore::trace(&doorEnv,{300,100,110},{100,100,110});
        assert(impact && impact->attached && impact->surface==Surface::Wall);
        assert(impact->surfaceId==0 && std::abs(impact->restPoint.y-100)<1e-8);
        enemies::gore::DoorEnvironment resolver{&doorLevel,&moving};
        doorLevel.connectionStates[0]=15;
        auto movingPose=enemies::gore::resolveDoor(&resolver,impact->surfaceId,impact->restPoint);
        assert(movingPose && movingPose->visible && std::abs(movingPose->point.y-200)<1e-8);
        doorLevel.connectionStates[0]=59;
        auto hidden=enemies::gore::resolveDoor(&resolver,impact->surfaceId,impact->restPoint);
        assert(hidden && !hidden->visible);
        doorLevel.connectionStates[0]=30;
        auto closing=enemies::gore::resolveDoor(&resolver,impact->surfaceId,impact->restPoint);
        assert(closing && closing->visible && std::abs(closing->point.y-300)<1e-8);
        doorLevel.connectionStates[0]=0;
        auto closed=enemies::gore::resolveDoor(&resolver,impact->surfaceId,impact->restPoint);
        assert(closed && closed->visible && std::abs(closed->point.y-100)<1e-8);
        doorLevel.connectionStates[0]=30;
        const auto partial=enemies::gore::trace(&doorEnv,{300,200,110},{100,200,110});
        assert(partial && partial->attached);
        assert(std::abs(partial->restPoint.y)<1e-8); // Inverse movement at hit time.
        const auto atHit=enemies::gore::resolveDoor(&resolver,partial->surfaceId,partial->restPoint);
        assert(atHit && atHit->visible && std::abs(atHit->point.y-200)<1e-8);
    }
    for(const auto& decal:system.decals()) {
        assert(decal.width>0 && decal.height>0);
        assert(decal.surface==Surface::Wall || decal.surface==Surface::Floor ||
               decal.surface==Surface::Ceiling);
    }
    // Every confirmed gunshot can emit blood at its real world-space impact
    // position before death. The port chooses intensity. Vortex owns motion and decals.
    {
        System bleed({128,128});
        enemies::gore::emitHit(bleed,{110,100,124},0.0,3,14,14,1,16,2);
        assert(bleed.particles().size()==26 && bleed.decals().empty());
        System fatal({128,128});
        enemies::gore::emitHit(fatal,{110,100,124},0.0,5,1,5,1,16,2);
        assert(fatal.particles().size()==55 && fatal.decals().empty());
        for (const auto& particle:bleed.particles()) {
            // v8 distributes shot droplets inside an 8-unit world-space radius.
            const double radius=std::hypot(particle.point.x-110.0,particle.point.y-100.0,particle.point.z-124.0);
            assert(std::isfinite(radius) && radius<=8.0+1e-9);
            assert(particle.material<8 && particle.horizontalDamping>0);
        }
        for(unsigned t=0;t<45;++t) bleed.update(1.0/18,{enemies::gore::trace,&env});
        assert(!bleed.decals().empty());
        for (const auto& decal:bleed.decals()) assert(decal.material<8);
    }
    system.clear();
    assert(system.particles().empty() && system.decals().empty());
    return 0;
}
