#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/resources/sector_coordinates.h"
#include "extremis/ui/ambient_effects.h"
#include "extremis/world/player_collision.h"
#include "level_presentation_validation.h"
#include "platform/sdl/video/backend_renderer.h"
#include "platform/sdl/video/frame_profiler.h"
#include "ray_scene.h"
#include "render_benchmark.h"
#include "view_layout.h"
#include "../src/platform/sdl/diagnostic_session.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace profiling = platform::sdl::video_profiling;
using extremis::render_detail::StaticRayGrid;
using extremis::render_detail::columnRay;
using extremis::render_detail::fov;
using extremis::render_detail::pi;
using extremis::render_detail::prepareRayScene;
using extremis::render_detail::viewLayout;
using platform::sdl::diagnostics::checkSdl;
using render_benchmark::nearestRank;

struct ProfileStage {
    profiling::Stage id;
    const char* column;
};
constexpr std::array<ProfileStage, 8> stages{{
    {profiling::Geometry, "geometry"}, {profiling::Rays, "ray"}, {profiling::Walls, "wall"},
    {profiling::Planes, "planes"}, {profiling::Sprites, "sprite_fish"}, {profiling::Hud, "hud"},
    {profiling::Composition, "compose"}, {profiling::Queue, "upload_queue"}
}};

void printHeader(bool profile)
{
    std::cout << std::fixed << std::setprecision(4)
              << "level,preset,world_w,world_h,view,planes,fisheye,vsync,static,dynamic,"
                 "static_candidates_per_ray,grid,grid_bytes,wall_distance_p50,objects,enemies,enemy_sprites";
    const auto columns = [](const char* name) {
        std::cout << ',' << name << "_p50," << name << "_p95," << name << "_p99";
    };
    for (const char* name : {"queue", "present", "total"}) columns(name);
    if (profile) {
        for (const auto& stage : stages) columns(stage.column);
    }
    std::cout << '\n';
}

void printPercentiles(std::vector<double>& samples)
{
    std::sort(samples.begin(), samples.end());
    for (double p : {0.50, 0.95, 0.99})
        std::cout << ',' << nearestRank(samples, p);
}

double medianWallDepth(const vortex::PreparedRayScene& scene, double heading)
{
    std::array<double, 9> depths{};
    for (unsigned x = 0; x < depths.size(); ++x) {
        const double ray = heading + (double(x) / 4 - 1) * fov / 2;
        const auto hit = vortex::castPreparedSceneRay(scene, {std::cos(ray), std::sin(ray)});
        depths[x] = std::isfinite(hit.distance) ? hit.distance : 0;
    }
    std::sort(depths.begin(), depths.end());
    return depths[depths.size() / 2];
}

// Pick an interior polygon centre whose view has the longest median wall depth.
Camera openView(const game_lab::Level& level, const std::vector<doors::Door>& doors)
{
    Camera best;
    double bestDistance=0;
    for (unsigned index=0; index<level.sectors.size(); ++index) {
        const auto& sector=level.sectors[index];
        for (const auto& polygon:sector.polygons) {
            if (polygon.vertices.empty()) continue;
            Camera pose;
            pose.sector=index;
            for (const auto vertex:polygon.vertices) {
                const auto point=game_lab::worldVertex(sector,vertex);
                pose.x+=point.x;
                pose.y+=point.y;
            }
            pose.x/=polygon.vertices.size();
            pose.y/=polygon.vertices.size();
            if (!collision::insidePolygon({pose.x,pose.y},sector,polygon)) continue;
            const auto scene=prepareRayScene(level,pose,&doors);
            for (int heading=0;heading<8;++heading) {
                pose.angle=heading*pi/4;
                const double distance = medianWallDepth(scene, pose.angle);
                if (distance > bestDistance) {
                    bestDistance = distance;
                    best=pose;
                }
            }
        }
    }
    if (!best.sector) throw std::runtime_error("No open view found");
    return best;
}

bool matchesReference(const SDL_Surface& actual, const char* path)
{
    using vortex::presentation::FrameSurface;
    const FrameSurface file(SDL_LoadBMP(path));
    const FrameSurface reference(file ? SDL_ConvertSurface(file.get(), SDL_PIXELFORMAT_RGBA32) : nullptr);
    if (!reference || reference->w != actual.w || reference->h != actual.h) return false;

    for (int y = 0; y < actual.h; ++y) {
        const auto* row = render_benchmark::frameRow(*reference, y);
        const auto* result = render_benchmark::frameRow(actual, y);
        for (int x = 0; x < actual.w; ++x, row += 4, result += 4) {
            if (SDL_memcmp(row, result, 3) == 0) continue;
            std::cerr << "Reference mismatch at " << x << ',' << y << '\n';
            return false;
        }
    }
    return true;
}

void compareFrames(SDL_Surface& expected, SDL_Surface& actual, const std::string& preset,
                   const char* view, bool planes, bool fisheye)
{
    if (expected.w != actual.w || expected.h != actual.h)
        throw std::runtime_error("Mismatched capture dimensions");
    const auto differences = render_benchmark::frameDifferences(
        expected, actual, render_benchmark::FrameChannels::rgb);
    std::cerr << "COMPARE " << preset << " " << view << " " << planes << " " << fisheye
              << " differences=" << differences << "/" << std::size_t(actual.w) * std::size_t(actual.h) << "\n";
    if (differences) {
        if (const char* directory = SDL_getenv("EXTREMIS_CAPTURE_DIR")) {
            const auto base = std::filesystem::path(directory) /
                (preset + "-" + view + "-" + std::to_string(planes) + "-" + std::to_string(fisheye));
            SDL_SaveBMP(&expected, (base.string() + "-cpu.bmp").c_str());
            SDL_SaveBMP(&actual, (base.string() + "-gpu.bmp").c_str());
        }
    }
    if (const char* path = SDL_getenv("EXTREMIS_FRAME_REFERENCE")) {
        if (!matchesReference(actual, path) || differences)
            throw std::runtime_error("Original frame comparison failed");
    }
}

void profileUpdates(const game_lab::Level& level, const Camera& camera, const Camera& open,
                    const enemies::System& enemies, const std::vector<doors::Door>& doors,
                    const sprites::Scene& objects, int frames, int repeats)
{
    const auto world=collision::staticWorld(level);
    for (int view=0;view<2;++view) {
        const auto& pose=view?open:camera;
        for (int run=0;run<repeats;++run) {
            auto actors=enemies;
            player::Vitals vitals;
            actors.update(level,pose,world,vitals,0.,true);
            std::vector<double> updates;
            updates.reserve(std::size_t(frames));
            for (int i=0;i<frames;++i) {
                const auto start=SDL_GetTicksNS();
                actors.update(level,pose,world,vitals,1./60.,true,{},{},doors,&objects);
                updates.push_back((SDL_GetTicksNS()-start)*1e-6);
            }
            std::sort(updates.begin(),updates.end());
            std::cerr << "Enemy update (ms) " << (view?"open":"arrival") << ' '
                      << nearestRank(updates, .50) << ' '
                      << nearestRank(updates, .95)
                      << " health=" << vitals.health() << '\n';
        }
    }
}

std::string selectResolution(VideoRenderSettings& settings, SDL_Point size)
{
    const bool native = size.x != 320;
    settings.preferences.aspectChoice = native ? 3 : 0;
    settings.mode = {1, native, size.x, size.y, {size.x, size.y}};
    return std::to_string(size.x) + "x" + std::to_string(size.y);
}

void measure(SDL_Renderer* renderer, const game_lab::Level& level, const Camera& camera,
             const std::vector<doors::Door>& doors, const wall_textures::Bank& walls,
             const wall_textures::PlaneBank* planes, const sprites::Scene& objects,
             const enemies::System& enemies, const hud::Renderer& hud, const VideoRenderSettings& settings,
             const std::string& preset, const char* view, int frames, bool profile,extremis::PaletteTint tint={})
{
    profiling::FrameProfiler profiler;
    FirstPersonRenderer firstPerson(renderer, &settings, profile ? &profiler : nullptr);
    firstPerson.enableRenderWorkers();
    firstPerson.setRaycastLevel(level);
    int width=0, height=0;
    const auto interval=vortex::presentation::syncInterval(renderer);
    checkSdl(SDL_GetRenderOutputSize(renderer,&width,&height) && interval.has_value());
    const int sync=*interval;
    const auto layout=viewLayout(width,height,true,settings);
    std::array<std::vector<double>, 3 + stages.size()> samples;
    for (auto& values:samples) values.reserve(std::size_t(frames));
    const auto draw = [&](FirstPersonRenderer& presenter) {
        return presenter.draw(level, camera, nullptr, &walls, &doors, planes, &objects, &hud, {},
                              nullptr, nullptr, nullptr, &enemies.scene(), &enemies.effects().objects(),
                              nullptr, nullptr, tint, nullptr, &enemies.goreDecals(), &enemies.goreVisuals());
    };
    for (int i = -12; i < frames; ++i) {
        render_benchmark::pumpEvents("Benchmark interrupted");
        if (profile) profiler.beginFrame();
        const auto start=SDL_GetTicksNS();
        Uint64 queued=0;
        checkSdl(vortex::presentation::presentFrame(renderer,[&] {
            const bool ok = draw(firstPerson);
            queued=SDL_GetTicksNS();
            return ok;
        }));
        const auto presented=SDL_GetTicksNS();
        if (i<0) continue;
        samples[0].push_back((queued-start)*1e-6);
        samples[1].push_back((presented-queued)*1e-6);
        samples[2].push_back((presented-start)*1e-6);
        if (profile)
            for (std::size_t stage=0; stage<stages.size(); ++stage)
                samples[3+stage].push_back(profiler.frameSamplesNs()[stages[stage].id]*1e-6);
    }

    if (SDL_getenv("EXTREMIS_COMPARE_GPU")) {
        const auto capture = [&](FirstPersonRenderer& presenter) {
            checkSdl(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer));
            checkSdl(draw(presenter));
            auto rgba = vortex::presentation::readFrame(renderer);
            checkSdl(bool(rgba));
            return rgba;
        };
        FirstPersonRenderer cpu(renderer, &settings);
        const auto expected = capture(cpu);
        const auto actual = capture(firstPerson);
        compareFrames(*expected, *actual, preset, view, bool(planes), settings.preferences.fisheyeEnabled);
    }

    // Inspect candidates outside the timed presentation loop.
    StaticRayGrid grid(level);
    const auto scene=prepareRayScene(level,camera,&doors);
    const auto backtrack=grid.backtrack(camera);
    const auto projection=vortex::first_person::standardProjection(layout.width,layout.height,
        camera.angle,camera.viewHeight(),fov,layout.projectionReferenceWidth).columns;
    std::size_t candidates=0;
    std::vector<double> distances;
    for (int x=0; x<layout.width; ++x) {
        std::size_t tested=0;
        const auto hit=grid.cast(scene,camera,columnRay(projection,x),backtrack,nullptr,&tested);
        candidates+=tested;
        if (std::isfinite(hit.distance)) distances.push_back(hit.distance);
    }
    std::sort(distances.begin(),distances.end());
    std::cout << unsigned(level.zoneIndex)+1 << ',' << preset << ',' << layout.width << ',' << layout.height
              << ',' << view << ',' << bool(planes) << ',' << settings.preferences.fisheyeEnabled << ',' << sync
              << ',' << scene.walls.size() << ',' << scene.dynamicSurfaces.size()
              << ',' << double(candidates)/layout.width << ',' << grid.valid() << ',' << grid.bytes()
              << ',' << (distances.empty()?0:distances[distances.size()/2])
              << ',' << objects.objects.size() << ',' << enemies.records().size()
              << ',' << enemies.scene().objects.size();
    for (auto& values : samples) {
        if (!values.empty()) printPercentiles(values);
    }
    std::cout << std::endl;
}
} // namespace

int main(int argc,char** argv)
{
    if (argc!=7) {
        std::cerr << "Usage: level_render_benchmark GAME.LAB software|window|fullscreen LEVEL FRAMES REPEATS throughput|profile|sync|integration|presentation|audit\n";
        return 1;
    }
    try {
        const std::string_view target = argv[2];
        const bool fullscreen=target=="fullscreen";
        const bool windowed=fullscreen || target=="window";
        const int levelNumber = std::stoi(argv[3]);
        const int frames = std::stoi(argv[4]);
        const int repeats = std::stoi(argv[5]);
        const std::string_view mode = argv[6];
        if (levelNumber < 1 || levelNumber > 30 || frames < 1 || repeats < 1)
            throw std::runtime_error("Use a level from 1 to 30 and positive frame and repeat counts");
        const int zone = levelNumber - 1;
        const bool profile = mode == "profile";
        const bool bothViews = profile || mode == "throughput";
        if ((!windowed && target != "software") ||
            (!bothViews && mode != "sync" && mode != "integration" && mode != "presentation" && mode != "audit"))
            throw std::runtime_error("Unknown benchmark target or measurement mode");
#ifndef EXTREMIS_DEBUG_MENU
        if (profile) throw std::runtime_error("Profile requires a build with EXTREMIS_DEBUG_MENU");
#endif
        const platform::sdl::diagnostics::SdlSession session(windowed ? SDL_INIT_VIDEO : SDL_INIT_EVENTS);
        vortex::presentation::Display output;
        if (windowed) {
            checkSdl(output.open({"Extremis render benchmark",960,600,
                    (fullscreen?SDL_WINDOW_FULLSCREEN:0) | SDL_WINDOW_HIGH_PIXEL_DENSITY},
                    [](SDL_Window* w){return platform::sdl::createBackendRenderer(w);}));
        } else checkSdl(output.openSurface(1920,1080));
        auto* renderer=output.renderer();
        const char* backend=SDL_getenv("EXTREMIS_RENDER_BACKEND");
        if ((mode=="presentation" || (SDL_getenv("EXTREMIS_FRAME_REFERENCE") && backend &&
            std::string_view(backend)=="gpu")) && !platform::sdl::activeGpuApi(renderer))
            throw std::runtime_error("Presentation validation requires an active Vortex GPU backend");
        const auto defaultSync=vortex::presentation::syncInterval(renderer);
        checkSdl(defaultSync.has_value());
        const auto info=vortex::presentation::displayInfo(output.window(),{},true,vortex::presentation::DisplayBasis::current);
        const auto maxW=info.maximum.width,maxH=info.maximum.height;
        std::cerr << "SDL " << SDL_GetVersion() << ' ' << SDL_GetRendererName(renderer)
                  << " default_sync=" << *defaultSync << " Hz=" << info.refreshHz
                  << " max=" << maxW << 'x' << maxH << '\n';
        auto data=game_lab::loadLevel(argv[1],zone);
        auto& level=data.level;
        if (zone==22) level.playerStart=game_lab::PlayerStart{1,320,300,0}; // Campaign shuttle arrival.
        auto camera=initialCamera(level);
        const auto directory=std::filesystem::path(argv[1]).parent_path()/"DATA";
        const auto walls=wall_textures::load(directory,level.dalleBank,level.palBank);
        const auto planes=wall_textures::loadPlanes(directory,level.dalleBank,level.palBank);
        const auto objects=sprites::loadScene(level,directory);
        const hud::Renderer hud(hud::load(directory,level.palBank));
        const auto doors=doors::closedDoors(level);
        enemies::System enemies;
        enemies.load(level,directory);
        std::cerr << "Camera " << camera.x << ',' << camera.y << ',' << camera.angle << '\n';
        const auto open = bothViews ? openView(level, doors) : camera;
        std::cerr << "Open camera " << open.x << ',' << open.y << ',' << open.angle
                  << " sector=" << open.sector.value_or(0) << '\n';
        if (profile) profileUpdates(level, camera, open, enemies, doors, objects, frames, repeats);
        printHeader(profile);
        VideoRenderSettings settings;
        const auto run = [&](const Camera& pose, bool withPlanes, const std::string& preset,
                             const char* view, extremis::PaletteTint tint = {}) {
            measure(renderer, level, pose, doors, walls, withPlanes ? &planes : nullptr, objects, enemies,
                    hud, settings, preset, view, frames, profile, tint);
        };
        if (mode == "audit") {
            if (!doors.empty()) level.connectionStates.at(doors.front().stateIndex) = doors::dos::opening | 30;
            settings.preferences.fisheyeEnabled = true;
            run(camera, true, "audit", "arrival");
        } else if (mode == "presentation") {
            checkSdl(verifyLevelPresentation(renderer, level, camera, doors, walls, objects, enemies, hud, directory));
        } else if (mode=="integration") {
            checkSdl(vortex::presentation::changeSync(renderer,0).applied);
            enemies.setEnhancedGore(true);
            const auto world = collision::staticWorld(level);
            player::Vitals vitals;
            if (zone == 17) {
                // Place the camera near a real actor, in its sector, and face it.
                const auto& actor = enemies.scene().objects.at(0);
                const auto record = enemies.sceneRecordIds().at(0);
                camera.x = actor.x;
                camera.y = actor.y - 150;
                camera.angle = pi / 2;
                camera.sector = enemies.records().at(record).sector;
            }
            struct Phase {
                const char* name;
                unsigned ticks;
                bool impacts;
                extremis::PaletteTint tint;
            };
            constexpr std::array<Phase, 3> phases{{
                {"clean", 0, false, {}},
                {"impact", 240, true, {23, {63, 0, 0}, false}},
                {"settled", 180, false, {0, {}, true}}
            }};
            for (std::size_t stage = 0; stage < phases.size(); ++stage) {
                const auto& phase = phases[stage];
                for (unsigned tick = 0; tick < phase.ticks; ++tick) {
                    const auto& ids = enemies.sceneRecordIds();
                    if (phase.impacts && tick % 4 == 0 && !ids.empty())
                        enemies.hit(ids[(tick / 12) % ids.size()], 2, camera.angle);
                    enemies.update(level, camera, world, vitals, 1. / 60., true, {}, {}, doors, &objects);
                }
                std::cerr << "STATE " << stage << " decals=" << enemies.goreDecals().size()
                          << " particles=" << enemies.goreVisuals().instances().size() << '\n';
                for (const auto size : {SDL_Point{320, 200}, SDL_Point{1920, 1080}, SDL_Point{maxW, maxH}}) {
                    const auto preset = selectResolution(settings, size);
                    for (bool fish : {false, true}) {
                        settings.preferences.fisheyeEnabled = fish;
                        run(camera, true, preset, phase.name, phase.tint);
                    }
                }
            }
        } else if (mode == "sync") {
            settings.preferences.aspectChoice = 0;
            for (int i = 0; i < repeats; ++i) {
                for (int interval : {*defaultSync, 1, 0}) {
                    checkSdl(vortex::presentation::changeSync(renderer, interval).applied);
                    run(camera, true, "sync", "arrival");
                }
            }
        } else {
            checkSdl(vortex::presentation::changeSync(renderer, 0).applied);
            std::vector<SDL_Point> sizes{{320, 200}, {1280, 720}, {1920, 1080}};
            if (maxW > 0 && maxH > 0 && (maxW != 1920 || maxH != 1080)) sizes.push_back({maxW, maxH});
            const auto measureSizes = [&](const Camera& pose, const char* view) {
                for (const auto size : sizes) {
                    const auto preset = selectResolution(settings, size);
                    for (bool floor : {false, true}) {
                        for (bool fish : {false, true}) {
                            settings.preferences.fisheyeEnabled = fish;
                            run(pose, floor, preset, view);
                        }
                    }
                }
            };
            for (int i = 0; i < repeats; ++i) {
                measureSizes(camera, "arrival");
                measureSizes(open, "open");
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
