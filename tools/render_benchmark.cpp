#include "render_benchmark.h"

#include "app/diagnostics/player_debug.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/render/first_person/scene/ray_queries.h"
#include "ray_scene.h"
#include "wall_columns.h"
#include "../src/platform/sdl/diagnostic_session.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>
#include <vortex/render/first_person/planes/plane_material.h>
#include <vortex/render/first_person/planes/plane_renderer.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <ratio>
#include <stdexcept>
#include <string>
#include <vector>

namespace render_benchmark {
namespace {
using platform::sdl::diagnostics::checkSdl;
using extremis::render_detail::CameraProjection;
using extremis::render_detail::columnRay;
using extremis::render_detail::fillBackground;
using extremis::render_detail::fov;
using extremis::render_detail::originalWalls;
using vortex::first_person::WallCatalog;
using extremis::render_detail::wallHeight;
using Clock = std::chrono::steady_clock;
volatile double consumed = 0;
std::atomic<std::uint64_t> allocations{0};
SDL_malloc_func originalMalloc;
SDL_calloc_func originalCalloc;
SDL_realloc_func originalRealloc;
SDL_free_func originalFree;

void* SDLCALL countedMalloc(std::size_t size) { ++allocations; return originalMalloc(size); }
void* SDLCALL countedCalloc(std::size_t n, std::size_t size) { ++allocations; return originalCalloc(n, size); }
void* SDLCALL countedRealloc(void* pointer, std::size_t size) { ++allocations; return originalRealloc(pointer, size); }
void SDLCALL countedFree(void* pointer) { originalFree(pointer); }

double since(Clock::time_point& start)
{
    const auto now = Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - start).count();
    start = now;
    return ms;
}

void rasterizeHit(std::vector<std::uint32_t>& pixels, const CameraProjection& projection,
                  const WallCatalog& catalog, int x, const WallHit& hit)
{
    if (!std::isfinite(hit.distance)) return;
    const auto sample = catalog.sample(hit);
    const auto column = vortex::projectWall(projection.height, projection.focal,
                                             projection.eyeHeight, wallHeight, hit.distance);
    vortex::rasterizeWallColumn(pixels, projection.width, projection.height, x, hit.distance,
                                column, sample.texture, sample.textureX, sample.color);
}

// Independent stage timer. Keep upload and queue separate here so that
// verification can compare this low-level pass against the production pass.
Timings stagedFrame(Target& target, const game_lab::Level& level, const Camera& camera,
                    const wall_textures::Bank& bank, const std::vector<doors::Door>& doors,
                    const wall_textures::PlaneBank* planes, std::vector<std::uint32_t>& pixels,
                    std::vector<WallHit>& hits)
{
    Timings result{};
    auto start = Clock::now();
    checkSdl(SDL_SetRenderDrawColor(target.display.renderer(), 0, 0, 0, 255) && SDL_RenderClear(target.display.renderer()));
    result[Clear] = since(start);
    fillBackground(pixels, target.width, target.height);
    result[Background] = since(start);
    const auto projection=vortex::first_person::standardProjection(target.width,target.height,camera.angle,camera.viewHeight(),fov).columns;
    const auto focal=projection.focal;
    const auto scene=extremis::render_detail::prepareRayScene(level,camera,&doors);
    if (planes) vortex::planes::render(pixels, camera.renderPose(), {target.width, target.height, focal, projection.eyeHeight, wallHeight}, *planes, wall_textures::solRepeatPeriod);
    result[Planes] = since(start);
    for (int x = 0; x < target.width; ++x) {
        const auto direction = columnRay(projection, x);
        hits[x] = vortex::castPreparedSceneRay(scene,direction);
    }
    result[Rays] = since(start);
    const WallCatalog catalog{&bank,nullptr,originalWalls};
    for (int x = 0; x < target.width; ++x)
        rasterizeHit(pixels, projection, catalog, x, hits[x]);
    result[Walls] = since(start);
    checkSdl(SDL_UpdateTexture(target.texture.get(), nullptr, pixels.data(), target.width * 4));
    result[Upload] = since(start);
    checkSdl(SDL_RenderTexture(target.display.renderer(), target.texture.get(), nullptr, nullptr));
    result[Queue] = since(start);
    checkSdl(drawPlayerDebug(target.display.renderer(), camera));
    result[Overlay] = since(start);
    checkSdl(SDL_RenderPresent(target.display.renderer()));
    result[Present] = since(start);
    result[Total] = std::accumulate(result.begin(), result.begin() + Total, 0.0);
    return result;
}

void productionFrame(FirstPersonRenderer& production, SDL_Renderer* renderer,
                     const game_lab::Level& level, const Camera& camera, const wall_textures::Bank& bank,
                     const std::vector<doors::Door>& doors, const wall_textures::PlaneBank* planes)
{
    checkSdl(vortex::presentation::presentFrame(renderer, [&] {
        return production.draw(level, camera, nullptr, &bank, &doors, planes) &&
               drawPlayerDebug(renderer, camera);
    }));
}

void verifyOutput(Target& target, const game_lab::Level& level, const Camera& camera,
                  const wall_textures::Bank& bank, const std::vector<doors::Door>& doors,
                  const wall_textures::PlaneBank* planes, std::vector<std::uint32_t>& pixels,
                  std::vector<WallHit>& hits)
{
    if (!target.display.surface()) return; // Full framebuffer comparison on the deterministic software target.
    stagedFrame(target, level, camera, bank, doors, planes, pixels, hits);
    const auto* surface = target.display.surface();
    std::vector<std::uint8_t> baseline(std::size_t(surface->pitch) * std::size_t(target.height));
    std::memcpy(baseline.data(), surface->pixels, baseline.size());
    FirstPersonRenderer production(target.display.renderer());
    productionFrame(production, target.display.renderer(), level, camera, bank, doors, planes);
    if (std::memcmp(baseline.data(), target.display.surface()->pixels, baseline.size()))
        throw std::runtime_error("Staged benchmark differs from production renderer");
}

std::vector<double> productionSamples(Target& target, const game_lab::Level& level,
    const Camera& camera, const wall_textures::Bank& bank, const std::vector<doors::Door>& doors,
    const wall_textures::PlaneBank* planes, int frames, bool paced, std::uint64_t& allocationCount)
{
    std::vector<double> samples;
    samples.reserve(frames);
    FirstPersonRenderer production(target.display.renderer());
    auto before = allocations.load();
    for (int i = -8; i < frames; ++i) {
        pumpEvents("Benchmark interrupted by window close");
        if (i == 0) before = allocations.load();
        auto start = Clock::now();
        productionFrame(production, target.display.renderer(), level, camera, bank, doors, planes);
        if (paced) SDL_Delay(16);
        if (i >= 0) samples.push_back(since(start));
    }
    allocationCount += allocations.load() - before;
    return samples;
}

Samples measure(Target& target, const game_lab::Level& level, const Camera& camera,
                const wall_textures::Bank& bank, const std::vector<doors::Door>& doors,
                const wall_textures::PlaneBank* planes, int frames, bool paced,
                std::uint64_t& allocationCount)
{
    std::vector<std::uint32_t> pixels(std::size_t(target.width) * std::size_t(target.height));
    std::vector<WallHit> hits(target.width);
    verifyOutput(target, level, camera, bank, doors, planes, pixels, hits);
    Samples samples;
    samples.stages.reserve(frames);
    auto before = allocations.load();
    for (int i = -8; i < frames; ++i) {
        pumpEvents("Benchmark interrupted by window close");
        if (i == 0) before = allocations.load();
        const auto frame = stagedFrame(target, level, camera, bank, doors, planes, pixels, hits);
        if (i >= 0) samples.stages.push_back(frame);
    }
    allocationCount = allocations.load() - before;
    samples.production = productionSamples(target, level, camera, bank, doors, planes,
                                            frames, paced, allocationCount);
    return samples;
}

void printSamples(const Target& target, bool textured, bool open, bool paced, const Samples& samples,
                  std::uint64_t allocationCount)
{
    std::cout << SDL_GetRendererName(target.display.renderer()) << ',' << target.width << ',' << target.height
              << ',' << textured << ',' << open << ',' << paced << ',' << samples.stages.size();
    for (int stage = 0; stage < Count; ++stage) {
        double total = 0;
        for (const auto& frame : samples.stages) total += frame[stage];
        std::cout << ',' << total / samples.stages.size();
    }
    const double ms = mean(samples.production);
    auto sorted = samples.production;
    std::sort(sorted.begin(), sorted.end());
    std::cout << ',' << ms << ',' << nearestRank(sorted, 0.5) << ','
              << nearestRank(sorted, 0.95) << ',' << 1000 / ms << ','
              << allocationCount << '\n' << std::flush;
}

void surfaceMicrobench(int width, int height, const Camera& camera, const game_lab::Level& level,
                       const wall_textures::Bank& bank)
{
    const auto doors = doors::closedDoors(level);
    const auto p=vortex::first_person::standardProjection(width,height,camera.angle,camera.viewHeight(),fov).columns;
    const auto walls=extremis::render_detail::prepareRayScene(level,camera,nullptr);
    const auto scene=extremis::render_detail::prepareRayScene(level,camera,&doors);
    std::array<std::vector<int>, 2> columns;
    std::vector<WallHit> hits(width);
    for (int x = 0; x < width; ++x) {
        const auto ray = columnRay(p, x);
        const auto wall = vortex::castPreparedSceneRay(walls,ray);
        hits[x] = vortex::castPreparedSceneRay(scene,ray);
        columns[hits[x].distance < wall.distance ? 1 : 0].push_back(x);
    }
    std::vector<std::uint32_t> pixels(std::size_t(width) * std::size_t(height));
    const WallCatalog catalog{&bank,nullptr,originalWalls};
    for (int kind = 0; kind < 2; ++kind) {
        auto start = Clock::now();
        for (int frame = 0; frame < 100; ++frame) {
            for (const int x : columns[kind])
                rasterizeHit(pixels, p, catalog, x, hits[x]);
        }
        std::cerr << "surface," << width << ',' << height << ",door," << kind << ",columns,"
                  << columns[kind].size() << ",raster_ms," << since(start) / 100 << '\n';
    }
    auto start = Clock::now();
    const game_lab::Level noWalls{};
    const auto moving=extremis::render_detail::prepareRayScene(noWalls,camera,&doors);
    double checksum = 0;
    for (int frame = 0; frame < 100; ++frame) for (int x = 0; x < width; ++x) {
        const auto ray = columnRay(p, x);
        const auto hit = vortex::castPreparedSceneRay(moving,ray);
        if (std::isfinite(hit.distance)) checksum += hit.distance;
    }
    std::cerr << "door_geometry," << width << ',' << height << ",ms," << since(start) / 100 << '\n';
    consumed = checksum + pixels[pixels.size() / 2];
}

void microbench(int width, int height, const Camera& camera, const game_lab::Level& level)
{
    const auto p=vortex::first_person::standardProjection(width,height,camera.angle,camera.viewHeight(),fov).columns;
    const vortex::planes::Projection projection{width,height,p.focal,camera.viewHeight(),wallHeight};
    const auto pose=camera.renderPose();
    double checksum = 0;
    auto start = Clock::now();
    for (int i = 0; i < 100; ++i) for (int y = 0; y < height; ++y) {
        const auto row = vortex::planes::projectRow(pose, projection, y);
        if (row) checksum += row->x + row->y;
    }
    const double rows = since(start) / 100;
    for (int i = 0; i < 20; ++i) for (int y = 0; y < height; ++y) {
        const auto row = vortex::planes::projectRow(pose, projection, y);
        if (!row) continue;
        for (int x = 0; x < width; ++x) {
            const auto uv = vortex::plane_material::coordinates(row->x + x * row->stepX, row->y + x * row->stepY, 128, 128, wall_textures::solRepeatPeriod);
            checksum += uv.x + uv.y;
        }
    }
    const double coordinates = since(start) / 20;
    const auto walls=extremis::render_detail::prepareRayScene(level,camera,nullptr);
    for (int i = 0; i < 100; ++i) for (int x = 0; x < width; ++x) {
        const auto ray = columnRay(p, x);
        checksum += vortex::castPreparedSceneRay(walls,ray).distance;
    }
    const double staticRays = since(start) / 100;
    consumed = checksum;
    std::cerr << "micro," << width << ',' << height << ",projection_rows_ms," << rows
              << ",coordinates_only_ms," << coordinates << ",static_rays_ms," << staticRays << '\n';
}
} // namespace

Target createTarget(int width, int height, bool windowed)
{
    Target target;
    target.width = width;
    target.height = height;
    if (windowed) checkSdl(target.display.open({"In Extremis render benchmark (no input)",width,height},
                                            [](SDL_Window* w){return SDL_CreateRenderer(w,nullptr);}));
    else checkSdl(target.display.openSurface(width,height));
    const auto vsync=vortex::presentation::syncInterval(target.display.renderer());
    int actualWidth = 0, actualHeight = 0;
    checkSdl(SDL_GetRenderOutputSize(target.display.renderer(), &actualWidth, &actualHeight));
    if (actualWidth != width || actualHeight != height) throw std::runtime_error("Unexpected drawable pixel size");
    std::cerr << "target," << SDL_GetRendererName(target.display.renderer()) << ',' << width << ',' << height
              << ",default_vsync," << vsync.value_or(-999) << '\n';
    if (windowed) {
        const auto info=vortex::presentation::displayInfo(target.display.window(),{},false);
        std::cerr << "display_refresh_hz," << info.refreshHz
                  << ",video_driver," << SDL_GetCurrentVideoDriver() << '\n';
    }
    // Same default as main; report rather than silently forcing a different present policy.
    target.texture=vortex::presentation::createFrameTexture(target.display.renderer(),width,height);
    checkSdl(bool(target.texture));
    return target;
}

double mean(const std::vector<double>& samples)
{
    return std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size();
}
} // namespace render_benchmark

int main(int argc, char* argv[])
{
    using namespace render_benchmark;
    if (argc < 2 || argc > 5) {
        std::cerr << "Usage: render_benchmark GAME.LAB [software|window] [frames=60] [paced]\n";
        return 1;
    }
    try {
        SDL_GetMemoryFunctions(&originalMalloc, &originalCalloc, &originalRealloc, &originalFree);
        checkSdl(SDL_SetMemoryFunctions(countedMalloc, countedCalloc, countedRealloc, countedFree));
        const bool windowed = argc > 2 && std::string(argv[2]) == "window";
        const bool paced = argc > 4 && std::string(argv[4]) == "paced";
        const int frames = argc > 3 ? std::stoi(argv[3]) : 60;
        if (frames <= 0) throw std::runtime_error("Frames must be positive");
        const platform::sdl::diagnostics::SdlSession session(windowed ? SDL_INIT_VIDEO : SDL_INIT_EVENTS);
        const auto data = game_lab::loadLevel1(argv[1]);
        const auto resources = std::filesystem::path(argv[1]).parent_path() / "DATA";
        const auto bank = wall_textures::load(resources, data.level.dalleBank, data.level.palBank);
        const auto planes = wall_textures::loadPlanes(resources, data.level.dalleBank, data.level.palBank);
        const auto camera = initialCamera(data.level);
        std::cerr << "SDL," << SDL_GetVersion() << ",cpu_count," << SDL_GetNumLogicalCPUCores()
                  << ",ram_mb," << SDL_GetSystemRAM() << ",camera," << camera.x << ',' << camera.y << ',' << camera.angle << '\n';
        std::cout << std::fixed << std::setprecision(6)
                  << "backend,width,height,F,doors_open,delay16,frames,clear_ms,background_ms,planes_ms,rays_ms,walls_ms,upload_ms,queue_ms,overlay_ms,present_ms,staged_ms,production_ms,p50_ms,p95_ms,measured_fps,sdl_alloc_calls\n";
        for (const auto size : {SDL_Point{640,400}, SDL_Point{960,600}, SDL_Point{1280,800}, SDL_Point{1920,1080}}) {
            auto target = createTarget(size.x, size.y, windowed);
            if (!windowed) {
                microbench(size.x, size.y, camera, data.level);
                surfaceMicrobench(size.x, size.y, camera, data.level, bank);
            }
            for (const bool open : {false, true}) for (const bool textured : {false, true}) {
                auto level=data.level;
                const auto doors = doors::closedDoors(level);
                if (open) {
                    for (const auto& door : doors)
                        level.connectionStates.at(door.stateIndex) |= 0x0140;
                }
                std::uint64_t allocationCount = 0;
                const auto samples = measure(target, level, camera, bank, doors,
                                              textured ? &planes : nullptr, frames, paced, allocationCount);
                printSamples(target, textured, open, paced, samples, allocationCount);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Benchmark failed: " << error.what() << '\n';
        return 1;
    }
}
