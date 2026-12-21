// Validation only. Compare the production renderers using identical game data
// on the same SDL presentation device, including the native DOS transitions.
#pragma once
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/ui/original_hud.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/original_interactions.h"
#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace render_benchmark {
// readFrame uses four bytes per pixel. A BMP reference checks only RGB, but
// the two native presentation paths must also agree on the fourth byte.
enum class FrameChannels : std::size_t { rgb = 3, all = 4 };

inline const Uint8* frameRow(const SDL_Surface& surface, int y)
{
    return static_cast<const Uint8*>(surface.pixels) + std::size_t(y) * std::size_t(surface.pitch);
}

// The caller checks the dimensions and formats before comparing rows.
inline std::size_t frameDifferences(const SDL_Surface& cpu, const SDL_Surface& gpu,
                                    FrameChannels channels, const char* report = nullptr)
{
    std::size_t differences = 0;
    for (int y = 0; y < cpu.h; ++y) {
        const auto* p = frameRow(cpu, y);
        const auto* q = frameRow(gpu, y);
        for (int x = 0; x < cpu.w; ++x, p += 4, q += 4) {
            if (SDL_memcmp(p, q, static_cast<std::size_t>(channels)) == 0) continue;
            if (report && differences < 4)
                std::fprintf(stderr, "%s at (%d,%d) CPU %02x%02x%02x%02x GPU %02x%02x%02x%02x\n",
                             report, x, y, p[0], p[1], p[2], p[3], q[0], q[1], q[2], q[3]);
            ++differences;
        }
    }
    return differences;
}
} // namespace render_benchmark

inline bool verifyLevelPresentation(SDL_Renderer* renderer,const game_lab::Level& level,
        const Camera& camera,const std::vector<doors::Door>& doors,const wall_textures::Bank& walls,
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
        const auto expected = capture(drawCpu);
        const auto actual = capture(drawGpu);
        const bool ok = expected && actual && expected->w == actual->w && expected->h == actual->h &&
                        expected->format == actual->format && SDL_BYTESPERPIXEL(expected->format) == 4;
        const auto differences = ok ? render_benchmark::frameDifferences(
            *expected, *actual, render_benchmark::FrameChannels::all, name) : std::size_t{0};
        std::printf("PRESENTATION %s differences=%zu\n",name,differences);
        return ok && (differences==0 || SDL_SetError("Presentation mismatch: %s (%zu)",name,differences));
    };
    auto scene=[&](const char* name,const interaction::State* panel,bool showMap,extremis::PaletteTint tint) {
        return compare(name,[&]{return world(cpu,panel,showMap,tint);},[&]{return world(gpu,panel,showMap,tint);});
    };
    if(!scene("weapon-slime-infrared",nullptr,false,{0,{},true})) return false;
    const auto originalSettings = settings;
    const auto originalInstruments = instruments;
    for (unsigned aspect = 0; aspect < 4; ++aspect) {
        settings.preferences.aspectChoice = aspect;
        settings.preferences.fisheyeEnabled = (aspect & 1) != 0;
        settings.mode.nativeMax = aspect == 3;
        settings.mode.renderScale = 1 + int(aspect);
        instruments.health = 750;
        instruments.suitFlashes = 63;
        if (!scene("suit-damage",nullptr,false,{})) return false;
        interaction::State movie;
        movie.phase = interaction::Phase::Movie;
        movie.consumable = interaction::Consumable::Oxygen;
        movie.frame = 4;
        if (!scene("oxygen-movie",&movie,false,{0,{},true})) return false;
        instruments.health = 1000;
        instruments.suitFlashes = 0;
        movie.consumable = interaction::Consumable::Injector;
        movie.frame = 6;
        if (!scene("injector-movie",&movie,false,{})) return false;
        if (!scene("healed-hud",nullptr,false,{})) return false;
    }
    instruments = originalInstruments;
    settings = originalSettings;
    for(auto screen:{interaction::Screen::Inventory,interaction::Screen::Elevator,interaction::Screen::Code,
                     interaction::Screen::Supply,interaction::Screen::Weapon,interaction::Screen::Reader,
                     interaction::Screen::Cards,interaction::Screen::Codes,interaction::Screen::Plan}) {
        state.screen=screen;
        if(!scene("interaction",&state,false,{37,{63,48,0}})) return false;
    }
    if(!scene("map",nullptr,true,{}) || !scene("map-frozen",nullptr,true,{})) return false;
    bool simplified = false, enhanced = false;
    menus.setSimplifiedNamesPreference(&simplified);
    for (auto* view : {&cpu, &gpu}) {
        view->setSimplifiedNamesPreference(&simplified);
        view->setEnhancedMapPreference(&enhanced);
    }
    for (auto language : {localization::Language::English, localization::Language::Spanish,
                          localization::Language::French}) {
        const localization::ScopedLanguage locale(language);
        for (bool enabled : {false, true}) {
            simplified = enabled;
            interaction::State panel;
            panel.elevatorIndex = 17;
            panel.elevatorZone = 18;
            panel.elevatorSector = 1;
            panel.useSelection = 8;
            panel.zoneName = "F518";
            panel.contents = 0x4006;
            panel.cards = {8, 0x1006, 0x2005};
            if (!scene("level-hud", nullptr, false, {})) return false;
            for (auto screen : {interaction::Screen::Inventory, interaction::Screen::Cards,
                                interaction::Screen::Supply, interaction::Screen::Elevator,
                                interaction::Screen::Code, interaction::Screen::Plan, interaction::Screen::Codes}) {
                panel.screen = screen;
                panel.selection = screen == interaction::Screen::Inventory ? 3 : 0;
                panel.replacing = screen == interaction::Screen::Cards;
                if (screen == interaction::Screen::Codes) {
                    panel.codeZone = 12;
                    panel.notice = "CODE ZONE A012  ABFEKI";
                }
                if (!scene("campaign-panel", &panel, false, {})) return false;
            }
            enhanced = true;
            if (!scene("level-map-enhanced", nullptr, true, {})) return false;
            enhanced = false;
            if (!scene("level-map", nullptr, true, {})) return false;
        }
    }
    simplified = false;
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
