#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/gameplay/player/weapon_fire.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/render/first_person/materials/wall_animation.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/render/first_person/sprites/decorative_animation.h"
#include "extremis/ui/ambient_effects.h"
#include "extremis/world/player_collision.h"
#include "platform/sdl/video/backend_renderer.h"
#include "../src/platform/sdl/diagnostic_session.h"
#include "render_benchmark.h"

#include <SDL3/SDL.h>
#include <vortex/core/math/constants.h>
#include <vortex/platform/sdl_presentation.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using platform::sdl::diagnostics::checkSdl;
constexpr auto halfPi = vortex::math::pi/2;
struct Case {
    const char* name;
    unsigned zone;
    double x{}, y{}, angle{};
    unsigned sector{}, tick{}, phase{};
    bool benchmark{};
};
constexpr Case cases[] = {
    {"arrival",0,0,0,0,0,0,0,true},
    {"closed",0,3500,210,halfPi},
    {"partial",0,3500,210,halfPi,0,0,30},
    {"open",0,3500,210,halfPi,0,0,60},
    {"red",0,2900,985,-halfPi,5},
    {"screen",0,2900,823,-halfPi,5},
    {"screen21",0,2900,823,-halfPi,5,21},
    {"green",0,2100,1800,0,6},
    {"surge",0,2900,823,-halfPi,5,21},
    {"optics",0,2100,1800,0,6},
    {"corridor",0,3500,650,halfPi,1,13},
    {"flash",0,3500,650,halfPi,1,13},
    {"combat",0,3500,650,halfPi,1,13,0,true},
    {"bomb",0,3500,650,halfPi,1,13},
    {"wide",0,2900,823,-halfPi,5,31,0,true},
    {"flat",0,3500,210,halfPi,0,0,60},
    {"dense",11,0,0,0,0,0,0,true},
    {"gore",17},
    {"large",21,0,0,0,0,0,0,true},
    {"dark-flash",21},
    {"dark-impact",21},
    {"organic",28},
    {"return",0},
    {"post-off",2,1040,1710,.18,14},
    {"post-mid",2,1040,1710,.18,14,3},
    {"post-on",2,1040,1710,.18,14,5,0,true},
    {"indicator0",0,3500,1920,halfPi,2},
    {"indicator1",0,3500,1920,halfPi,2,1},
    {"tube0",0,2950,2050,2.63,4},
    {"tube8",0,2950,2050,2.63,4,8},
    {"tube62",0,2950,2050,2.63,4,62},
    {"columns",4,1890,1850,-2.36,8},
    {"shadow",2,1160,852,2.44,20},
    {"shadow-side",2,1156,987,2.67,20},
    {"shadow-floor",1,2890,1690,2.77,1},
    {"relay-off",1,3500,1730,halfPi,4,6},
    {"relay-on",1,3500,1730,halfPi,4,1},
    {"gate-closed",0,3500,210,halfPi},
    {"gate-partial",0,3500,210,halfPi,0,0,30},
    {"gate-open",0,3500,210,halfPi,0,0,60},
    {"tower",0,2870,2220,2.52,4},
    {"tower-left",0,2870,2220,2.52,4},
    {"tower-right",0,2870,2220,2.52,4},
    {"tower-cut",0,2870,2220,2.52,4},
    {"tubes",0,2250,1440,1.87,6},
    {"tubes-left",0,2250,1440,1.87,6},
    {"tubes-right",0,2250,1440,1.87,6},
    {"tubes-cut",0,2250,1440,1.87,6},
    {"power-before",0,3500,650,halfPi,1,13},
    {"power-out",0,3500,650,halfPi,1,13,0,true},
    {"power-after",0,3500,650,halfPi,1,13},
    {"power-night",0,3500,650,halfPi,1,13},
    {"power-flash",0,3500,650,halfPi,1,13},
    {"power-flight",0,3500,650,halfPi,1,13},
    {"power-impact",0,3500,650,halfPi,1,13},
    {"power-bomb",0,3500,650,halfPi,1,13},
    {"blood",17,0,0,0,0,0,0,true},
    {"blood-out",17},
    {"blood-flash",17},
    {"blood-restored",17},
    {"blood-shadow",17},
    {"blood-impact",17},
    {"blood-clean",17},
    {"actor",0,2870,2220,2.52,4},
    {"actor-step",0,2870,2220,2.52,4},
    {"actor-left",0,2870,2220,2.52,4},
    {"actor-right",0,2870,2220,2.52,4},
    {"actor-both",0,2870,2220,2.52,4},
    {"actor-move",0,2870,2220,2.52,4},
    {"actor-wall",0,2870,2220,2.52,4},
    {"actor-yaw",0,2870,2220,2.25,4},
    {"actor-out",0,2870,2220,2.52,4},
    {"actor-flash",0,2870,2220,2.52,4},
    {"actor-lamp",0,2250,1440,1.87,6},
    {"actor-red",0,2900,625,halfPi,5},
    {"actors",0,2870,2220,2.52,4,0,0,true},
    {"door-travel",0,3500,210,halfPi,0,0,30,true},
    {"tower-both",0,2870,2220,2.52,4},
    {"tower-low",0,2870,2220,2.52,4},
    {"tower-high",0,2870,2220,2.52,4},
    {"atilahun",2,2700,3280,-halfPi,0},
    {"lobby",2,2700,3150,halfPi,0},
    {"lobby-cut",2,2700,3150,halfPi,0},
    {"hub",2,2700,2940,-halfPi,1},
    {"junction",2,2600,2500,.55,1},
    {"crossing",2,1130,1900,0,14},
    {"central7",22,320,3100,0,1},
    {"central28",22,4700,700,0,28},
    {"central36",22,7100,2600,halfPi,36},
    {"central14",22,3400,1900,0,14},
    {"central48",22,8500,2800,0,48},
    {"central5",22,1890,1730,-halfPi,5},
    {"aisle",2,2495,3550,-halfPi,0},
    {"aisle-cut",2,2495,3550,-halfPi,0},
    {"aisle-actor",2,2495,3550,-halfPi,0},
    {"bank6",6},
    {"bank7",24},
    {"bank8",15},
    {"bank9",28},
    {"bank10",29},
    {"tower-over",0,2870,2220,2.52,4},
    {"actor-over",0,2870,2220,2.52,4}
};

bool sameRows(const SDL_Surface& a, const SDL_Surface& b, int first = 0)
{
    if (a.w != b.w || a.h != b.h || a.format != b.format) return false;
    const auto row = [](const SDL_Surface& s, int y) {
        return static_cast<const std::byte*>(s.pixels) + y*s.pitch;
    };
    for (int y = first; y < a.h; ++y)
        if (std::memcmp(row(a,y),row(b,y),std::size_t(a.w)*SDL_BYTESPERPIXEL(a.format))) return false;
    return true;
}
}

int main(int argc, char** argv) try {
    if (argc != 5 && argc != 7)
        throw std::runtime_error("lighting_validation GAME.LAB cpu|gpu OUTPUT FRAMES [WIDTH HEIGHT] (0 captures)");
    const std::filesystem::path lab = argv[1], directory = lab.parent_path()/"DATA", output = argv[3];
    const bool gpu = std::string(argv[2]) == "gpu";
    if (!gpu && std::string(argv[2]) != "cpu") throw std::runtime_error("Unknown renderer");
    const auto frames = std::stoi(argv[4]);
    if (frames < 0) throw std::runtime_error("Negative frame count");
    const int width = argc == 7 ? std::stoi(argv[5]) : 1280;
    const int height = argc == 7 ? std::stoi(argv[6]) : 720;
    if (width < 320 || width > 8192 || height < 200 || height > 8192)
        throw std::runtime_error("Invalid render dimensions");
    std::filesystem::create_directories(output);
    const platform::sdl::diagnostics::SdlSession session(SDL_INIT_VIDEO);
    vortex::presentation::Display display;
    checkSdl(display.open({"Lighting",960,540,SDL_WINDOW_HIDDEN},[&](SDL_Window* w) {
        using platform::sdl::RenderBackend;
        return platform::sdl::createBackendRenderer(w,gpu ? RenderBackend::GPU : RenderBackend::CPU);
    }));
    auto* renderer = display.renderer();
    const auto api = platform::sdl::activeGpuApi(renderer);
    checkSdl(bool(api) == gpu,"Requested renderer unavailable");
    checkSdl(vortex::presentation::changeSync(renderer,0).applied);
    VideoRenderSettings settings;
    FirstPersonRenderer view(renderer,&settings);
    view.enableRenderWorkers();
    std::cout << "case,mode,draw_p50_ms,draw_p95_ms,total_p50_ms,total_p95_ms,first_draw_ms\n";
    for (const auto& test : cases) {
        if (frames && !test.benchmark) continue;
        const std::string name = test.name;
        auto level = game_lab::loadLevel(lab,test.zone).level;
        const auto doors = doors::closedDoors(level);
        if (test.phase) level.connectionStates.at(doors.at(0).stateIndex) = doors::dos::opening | test.phase;
        auto camera = initialCamera(level);
        if (test.x) {
            camera.x = test.x;
            camera.y = test.y;
            camera.angle = test.angle;
            camera.sector = test.sector;
        }
        const auto planes = wall_textures::loadPlanes(directory,level.dalleBank,level.palBank);
        auto walls = wall_textures::load(directory,level.dalleBank,level.palBank);
        const auto animations = wall_textures::loadWallOverlays(directory,level.palBank);
        auto objects = sprites::loadScene(level,directory);
        const bool outage = name.find("power-") == 0;
        const bool tower = name.find("tower") == 0;
        const bool tubes = name.find("tubes") == 0;
        const bool blood = name.find("blood") == 0;
        const bool actorView = name.find("actor") == 0;
        const bool night = name == "optics" || name == "power-night";
        const bool post = name.find("post-") == 0;
        const bool shadow = name.find("shadow") == 0;
        const bool gate = name.find("gate-") == 0;
        const bool animateObjects = post || name.find("indicator") == 0 ||
                                     name.find("tube") == 0 || name.find("relay") == 0;
        const hud::Renderer hud(hud::load(directory,level.palBank));
        hud::State instruments;
        instruments.weapon = 3;
        instruments.firing = name == "blood-flash" || name == "actor-flash" || name == "flash" || name == "power-flash" || name == "dark-flash" || name == "combat";
        enemies::System enemies;
        enemies.load(level,directory);
        if (name == "gore" || blood) {
            enemies.setEnhancedGore(true);
            const auto actor = enemies.scene().objects.at(0);
            const auto id = enemies.sceneRecordIds().at(0);
            camera.x = actor.x;
            camera.y = actor.y - 150;
            camera.angle = halfPi;
            camera.sector = enemies.records().at(id).sector;
            const auto world = collision::staticWorld(level);
            player::Vitals vitals;
            for (int step = 0; step < 45; ++step) {
                if (step%4 == 0) enemies.hit(id,2,camera.angle);
                enemies.update(level,camera,world,vitals,1./60.,true,{},{},doors,&objects);
            }
            enemies.syncGoreSurfaces(level,doors);
            std::cerr << "Gore " << enemies.goreDecals().size() << " decals, "
                      << enemies.goreVisuals().instances().size() << " particles\n";
        }
        if (blood) {
            camera.x = 900;
            camera.y = 1210;
            camera.angle = halfPi;
            camera.postureHeight = 100;
        }
        // Diagnostic pose substitutions use native banks without changing records.
        sprites::Scene staged;
        if (actorView || name == "blood-shadow" || name == "aisle-actor") {
            staged = enemies.scene();
            auto actor = staged.objects.at(0);
            actor.x = name == "actor-step" ? 2675 : 2500;
            actor.y = name == "actor-move" ? 2220 : name == "actor-step" ? 2365 : 2300;
            if (name == "aisle-actor") { actor.x = 2510; actor.y = 3310; }
            if (name == "actor-lamp") { actor.x = 2100; actor.y = 1800; }
            if (name == "actor-red") { actor.x = 2900; actor.y = 1000; }
            if (name == "blood-shadow") { actor.x = 985; actor.y = 1470; }
            staged.objects.assign(1,actor);
            if (actorView && name != "actor-lamp" && name != "actor-red") objects.objects.clear();
            if (name == "actors") {
                for (int i=1;i<6;++i) {
                    actor.x = 2450+120*(i%3);
                    actor.y = i < 3 ? 2070 : 2230;
                    staged.objects.push_back(actor);
                }
            }
        }
        const auto* actors = !staged.objects.empty() ? &staged : (shadow || blood ? nullptr : &enemies.scene());
        player::WeaponFire weapons;
        weapons.loadGraphics(directory,level.palBank);
        auto shots = weapons.scene();
        sprites::Scene bomb;
        if (name.find("relay") == 0 || post || shadow || tower || tubes || actorView) camera.postureHeight = 100;
        if (name.find("aisle") == 0) camera.postureHeight = 100;
        if (name == "tower-left" || name == "tower-both" || name == "actor-left" || name == "actor-both") shots.objects.push_back({2500,2175,80,40,13});
        if (name == "tower-right" || name == "tower-both" || name == "actor-right" || name == "actor-yaw" ||
            name == "actor-move" || name == "actor-both") shots.objects.push_back({2545,2380,57,40,13});
        if (name == "actor-wall") shots.objects.push_back({2670,2320,83,50,13});
        if (name == "tower-over" || name == "actor-over")
            shots.objects.push_back({2500,2300,254,40,13});
        if (name == "tower-low" || name == "tower-high")
            shots.objects.push_back({2545,2380,name == "tower-low" ? 25. : 195.,40,13});
        if (name == "blood-impact" || name == "blood-shadow") shots.objects.push_back({1040,1440,92,42,13});
        if (name == "tubes-left") shots.objects.push_back({1870,1770,68,40,13});
        if (name == "tubes-right") shots.objects.push_back({2330,1770,68,40,13});
        if (name == "power-flight") shots.objects.push_back({3450,870,125,32,16});
        if (name == "power-impact") shots.objects.push_back({3450,870,125,85,13});
        // Keep the sight line to the receiving surfaces clear of actors here.
        if (shadow) {
            if (name == "shadow-floor") shots.objects.push_back({2660,1740,79,64,13});
            else shots.objects.push_back({800,1030,90,54,13});
        }
        if (name == "dark-impact") {
            shots.objects.push_back({camera.x+215*std::cos(camera.angle),
                                     camera.y+215*std::sin(camera.angle),105,85,13});
        }
        if (name == "bomb" || name == "power-bomb" || gate) {
            const auto palette = wall_textures::loadPalette(directory/("PAL"+std::to_string(level.palBank)+".PAL"));
            bomb.bank = sprites::load(directory/"BOMBE.SPR",palette);
            if (gate) bomb.objects.push_back({3470,595,0,165,1});
            else bomb.objects.push_back({camera.x,camera.y+420,0,195,1});
        }
        settings.preferences.floorAndCeiling = name != "flat";
        settings.preferences.fisheyeEnabled = name == "wide";
        settings.preferences.fovDegrees = name == "wide" ? 120 : name == "flat" ? 60 :
                                          tower || tubes || actorView || blood || name.find("aisle") == 0 ? 98 : 70;
        settings.preferences.aspectChoice = name == "wide" ? 2 : name == "flat" ? 0 : 1;
        settings.mode = {1,true,width,height,{width,height}};
        view.setRaycastLevel(level);
        std::array<vortex::presentation::FrameSurface,3> reference;
        constexpr unsigned sequence[] = {0,1,2,1,0,2};
        for (unsigned index = 0; index < (frames ? 3u : 6u); ++index) {
            const unsigned mode = sequence[index];
            settings.preferences.lighting = static_cast<LightingMode>(mode);
            const auto lamp = extremis::lampTint(level,camera.sector.value_or(~0u),camera.x,camera.y,mode != 0);
            extremis::PowerSurge circuit;
            circuit.update(9600);
            const auto before = extremis::ambientTint(lamp,circuit.tint(),night);
            const bool cut = (outage && name != "power-before") || name == "surge" || name == "lobby-cut" ||
                             name == "aisle-cut" ||
                             name == "tubes-cut" || name == "tower-cut" || name == "actor-out" ||
                             name == "actor-flash" || (blood && name != "blood" && name != "blood-clean");
            // Step the native event. The thirteenth pulse is the 57% reference.
            if (cut) for (int i = 0; i < 13; ++i) circuit.update(1);
            const auto during = extremis::ambientTint(lamp,circuit.tint(),night);
            const bool restored = name == "power-after" || name == "blood-restored";
            if (restored) {
                circuit.update(628);
                circuit.update(0);
            }
            auto tint = extremis::ambientTint(lamp,circuit.tint(),night);
            if (name == "bomb" || name == "power-bomb") {
                tint.percent = 50;
                tint.dac = {63,63,63};
            }
            sprites::DecorativeAnimation spriteClock;
            if (animateObjects && index) objects = sprites::loadScene(level,directory);
            const auto pose = [&] {
                for (unsigned j = 0; j < test.tick; ++j) spriteClock.step(objects);
            };
            if (animateObjects && index != 2 && !frames) pose();
            std::vector<double> samples, drawing;
            double firstDraw{};
            for (int n = frames ? -12 : 0; n < std::max(frames,1); ++n) {
                render_benchmark::pumpEvents("Cancelled");
                const unsigned step = frames ? unsigned(n+12) : 0;
                if (step%6 == 0) wall_animation::compose(walls,animations,animateObjects ? 0 : test.tick+step/6);
                if (animateObjects && frames && step%3 == 0) spriteClock.step(objects);
                if (frames && outage) {
                    circuit.update(1);
                    tint = extremis::ambientTint(lamp,circuit.tint(),night);
                }
                if (frames && name == "door-travel")
                    level.connectionStates.at(doors.at(0).stateIndex) = doors::dos::opening | (step%61);
                if (frames && name == "actors") {
                    for (std::size_t k=0;k<staged.objects.size();++k) {
                        auto& actor = staged.objects[k];
                        actor.x = 2450+120*(k%3)+45*std::cos(.1*step+k);
                        actor.y = (k < 3 ? 2070 : 2230)+42*std::sin(.15*step+k);
                    }
                }
                if (name == "combat" || (frames && name == "actors")) {
                    shots.objects.clear();
                    instruments.barrelPhase = step/8%4;
                    instruments.firing = step%8 == 0;
                    for (unsigned i = 0; i < 12; ++i) {
                        const auto image = i%3 == 0 ? 13u : i%2 ? 16u : 12u;
                        shots.objects.push_back({camera.x + int(i*31%160)-80,
                            camera.y+65+(i*32+step*4)%350,105.+i*5,image == 13 ? 120. : 26.,image});
                    }
                }
                view.advanceLighting(1./60);
                const auto draw = [&] {
                    return SDL_SetRenderDrawColor(renderer,0,0,0,255) && SDL_RenderClear(renderer) &&
                        view.draw(level,camera,nullptr,&walls,&doors,&planes,&objects,&hud,instruments,
                            nullptr,nullptr,&shots,actors,&enemies.effects().objects(),
                            nullptr,nullptr,tint,bomb.objects.empty() ? nullptr : &bomb,
                            name == "blood-clean" ? nullptr : &enemies.goreDecals(),&enemies.goreVisuals());
                };
                if (!frames) {
                    if (index == 2 && (name == "blood-out" || name == "power-out" || restored)) {
                        const auto target = tint;
                        tint = before;
                        checkSdl(draw());
                        checkSdl(bool(vortex::presentation::readFrame(renderer)));
                        if (restored) {
                            tint = during;
                            checkSdl(draw());
                            checkSdl(bool(vortex::presentation::readFrame(renderer)));
                        }
                        tint = target;
                    }
                    // Compare a live update with a cold start after toggling the mode.
                    if (index == 2 && (name == "screen21" || test.phase || (animateObjects && test.tick))) {
                        wall_animation::compose(walls,animations,0);
                        if (test.phase) level.connectionStates.at(doors.at(0).stateIndex) = 0;
                        checkSdl(draw());
                        checkSdl(bool(vortex::presentation::readFrame(renderer)));
                        if (animateObjects) pose();
                        else wall_animation::compose(walls,animations,test.tick);
                        if (test.phase) level.connectionStates.at(doors.at(0).stateIndex) = doors::dos::opening | test.phase;
                    }
                    checkSdl(draw());
                    auto image = vortex::presentation::readFrame(renderer);
                    checkSdl(bool(image));
                    if (reference[mode]) {
                        if (!sameRows(*reference[mode],*image))
                            throw std::runtime_error(name + " changed after switching lighting");
                        continue;
                    }
                    if (mode == 2) {
                        // Old clients tint the HUD at a proximity lamp. New clients
                        // expose the untinted instruments even inside the lamp radius.
                        if (!sameRows(*reference[1],*image,image->h*3/4) &&
                            !(lamp.percent && sameRows(*reference[0],*image,image->h*3/4)))
                            throw std::runtime_error(name + " changed the instrument panel");
                        if (name == "flat") {
                            const auto x = image->w/2, y = image->h/12;
                            const auto pixel = [=](const SDL_Surface& s) {
                                return static_cast<const std::byte*>(s.pixels) + y*s.pitch + x*4;
                            };
                            if (std::memcmp(pixel(*image),pixel(*reference[1]),4))
                                throw std::runtime_error("Flat background received lighting");
                        }
                        if (sameRows(*reference[1],*image) != night)
                            throw std::runtime_error(name + " unexpected lighting response");
                    }
                    const auto file = output/(name+"-"+std::to_string(mode)+".bmp");
                    checkSdl(SDL_SaveBMP(image.get(),file.string().c_str()));
                    reference[mode] = std::move(image);
                } else {
                    const auto begin = SDL_GetTicksNS();
                    Uint64 drawn{};
                    checkSdl(vortex::presentation::presentFrame(renderer,[&] {
                        const bool ok = draw();
                        drawn = SDL_GetTicksNS();
                        return ok;
                    }));
                    if (n == -12) firstDraw = (drawn-begin)*1e-6;
                    if (n >= 0) {
                        samples.push_back((SDL_GetTicksNS()-begin)*1e-6);
                        drawing.push_back((drawn-begin)*1e-6);
                    }
                }
            }
            if (frames) {
                std::sort(samples.begin(),samples.end());
                std::sort(drawing.begin(),drawing.end());
                std::cout << name << ',' << mode << ',' << render_benchmark::nearestRank(drawing,.5)
                          << ',' << render_benchmark::nearestRank(drawing,.95)
                          << ',' << render_benchmark::nearestRank(samples,.5)
                          << ',' << render_benchmark::nearestRank(samples,.95) << ',' << firstDraw << '\n';
            }
        }
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
