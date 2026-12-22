#include "test_check.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/resources/sprite_bank.h"
#include "extremis/resources/texture_bank.h"
#include "extremis/world/player_collision.h"
#include "extremis/gameplay/player/weapon_definitions.h"
#include "extremis/gameplay/player/weapon_fire.h"

#include "vortex/render/first_person/sprites/sprite_renderer.h"

#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

namespace {
using player::FireResult;
using player::Inventory;
using player::Transfer;
using player::WeaponFire;
using player::weaponDefinitions;
using extremis_test::check;

void equip(Inventory& inventory, unsigned weapon, unsigned ammo)
{
    auto contents=std::uint16_t((weapon<<12)|ammo);
    check(inventory.exchangeWeapon(contents)==Transfer::Exchanged,"Test cabinet exchange failed");
}

void triggersAndAmmo()
{
    for (unsigned id=0;id<6;++id) {
        Inventory inventory;
        equip(inventory,id,100);
        WeaponFire fire;
        Camera camera{};
        check(fire.update(camera,{},inventory,{true,true},true,0)==FireResult::Fired,"Fresh click did not fire");
        check(fire.firing() && inventory.ammunition()==99,"Accepted shot lost pose or charged wrong ammo");
        unsigned count=1;
        for (int i=0;i<60;++i) {
            if (fire.update(camera,{},inventory,{true,false},true,1./60)==FireResult::Fired) ++count;
        }
        check(weaponDefinitions[id].automatic?count>1:count==1,"Semi/automatic held-button rule differs");
        check(inventory.ammunition()==100-int(count),"Held fire duplicated or skipped ammo consumption");
        fire.update({0,0,3.141592653589793},{},inventory,{},true,1./60); // Retire prior shots, not a full-pool re-press.
        for (int i=0;i<100;++i) fire.update(camera,{},inventory,{},true,1./60);
        check(fire.update(camera,{},inventory,{true,true},true,0)==FireResult::Fired,"Release/repress failed");
    }
    Inventory empty;
    equip(empty,0,0);
    WeaponFire fire;
    check(fire.update({}, {},empty,{true,true},true,0)==FireResult::Empty &&
          empty.ammunition()==0 && fire.activeProjectiles()==0 && !fire.firing(),"Empty weapon emitted/charged/animated a shot");
}

void singleShotCooldown()
{
    for (unsigned id : {0u,4u}) for (int fps:{30,60,144}) {
        Inventory inventory;
        equip(inventory,id,100);
        WeaponFire fire;
        for (int i=0;i<fps+1;++i) fire.update({}, {},inventory,{},true,1./fps);
        check(fire.estimatedRate()>=unsigned(fps-2) && fire.estimatedRate()<=unsigned(fps+4),
              "Half-second frame estimator is not tracking game iterations");
        check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired,"Clock test shot failed");
        const auto wait=weaponDefinitions[id].wait*fire.estimatedRate()/18+1;
        check(fire.cooldown()==wait,"EXE floor(k*FPS/18)+1 formula differs");
        for (unsigned i=0;i<wait;++i)
            check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::None,"Cooldown expired one iteration early");
        check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired,"Cooldown did not expire at original iteration");
        const auto ammo=inventory.ammunition();
        const auto rate=fire.estimatedRate();
        fire.update({}, {},inventory,{true,true},false,100);
        for (int i=0;i<100;++i) fire.update({}, {},inventory,{true,false},false,100);
        fire.update({}, {},inventory,{true,false},true,100);
        check(inventory.ammunition()==ammo && fire.estimatedRate()==rate,"Inactive interval leaked a shot or clock catch-up");
        fire.update({}, {},inventory,{},true,0);
        const auto remaining=fire.cooldown();
        for (unsigned i=0;i<remaining+1;++i) fire.update({}, {},inventory,{},true,0);
        check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired,"Post-modal release and click did not rearm");
    }
}

void automaticCadence()
{
    const collision::World wall{{{200,-1000},{200,1000}}};
    for (unsigned id : {1u,2u,3u,5u}) {
        for (int fps : {30,60,90,100,120,144,165,240,2400}) {
            Inventory ammo;
            equip(ammo,id,100);
            WeaponFire fire;
            const auto period=weaponDefinitions[id].wait/18.;
            unsigned count=0;
            for (int i=0; i<=3*fps; ++i) {
                const auto result=fire.update({},wall,ammo,{true,i==0},true,1./fps);
                if (result==FireResult::Fired) {
                    const double lateness=double(i)/fps-count*period;
                    check(lateness>=-1e-9 && lateness<1./fps+1e-9,"Automatic shot missed its deadline");
                    ++count;
                }
                check(fire.update({},wall,ammo,{true,false},true,0)==FireResult::None,
                      "Repeated timestamp produced another automatic shot");
            }
            check(count==1+54/weaponDefinitions[id].wait && ammo.ammunition()==100-int(count),
                  "Frame rate changed automatic fire or ammo consumption");
        }
    }

    // First interval of a real Windows burst. The old counter took 37 frames
    // after a fast period. Check the same input after two different warm-ups.
    for (int fps : {60,210}) {
        Inventory ammo;
        equip(ammo,1,100);
        WeaponFire fire;
        for (int i=0;i<fps;++i) fire.update({},wall,ammo,{},true,1./fps);
        check(fire.update({},wall,ammo,{true,true},true,0)==FireResult::Fired,"Automatic press delayed");
        int elapsed=0;
        unsigned shots=1;
        for (int ms : {16,15,29,17,18,19,17,16,21,15,15,20,14,14,22,18,15,22,17,14,
                       18,12,5,4,5,6,4,5,12,5,4,5,8,6,7,6,20}) {
            elapsed+=ms;
            if (fire.update({},wall,ammo,{true,false},true,ms*.001)==FireResult::Fired) ++shots;
            check(shots==1u+unsigned(elapsed*6/1000),"Automatic fire depends on previous FPS");
        }
        check(elapsed==486 && shots==3,"Unexpected Windows replay length");
    }
}

void millisecondCadence(const collision::World& wall)
{
    // AppSession subtracts integer SDL timestamps. At 30 Hz, 166 ms
    // precedes the third repeat of weapon 5 by a fraction of a millisecond.
    for (unsigned id : {1u,2u,3u,5u}) {
        const int rate=id==5 ? 18 : id==2 ? 9 : 6;
        for (int fps : {30,36,60,90,120,144,165,240,2400}) {
            Inventory ammo;
            equip(ammo,id,200);
            WeaponFire fire;
            int previous=0;
            for (int frame=0;frame<=fps*10;++frame) {
                const int now=frame*1000/fps;
                const auto result=fire.update({},wall,ammo,{true,frame==0},true,(now-previous)*.001);
                const int shots=1+now*rate/1000;
                const bool due=frame==0 || shots>1+previous*rate/1000;
                check(result==(due ? FireResult::Fired : FireResult::None) &&
                      ammo.ammunition()==200-shots,"Millisecond timestamps changed automatic cadence");
                check(fire.barrelPhase()==unsigned(shots%4) && (!due || fire.firing()),
                      "Automatic barrel phase or muzzle flash lost a shot");
                previous=now;
            }
        }

        Inventory ammo;
        equip(ammo,id,100);
        WeaponFire fire;
        check(fire.update({},wall,ammo,{true,true},true,0)==FireResult::Fired,"Missing initial shot");
        int elapsed=0;
        for (int cycle=0;cycle<30;++cycle) {
            for (int ms : {0,17,6,24,1,13,9,26,4}) {
                elapsed+=ms;
                fire.update({},wall,ammo,{true,false},true,ms*.001);
                check(ammo.ammunition()==99-elapsed*rate/1000,"Irregular frames changed automatic cadence");
            }
        }
        const auto held=player::FireTrigger{true,false};
        const int before=ammo.ammunition();
        check(fire.update({},wall,ammo,held,true,2.)==FireResult::Fired &&
              fire.update({},wall,ammo,held,true,.99/rate)==FireResult::None &&
              fire.update({},wall,ammo,held,true,.01/rate)==FireResult::Fired &&
              ammo.ammunition()==before-2,"Stalled automatic weapon retained shot debt");
    }

    // Alternating frames can require a second shot less than half a
    // period after the last presentation, even above 30 updates per second.
    Inventory unevenAmmo;
    equip(unevenAmmo,5,200);
    WeaponFire uneven;
    uneven.update({},wall,unevenAmmo,{true,true},true,0);
    int now=0;
    for (int i=0;i<100;++i) {
        for (int ms : {27,33}) {
            now+=ms;
            uneven.update({},wall,unevenAmmo,{true,false},true,ms*.001);
            check(unevenAmmo.ammunition()==199-now*18/1000,"Alternating frames lost automatic phase");
        }
    }

    // Larger overruns must not queue a burst on recovery.
    Inventory ammo;
    equip(ammo,5,100);
    WeaponFire fire;
    fire.update({},wall,ammo,{true,true},true,0);
    for (int i=0;i<50;++i) {
        check(fire.update({},wall,ammo,{true,false},true,.027)==FireResult::None &&
              fire.update({},wall,ammo,{true,false},true,.054)==FireResult::Fired,
              "Repeated near-stalls retained excessive timing credit");
    }
    for (int i=0;i<1000;++i) fire.update({},wall,ammo,{true,false},true,.001);
    check(ammo.ammunition()==31,"Uneven frames queued extra shots on recovery");
}

void automaticInterruptions()
{
    Inventory ammo;
    equip(ammo,1,50);
    WeaponFire fire;
    auto update=[&](player::FireTrigger trigger,double dt,bool active=true) {
        return fire.update({}, {},ammo,trigger,active,dt);
    };
    check(update({true,true},0)==FireResult::Fired,"Missing initial shot");
    check(update({},.05)==FireResult::None && update({true,true},.02)==FireResult::None,
          "Repress bypassed automatic cooldown");
    update({},10,false);
    check(update({true,false},10)==FireResult::None && update({},.01)==FireResult::None &&
          update({true,true},.01)==FireResult::None,"Pause consumed the remaining delay");
    check(update({true,false},.08)==FireResult::Fired,"Automatic shot did not resume");
    check(update({true,false},2)==FireResult::Fired && update({true,false},0)==FireResult::None &&
          update({true,false},.15)==FireResult::None,"Stall left a backlog");
    check(update({true,false},.16)==FireResult::Fired && update({true,false},.03)==FireResult::None,
          "Late frame compressed the next shot");
    update({},.5);
    check(update({false,true},0)==FireResult::Fired && update({},.5)==FireResult::None,
          "Short click or release mishandled");
    check(ammo.ammunition()==45,"Unexpected ammo consumption after interruptions");
    equip(ammo,1,0);
    check(update({true,true},1)==FireResult::Empty && ammo.ammunition()==0,"Empty automatic weapon fired");
}

void projectileLifecycle()
{
    Inventory inventory;
    equip(inventory,5,100);
    WeaponFire fire;
    for (unsigned frame = 0; frame < 1000 && fire.activeProjectiles() < 20; ++frame)
        fire.update({}, {}, inventory, {true,frame==0}, true, 1./60);
    check(fire.activeProjectiles() == 20, "Pool did not fill within the test frame budget");
    check(inventory.ammunition()==80,"Twenty slots did not cost twenty units");
    FireResult result=FireResult::None;
    for(int i=0;i<4 && result!=FireResult::Full;++i)
        result=fire.update({}, {},inventory,{true,false},true,1./60);
    check(result==FireResult::Full && inventory.ammunition()==80,"Full pool consumed ammo or admitted a 21st projectile");
    fire.update({0,0,3.141592653589793}, {},inventory,{},true,1./60);
    check(fire.activeProjectiles()==0,"Turning away did not release offscreen/behind projectiles");
    check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired,"Released slot could not be reused");

    // Original impact sequence 1..5 maps to 1,2,1,2,3 (laser:1,2,3,4,5).
    for(unsigned id=0;id<6;++id) {
        WeaponFire impact;
        Inventory ammo;
        equip(ammo,id,10);
        const collision::World wall{{{30,-1000},{30,1000}}};
        check(impact.update({},wall,ammo,{true,true},true,0)==FireResult::Fired,"Near-wall shot rejected");
        for(unsigned phase=1;phase<=5;++phase) {
            check(impact.scene().objects.size()==1 &&
                  impact.scene().objects[0].image==id*4+weaponDefinitions[id].stages[phase],"Wrong original BALLE impact frame");
            if(phase<5) impact.update({},wall,ammo,{},true,1./60);
        }
        check(impact.activeProjectiles()==0,"Impact left an immortal occupied slot");
        impact.update({},wall,ammo,{},true,1./60);
        check(impact.scene().objects.empty(),"Finished effect remained in sprite scene");
    }
    WeaponFire outbound;
    Inventory ammo;
    outbound.update({}, {},ammo,{true,true},true,0);
    for(int i=0;i<500;++i) outbound.update({}, {},ammo,{},true,1./60);
    check(outbound.activeProjectiles()==0,"Unbounded map flight never released its word-range slot");
}

void elapsedShotCadence(const collision::World& wall)
{
    for (int fps:{30,60,120,144,2400}) {
        Inventory ammo;
        WeaponFire fire;
        fire.update({},wall,ammo,{true,true},true,0);
        const auto sample=[&](double seconds) {
            const auto& objects=fire.scene().objects;
            const auto step=unsigned(seconds*60+1e-8);
            check(fire.firing()==(step==0),"Flash did not last one simulation step");
            if (step>=7) {
                check(objects.empty(),"Impact outlasted five simulation steps");
                return;
            }
            check(objects.size()==1,"Timed shot lost its sprite");
            const auto& object=objects.front();
            const auto phase=step<2 ? 0 : step-1;
            check(object.image==weaponDefinitions[0].stages[phase],"Wrong impact phase at elapsed time");
            const double expectedX=step<2 ? 80.*(step+1) : 200.-collision::Settings{}.skin;
            check(std::abs(object.x-expectedX)<1e-8,"Swept projectile moved or collided at the wrong time");
        };
        for (int frame=0;frame<=fps/5;++frame) {
            if (frame) fire.update({},wall,ammo,{},true,1./fps);
            for (int duplicate=0;duplicate<3;++duplicate) fire.update({},wall,ammo,{},true,0);
            sample(double(frame)/fps);
        }
        check(ammo.ammunition()==499,"Timing updates changed ammunition");
    }
}

void pauseAndResume(const collision::World& wall)
{
    Inventory ammo;
    WeaponFire paused;
    const auto interruptAfterHalfStep = [&] {
        paused.update({}, wall, ammo, {}, true, 1. / 120);
        paused.update({}, wall, ammo, {}, false, 10);
        paused.update({}, wall, ammo, {}, true, 10);
    };
    paused.update({},wall,ammo,{true,true},true,0);
    interruptAfterHalfStep();
    check(paused.firing() && paused.scene().objects.at(0).x==80,"Resume consumed paused time");
    paused.update({},wall,ammo,{},true,1./120);
    check(!paused.firing() && paused.scene().objects.at(0).x==160,"Resume lost fractional active time");
    paused.update({},wall,ammo,{},true,1./60);
    check(paused.scene().objects.at(0).wallImpact,"Expected wall impact on third swept step");
    interruptAfterHalfStep();
    check(paused.scene().objects.at(0).image==1,"Paused impact advanced");
    paused.update({},wall,ammo,{},true,1./120);
    check(paused.scene().objects.at(0).image==2,"Resumed impact lost its cadence");
}

void catchUpLimit()
{
    WeaponFire stalled;
    Inventory stalledAmmo;
    stalled.update({}, {},stalledAmmo,{true,true},true,0);
    stalled.update({}, {},stalledAmmo,{},true,10);
    check(stalled.scene().objects.at(0).x==9*80,"Long stall exceeded eight catch-up steps");
    stalled.update({}, {},stalledAmmo,{},true,0);
    check(stalled.scene().objects.at(0).x==9*80,"Long stall left a backlog for a zero delta");
}

void sharedTick()
{
    WeaponFire burst;
    Inventory burstAmmo;
    equip(burstAmmo,5,10);
    burst.update({}, {},burstAmmo,{true,true},true,0);
    for (int frame=0; frame<3; ++frame)
        check(burst.update({}, {},burstAmmo,{true,false},true,1./60)==FireResult::None,
              "Second shot fired too soon");
    check(burst.update({}, {},burstAmmo,{true,false},true,1./180)==FireResult::Fired &&
          burst.activeProjectiles()==2 && burst.scene().objects.size()==1,
          "A concurrent shot advanced before the next simulation tick");
    burst.update({}, {},burstAmmo,{},true,1./60);
    check(burst.scene().objects.size()==2 && burst.scene().objects[0].x==500 &&
          burst.scene().objects[1].x==100,"Shared tick did not advance each projectile once");
}

void exchangeAndBlocking()
{
    // All blocked callers pass the same active flag. Repeat on fresh instances.
    for (int repeat = 0; repeat < 4; ++repeat) {
        Inventory inventory;
        WeaponFire fire;
        fire.update({}, {},inventory,{true,true},false,1);
        fire.update({}, {},inventory,{true,false},true,1);
        check(inventory.ammunition()==500 && !fire.firing(),"Blocked/context-restored held click fired");
        fire.update({}, {},inventory,{},true,0);
        check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired,"New click after context did not fire");
    }
    Inventory inventory;
    WeaponFire fire;
    fire.update({}, {},inventory,{true,true},true,0);
    auto cabinet=std::uint16_t(0x11f4);
    inventory.exchangeWeapon(cabinet);
    check(cabinet==499 && inventory.weapon()==1 && inventory.ammunition()==500,"Shooting changed cabinet exchange semantics");
    fire.update({}, {},inventory,{},true,0);
    fire.update({}, {},inventory,{true,true},true,0);
    check(inventory.ammunition()==499,"Equipped weapon did not own shot ammunition");

    // Hotkeys can switch slots without opening a panel or releasing fire.
    inventory.setMultipleWeaponSlots(true);
    inventory.populatePreviousWeaponSlots();
    check(inventory.selectWeapon(0),"Missing previous weapon slot");
    check(fire.update({}, {},inventory,{true,false},true,0)==FireResult::None &&
          !fire.firing() && !fire.barrelPhase() && inventory.ammunition()==150,
          "Automatic hold leaked a press to the single-shot slot");
    check(fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired &&
          fire.cooldown() && inventory.ammunition()==149,"New slot retained automatic cooldown");
    check(inventory.selectWeapon(1) &&
          fire.update({}, {},inventory,{true,true},true,0)==FireResult::Fired &&
          !fire.cooldown() && inventory.ammunition()==498 && inventory.weaponSlotAmmunition(0)==149,
          "Returning to automatic lost ammo or retained single-shot cooldown");
}

void checkProjection(const sprites::Image& image, double height, unsigned id, double angle, double focal)
{
    Inventory inventory;
    equip(inventory,id,20);
    WeaponFire fire;
    Camera camera{1000,1000,angle};
    camera.postureHeight=height;
    fire.update(camera,{},inventory,{true,true},true,0);
    constexpr int flashWidth[]{14,13,13,14,28,15};
    constexpr int flashHeight[]{11,12,13,21,18,25};
    const auto& d=weaponDefinitions[id];
    const auto offset=d.muzzle[d.alternating?1:0];
    check(fire.scene().objects.size()==1,"Missing muzzle projectile");
    const auto& point=fire.scene().objects[0];
    const auto rect=vortex::sprites::project(point,image,camera.renderPose(),{320,150,focal,camera.viewHeight()});
    check(rect && std::abs(rect->left+rect->width/5*2-(d.gunX+offset[0]+flashWidth[id]*.5))<1e-8 &&
          std::abs(rect->top+rect->height/9*3-(d.gunY+5+offset[1]+flashHeight[id]*.5))<1e-8,
          "Projectile does not originate at original firing muzzle");
    WeaponFire impact;
    Inventory ammo;
    equip(ammo,id,10);
    const double dx=std::cos(angle),dy=std::sin(angle);
    const collision::Point center{camera.x+dx*200,camera.y+dy*200};
    const collision::World wall{{{center.x-dy*100,center.y+dx*100},{center.x+dy*100,center.y-dx*100}}};
    impact.update(camera,wall,ammo,{true,true},true,0);
    for(int step=0;step<5;++step) impact.update(camera,wall,ammo,{},true,1./60);
    check(!impact.scene().objects.empty(),"Impact projection test has no visible impact");
    for(const auto& impactPoint:impact.scene().objects) {
        const auto impactRect=vortex::sprites::project(impactPoint,image,camera.renderPose(),{320,150,200,camera.viewHeight()});
        check(impactRect && std::abs(impactRect->top+impactRect->height/9*3-75)<1e-8 &&
              std::abs(impactRect->left+impactRect->width/5*2-160)<1e-8,"Impact projection does not align with reticle");
    }
}

void muzzleAndImpactProjection()
{
    constexpr double pi = 3.14159265358979323846;
    const double focal = 160 / std::tan(35 * pi / 180);
    const sprites::Image image{{5,9,std::vector<wall_textures::Rgb>(45)},2,3,std::vector<std::uint8_t>(45,1)};
    for (double height : {165., 100.}) {
        for (unsigned id = 0; id < 6; ++id) {
            for (double angle : {0., pi / 2, pi, -pi / 2, 0.39})
                checkProjection(image, height, id, angle, focal);
        }
    }
}

void originals(const std::filesystem::path& directory)
{
    WeaponFire fire;
    fire.loadGraphics(directory,1);
    check(fire.scene().bank.images.size()==26,"Original BALLE banks not loaded completely");
    std::ifstream file(directory.parent_path()/"EXTREMIS.EXE",std::ios::binary);
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file),{}};
    check(!bytes.empty() && !file.bad(), "Cannot read original executable");
    const auto word = [&](unsigned offset) {
        const int value = bytes.at(offset) | (int(bytes.at(offset + 1)) << 8);
        return value < 0x8000 ? value : value - 0x10000;
    };
    for(unsigned id=0;id<6;++id) {
        const auto& d = weaponDefinitions[id];
        const auto base = 0x56d7 + 112 * id;
        check(d.wait==unsigned(word(base+28)) && d.automatic==(word(base+26)!=0) &&
              d.speed==word(base+32) && d.alternating==(word(base+12)!=0) && d.aimX==word(base+4) && d.aimY==word(base+6) &&
              d.gunX==word(base+8) && d.gunY==word(base+10),"Weapon header differs from EXE descriptor");
        for(unsigned frame=0;frame<6;++frame) {
            const auto& f = d.frames[frame];
            const auto offset = base + 40 + frame * 10;
            check(f.width == word(offset) && f.height == word(offset + 2) &&
                  f.anchorX == word(offset + 4) && f.anchorY == word(offset + 6) &&
                  f.worldHeight == word(offset + 8), "Projectile geometry differs from EXE descriptor");
        }
        for(unsigned stage=0;stage<6;++stage)
            check(d.stages[stage]==unsigned(word(base+100+stage*2)),"Projectile stage map differs from EXE");
        for(unsigned phase=0;phase<3;++phase)
            check(d.muzzle[phase][0]==word(base+14+phase*4) && d.muzzle[phase][1]==word(base+16+phase*4),
                  "Muzzle offsets differ from EXE");
    }
}
}
int main(int argc,char** argv)
{
    try {
        const collision::World wall{{{200,-1000},{200,1000}}};
        elapsedShotCadence(wall);
        pauseAndResume(wall);
        catchUpLimit();
        sharedTick();
        triggersAndAmmo();
        automaticCadence();
        millisecondCadence(wall);
        automaticInterruptions();
        singleShotCooldown();
        projectileLifecycle();
        exchangeAndBlocking();
        muzzleAndImpactProjection();
        if(argc==2) originals(argv[1]);
        std::cout<<"Equipped weapon fire, active-time repeat, 20-slot lifecycle, gating and exchange passed.\n";
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
