#include "resource_fixture.h"
#include "test_check.h"
#include "app/session/item_session.h"
#include "extremis/audio/game_audio.h"
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/gameplay/player/continuation.h"
#include "extremis/gameplay/player/player_control.h"
#include "extremis/gameplay/player/survival_session.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <iostream>

namespace {
using extremis_test::check;
bool near(double a,double b) { return std::abs(a-b)<1e-7; }

struct Session {
    game_lab::Level level{};
    enemies::System enemies;
    player::Vitals vitals;
    Camera camera{500,500,0};
    collision::World walls;
    unsigned pushes=0;
    Session(const std::filesystem::path& directory,bool restart=false,bool blocker=false) {
        level.monsBank=level.palBank=1;level.sectors.resize(1);
        auto& sector=level.sectors[0];
        sector.vertices={{0,0},{2000,0},{2000,2000},{0,2000}};
        sector.polygons={{{0,1,2,3},0,{}}};
        // Already attacking: phase 2 triggers one shared reaction next tick.
        level.enemies={{4,0,2,1,0,700,500,0,0,0,0x8000,0,700,500}};
        if(restart) {auto e=level.enemies[0];e.phase=0;e.y=800;level.enemies.push_back(e);}
        if(blocker) {auto e=level.enemies[0];e.state=6;e.x=300;level.enemies.push_back(e);}
        enemies.load(level,directory);enemies.update(level,camera,walls,vitals,0,true);
    }
    void frame(double dt,player::Input input={},bool active=true) {
        const player::MovementConstraint bodies=[&](const Camera& before,Camera& after) {
            enemies.constrainPlayer(level,before,after,walls);
        };
        enemies.update(level,camera,walls,vitals,dt,active,[&](double seconds){
            input.blockMovement=enemies.reacting();
            player::update(camera,input,seconds,{},&walls,true,bodies);input.mouseX=0;
        },[&]{
            player::recoil(camera,walls,{},{},bodies);++pushes;
        });
    }
    void run(double duration,int fps,player::Input input={}) {
        while(duration>1e-12) {const double dt=std::min(duration,1./fps);frame(dt,input);duration-=dt;}
    }
};
void injectionUnderAttack(const std::filesystem::path& directory)
{
    const auto* checkpoint = continuation::find("CARTOON0");
    check(checkpoint, "Missing consumable checkpoint");
    Session arena(directory);
    SurvivalSession player;
    player.vitals().startWith(checkpoint->health, checkpoint->oxygen);
    player.inventory().startWith(checkpoint->inventory);
    ItemSession items;
    GameAudio audio;
    const auto advance = [&](double seconds) {
        const bool wasModal = items.modal();
        items.update(&arena.camera, true, arena.walls, player, audio, nullptr, seconds);
        const bool active = !wasModal && !items.modal();
        arena.enemies.update(arena.level, arena.camera, arena.walls, player.vitals(), seconds, active);
        player.update(seconds, active, audio);
    };
    // The enemy is one fixed step away from a real eight-step damage reaction.
    SDL_Event event{};
    event.key.windowID = 17;
    event.key.scancode = SDL_SCANCODE_Z;
    for (auto type : {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP}) {
        event.type = type;
        items.handleEvent(event, 17);
    }
    advance(0);
    for (int i = 0; i < 60; ++i) {
        advance(1.0 / 60);
        check(player.vitals().health() == 1000 && player.hudState().health == 1000,
              "Enemy undid healing during the injection movie");
        check(!player.hudState().suitFlashes, "Enemy hit the suit during playback");
    }
    advance(10.0 / 160);
    check(!items.modal(), "Movie did not return to gameplay");
    advance(0); // Resume interval.
    for (int i = 1; i <= 8; ++i) {
        advance(1.0 / 18);
        check(player.hudState().health == 1000 - 2 * i, "Lost or replayed damage after injection");
        check(player.hudState().suitFlashes == ((i & 4) ? 32u : 0u),
              "First attack after healing did not flash the helmet on the original phase");
    }
}

void cases(const std::filesystem::path& directory)
{
    for(int fps:{30,60,120}) {
        Session plain(directory);plain.run(8./18,fps);
        check(plain.pushes==8 && near(plain.camera.x,340) && near(plain.camera.y,500) &&
              plain.vitals.health()==984 && !plain.enemies.reacting(),"Eight ticks / damage / FPS differ");
        Session blocked(directory);blocked.walls={{{400,0},{400,2000}}};blocked.run(8./18,fps);
        check(near(blocked.camera.x,430.0001) && blocked.pushes==8 && blocked.vitals.health()==984,
              "Wall recoil collision or damage differs");
        Session body(directory,false,true);body.run(8./18,fps);
        check(body.camera.x>=400 && body.camera.x<401,"Recoil crossed enemy collision box");
        Session held(directory);held.frame(1./18);
        held.run(7./18,fps,{1,1,0,0,true,true});
        check(near(held.camera.x,340) && near(held.camera.y,500) && held.camera.postureHeight==100,
              "Voluntary movement not suppressed or crouch stopped");
        held.frame(1./18,{1,0});check(held.camera.x>340,"Movement stayed blocked after reaction");
        Session turning(directory);turning.run(8./18,fps,{0,0,1});
        double x=500,y=500;
        for(int i=1;i<=8;++i){x-=20*std::cos(i*1.5/18);y-=20*std::sin(i*1.5/18);}
        check(near(turning.camera.x,x) && near(turning.camera.y,y) && near(turning.camera.angle,8*1.5/18),
              "Recoil did not follow current turning angle at fixed ticks");
        Session restarted(directory,true);restarted.run(9./18,fps);
        check(restarted.pushes==9 && near(restarted.camera.x,320) && restarted.vitals.health()==982 &&
              !restarted.enemies.reacting(),"New attack failed to restart shared reaction");
        Session paused(directory);paused.frame(1./18);paused.frame(.2,{},false);
        check(paused.pushes==1 && paused.vitals.health()==998,"Inactive reaction advanced");
        paused.frame(.2);check(paused.pushes==1,"Resume applied paused time");
        paused.run(7./18,fps);check(paused.pushes==8,"Resume lost pending reaction");
    }
}
}
int main(int argc,char** argv)
{
    try {
        check(argc == 2, "Expected fixture directory");
        extremis_test::writeMonsterBank(argv[1], 1, 20, "Cannot write recoil fixture");
        injectionUnderAttack(argv[1]);
        cases(argv[1]);
        std::cout<<"Fixed-step recoil, walls/enemies, turn, crouch, restart, pause and 30/60/120 FPS passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
