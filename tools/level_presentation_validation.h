// Validation only. Compare the production renderers using identical game data
// on the same SDL presentation device, including the native DOS transitions.
#pragma once
#include "extremis/render/first_person/presentation/first_person_view.h"
#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>
#include <cstdio>

inline bool verifyLevelPresentation(SDL_Renderer* renderer,const game_lab::Level& level,
        const Camera& camera,std::vector<doors::Door> doors,const wall_textures::Bank& walls,
        const sprites::Scene& sprites,const enemies::System& enemies,const hud::Renderer& hud,
        const std::filesystem::path& data) {
    VideoRenderSettings settings;
    settings.mode={1,true,1537,947,{1537,947}};
    settings.preferences.fisheyeEnabled=true;
    FirstPersonRenderer gpu(renderer,&settings),cpu(renderer,&settings);
    gpu.setRaycastLevel(level);
    interaction::Renderer menus(interaction::load(data));
    original_map::Renderer map(original_map::load(data));
    original_map::State mapState{level.zoneIndex,camera,true};
    interaction::State state{};
    hud::State instruments{};
    instruments.firing=true;
    instruments.slimePhase=12;
    auto world=[&](FirstPersonRenderer& presenter,const interaction::State* panel,bool showMap,extremis::PaletteTint tint) {
        return presenter.draw(level,camera,nullptr,&walls,&doors,nullptr,&sprites,&hud,instruments,
            &menus,panel,nullptr,&enemies.scene(),&enemies.effects().objects(),&map,showMap?&mapState:nullptr,tint,
            nullptr,&enemies.goreDecals(),&enemies.goreVisuals());
    };
    auto compare=[&](const char* name,auto drawCpu,auto drawGpu) {
        auto capture=[&](auto draw) -> vortex::presentation::FrameSurface {
            if(!SDL_SetRenderDrawColor(renderer,0,0,0,255) || !SDL_RenderClear(renderer) || !draw()) return nullptr;
            return vortex::presentation::readFrame(renderer,SDL_PIXELFORMAT_UNKNOWN);
        };
        auto a=capture(drawCpu);
        auto b=capture(drawGpu);
        size_t differences=0;
        bool ok=a && b && a->w==b->w && a->h==b->h && a->format==b->format && SDL_BYTESPERPIXEL(a->format)==4;
        if(ok) for(int y=0;y<a->h;++y) for(int x=0;x<a->w;++x) {
            auto* p=static_cast<const Uint8*>(a->pixels)+y*a->pitch+x*4;
            auto* q=static_cast<const Uint8*>(b->pixels)+y*b->pitch+x*4;
            if (SDL_memcmp(p,q,4)!=0) {
                if (differences<4) std::fprintf(stderr,
                    "%s at (%d,%d) CPU %02x%02x%02x%02x GPU %02x%02x%02x%02x\n",
                    name,x,y,p[0],p[1],p[2],p[3],q[0],q[1],q[2],q[3]);
                ++differences;
            }
        }
        std::printf("PRESENTATION %s differences=%zu\n",name,differences);
        return ok && (differences==0 || SDL_SetError("Presentation mismatch: %s (%zu)",name,differences));
    };
    auto scene=[&](const char* name,const interaction::State* panel,bool showMap,extremis::PaletteTint tint) {
        return compare(name,[&]{return world(cpu,panel,showMap,tint);},[&]{return world(gpu,panel,showMap,tint);});
    };
    if(!scene("weapon-slime-infrared",nullptr,false,{0,{},true})) return false;
    for(auto screen:{interaction::Screen::Inventory,interaction::Screen::Elevator,interaction::Screen::Code,
                     interaction::Screen::Supply,interaction::Screen::Weapon,interaction::Screen::Reader,
                     interaction::Screen::Cards,interaction::Screen::Codes,interaction::Screen::Plan}) {
        state.screen=screen;
        if(!scene("interaction",&state,false,{37,{63,48,0}})) return false;
    }
    if(!scene("map",nullptr,true,{}) || !scene("map-frozen",nullptr,true,{})) return false;
    for(auto tint:{extremis::PaletteTint{54,{63,0,0}},extremis::PaletteTint{85,{63,63,63}},
                   extremis::PaletteTint{28,{63,48,0}}}) {
        if(!scene("restore-world",nullptr,false,{})) return false;
        auto frame=cpu.frame();
        extremis::tintFrame(frame.data(),frame.data(),frame.size(),tint);
        if(!compare("death-ending-entry",[&]{return cpu.drawFrame(frame);},[&]{return gpu.drawResidentEntry(tint);})) return false;
    }
    state.phase=interaction::Phase::MovieIn;state.frame=4;
    return scene("pickup-movie",&state,false,{});
}
