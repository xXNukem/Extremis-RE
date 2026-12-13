#include <vortex/platform/sdl_flat_view.h>
#ifdef EXTREMIS_VORTEX_GPU
#include "gpu_view.h"
#include "platform/sdl/video/backend_renderer.h"
#endif
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/ui/enhanced_map.h"
#include "extremis/gameplay/enemies/gore_palette.h"
#ifdef EXTREMIS_DEBUG_MENU
#include "platform/sdl/video/frame_profiler.h" // VORTEX_DEBUG_PROFILER_V1
#endif
#include "extremis/render/first_person/presentation/view_scale.h"
#include "extremis/diagnostics/shot_trace.h"
#include "view_layout.h"
#include "../scene/ray_scene.h"
#include "../materials/wall_columns.h"
#include "vortex/render/first_person/render_workers.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <string_view>
#include <system_error>
#include <optional>

namespace {
namespace cpu = vortex::first_person;
namespace profiling = platform::sdl::video_profiling;
using extremis::render_detail::CameraProjection;
using extremis::render_detail::loadRayWorld;
using extremis::render_detail::fov;
using extremis::render_detail::wallBaseColor;
using extremis::render_detail::wallHeight;

constexpr VideoRenderSettings defaultVideoSettings{};

cpu::Timing renderTiming([[maybe_unused]] profiling::FrameProfiler* profiler)
{
#ifdef EXTREMIS_DEBUG_MENU
    if (profiler) return {profiler, SDL_GetTicksNS,
        [](void* context, cpu::Stage stage, std::uint64_t duration) {
            constexpr profiling::Stage stages[] = {
                profiling::Rays, profiling::Walls, profiling::Planes, profiling::Sprites
            };
            profiling::FrameProfiler::addSample(static_cast<profiling::FrameProfiler*>(context),
                                                stages[static_cast<unsigned>(stage)], duration);
        }};
#endif
    return {};
}

cpu::View prepareProfiledScene(cpu::RayWorld& world,const game_lab::Level& level,const Camera& camera,
                               const std::vector<doors::Door>* doors,const cpu::RayViewport& viewport,
                               cpu::Timing timing)
{
#ifdef EXTREMIS_DEBUG_MENU
    profiling::FrameProfiler::Scope geometry(static_cast<profiling::FrameProfiler*>(timing.context),
                                             profiling::Geometry);
#else
    (void)timing;
#endif
    return world.prepare(camera.renderPose(),viewport,doors,
        vortex::OpeningStateView{doors::dos::phases,level.connectionStates});
}

bool drawFlatView(SDL_Renderer* renderer, const game_lab::Level& level, const Camera& camera,
                  const std::vector<doors::Door>* doors, cpu::RayWorld& world,
                   profiling::FrameProfiler* profiler, double horizontalFov)
{
    int width = 0, height = 0;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height)) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return true;
    }
    const auto timing = renderTiming(profiler);
    const auto view=prepareProfiledScene(world,level,camera,doors,
        {width,height,camera.viewHeight(),wallHeight,horizontalFov},timing);
    return vortex::presentation::drawFlatView(renderer,view,
        0x141720ff,0x2d2722ff,[](const WallHit& hit) { return wallBaseColor(hit.type); },timing);
}

} // namespace

bool drawFirstPerson(SDL_Renderer* renderer, const game_lab::Level& level,
                     const Camera& camera, const std::vector<doors::Door>* doors)
{
    cpu::RayWorld world;
    loadRayWorld(world,level,cpu::RayIndex::scan);
    return drawFlatView(renderer, level, camera, doors, world, nullptr, fov);
}

FirstPersonRenderer::FirstPersonRenderer(SDL_Renderer* renderer,
                                         const VideoRenderSettings* video,
                                         profiling::FrameProfiler* profiler)
    : renderer_(renderer), video_(video ? *video : defaultVideoSettings), profiler_(profiler) {}
FirstPersonRenderer::~FirstPersonRenderer() = default;

#ifdef EXTREMIS_VORTEX_GPU
bool validateFirstPersonGpu(SDL_Renderer* renderer)
{
    return extremis::render_detail::GpuView::validate(renderer);
}
#endif

void FirstPersonRenderer::clearSurfacePaint()
{
#ifdef EXTREMIS_VORTEX_GPU
    if (gpu_) gpu_->clearPaint();
#endif
}

void FirstPersonRenderer::enableRenderWorkers()
{
#ifdef EXTREMIS_VORTEX_GPU
    if(platform::sdl::activeGpuApi(renderer_)) return;
#endif
    const char* setting = SDL_getenv("EXTREMIS_RENDER_WORKERS");
    if (!setting || std::string_view(setting) != "1") {
        try {
            renderWorkers_ = std::make_unique<cpu::RenderWorkers>(0);
        } catch (const std::system_error& error) {
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "VORTEX RenderWorkers: %s", error.what());
        } catch (const std::bad_alloc&) {
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "VORTEX RenderWorkers: allocation failed");
        }
    }
    if (renderWorkers_) {
        SDL_Log("VORTEX RenderWorkers: auto, %u render threads including the caller",renderWorkers_->threadCount());
    } else {
        SDL_Log("VORTEX CPU: serial, 1 render thread");
    }
}

void FirstPersonRenderer::setRaycastLevel(const game_lab::Level& level)
{
#ifdef EXTREMIS_VORTEX_GPU
    if (platform::sdl::activeGpuApi(renderer_))
    {
        gpu_=std::make_unique<extremis::render_detail::GpuView>(renderer_);
        SDL_Log("Vortex GPU: %s",platform::sdl::activeGpuApi(renderer_));
    }
#endif
    overlay_.invalidate();
    loadRayWorld(rayWorld_,level,cpu::RayIndex::automatic);
    rayLevel_=&level;
}

bool FirstPersonRenderer::draw(const game_lab::Level& level, const Camera& camera,
                               const wall_textures::Texture* provisionalTexture,
                               const wall_textures::Bank* materials,
                               const std::vector<doors::Door>* doors,
                               const wall_textures::PlaneBank* planes,
                               const sprites::Scene* spriteScene,
                               const hud::Renderer* hudRenderer, const hud::State& hudState,
                               const interaction::Renderer* interactionRenderer,
                               const interaction::State* interactionState, const sprites::Scene* projectileScene, const sprites::Scene* enemyScene, const std::vector<sprites::Instance>* enemyEffects,
                               const original_map::Renderer* map, const original_map::State* mapState,
                               extremis::PaletteTint tint, const sprites::Scene* bomb,
                     const std::vector<vortex::effects::Decal>* enhancedDecals,
                               const vortex::effects::ParticleVisuals* particleVisuals)
{
    const bool enhancedMap=enhancedMapPreference_ && *enhancedMapPreference_;
    // Unbound levels may be edited in place between frames.
    cpu::RayWorld live;
    auto& world=rayLevel_==&level ? rayWorld_ : live;
    if (&world==&live) loadRayWorld(live,level,cpu::RayIndex::scan);
    const double horizontalFov=video_.preferences.fovDegrees*vortex::math::pi/180.0;
    if (!provisionalTexture && !materials && !planes && !spriteScene && !projectileScene && !hudRenderer) {
        return drawFlatView(renderer_, level, camera, doors, world, profiler_, horizontalFov);
    }
    if (provisionalTexture && !vortex::validTexture(*provisionalTexture)) {
        return SDL_SetError("Invalid wall texture dimensions or pixel count");
    }
    int width = 0, height = 0;
    if (!SDL_GetRenderOutputSize(renderer_, &width, &height)) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return true;
    }
    const int outputWidth = width, outputHeight = height;
    // Both screens replace the entire original canvas, including the corners.
    const bool fullMap=enhancedMap && hudRenderer && map && mapState;
    const bool pickup=hudRenderer && interactionRenderer && interactionState &&
                      interaction::isPickupMovie(interactionState->phase);
    if (fullMap || pickup) {
        if (!pickupTexture_.prepare(renderer_,hud::width,hud::height)) return false;
        auto& canvas=overlay_.canvas(hud::width,hud::height);
        if (fullMap) {
            if (!enhanced_map::Renderer{}.draw(canvas,level,*mapState,map->interfaceFont()))
                return SDL_SetError("Invalid enhanced map framebuffer");
        } else if (!interactionRenderer->draw(canvas,*interactionState))
            return SDL_SetError("Invalid original interaction framebuffer");
        return pickupTexture_.queue(&canvas,outputWidth,outputHeight,4.f/3);
    }
    const auto layout = extremis::render_detail::viewLayout(outputWidth, outputHeight,
                                                            hudRenderer != nullptr, video_);
    extremis::shot_trace::event("layout", "output=%dx%d world=%dx%d scale=%d native=%d fisheye=%d",
        outputWidth,outputHeight,layout.width,layout.height,layout.renderScale,layout.nativeMax,
        video_.preferences.fisheyeEnabled);
    width = layout.width;
    height = layout.height;
    const int projectionReferenceWidth = layout.projectionReferenceWidth;
#ifdef EXTREMIS_VORTEX_GPU
    const bool resident=bool(gpu_);
#else
    constexpr bool resident=false;
#endif
    const auto key=resident ? vortex::OverlayKey::zero : vortex::OverlayKey::capturedWorld;
    const vortex::OverlayRequest request{extremis::displayProfile.overlay(layout),
        hudRenderer ? std::optional{key} : std::nullopt,bool(hudRenderer && map && mapState),layout.renderScale};
    const cpu::WallCatalog walls{materials,provisionalTexture,extremis::render_detail::originalWalls};
    cpu::SceneStyle style;
    walls.bind(style);
    style.ceilingColor = vortex::packOpaqueRgb(20, 23, 32);
    style.floorColor = vortex::packOpaqueRgb(45, 39, 34);
    style.planes = video_.preferences.floorAndCeiling ? planes : nullptr;
    style.planeRepeat = wall_textures::solRepeatPeriod;

    std::array<cpu::SpriteLayer, 6> layers{{
        {spriteScene ? &spriteScene->bank : nullptr, spriteScene ? &spriteScene->objects : nullptr},
        {enemyScene ? &enemyScene->bank : nullptr, enemyScene ? &enemyScene->objects : nullptr},
        {enemyScene ? &enemyScene->bank : nullptr, enemyEffects},
        {bomb ? &bomb->bank : nullptr, bomb ? &bomb->objects : nullptr},
        // Vortex sprite renderer handles particle Z/depth and parallel rows.
        {particleVisuals && !particleVisuals->instances().empty() ? &particleVisuals->bank() : nullptr,
         particleVisuals ? &particleVisuals->instances() : nullptr},
        {projectileScene ? &projectileScene->bank : nullptr,
         projectileScene ? &projectileScene->objects : nullptr},
    }};
    style.layers = layers.data();
    style.layerCount = spriteScene || enemyScene || projectileScene || bomb ||
        (particleVisuals && !particleVisuals->instances().empty()) ? layers.size() : 0;
    // The Vortex renderer owns surface projection, depth and worker scheduling.
    // Disabled/empty effects bypass that pass entirely.
    const auto& slime=enemies::gore::alienMaterials;
    if (enhancedDecals && !enhancedDecals->empty()) {
        style.decals=enhancedDecals;
        style.decalMaterials=slime.data();
        style.decalMaterialCount=slime.size();
    }

    if (video_.preferences.fisheyeEnabled) style.fisheye = &fisheye_;
    cpu::LayerCapture capture;
    bool traceShots=false;
#ifdef EXTREMIS_DEBUG_MENU
    std::optional<profiling::FrameProfiler::Scope> hudTimer;
#endif
    const auto renderWorld=[&](auto& pixels) {
        const auto timing=renderTiming(profiler_);
        const auto view=prepareProfiledScene(world,level,camera,doors,
            {width,height,camera.viewHeight(),wallHeight,horizontalFov,
             hudRenderer ? projectionReferenceWidth : 0,projectionReferenceWidth},timing);
#ifdef EXTREMIS_VORTEX_GPU
        if (gpu_) return gpu_->world(view,style,walls);
#endif
        static unsigned enemyTraceFrame=0;
        const bool traceEnemies=SDL_getenv("EXTREMIS_ENEMY_TRACE") &&
            (++enemyTraceFrame<=120 || enemyTraceFrame%120==0);
        traceShots=!traceEnemies && extremis::shot_trace::pixels && projectileScene &&
                   !projectileScene->objects.empty() && !mapState;
        if (traceEnemies || traceShots) capture.bind(style,traceEnemies ? 1 : layers.size()-1);
        bool rendered;
        if (renderWorkers_) {
#ifdef EXTREMIS_DEBUG_MENU
            profiling::FrameProfiler::Scope workerTimer(profiler_,profiling::WorkerWorld);
#endif
            rendered=renderWorkers_->render(view,style,pixels,worldBuffers_);
        } else rendered=cpu::render(view,style,pixels,worldBuffers_,timing);
        if (!rendered) return SDL_SetError("Invalid fisheye world framebuffer");
        if (traceEnemies) {
            SDL_Log("ENEMY TRACE: frame=%u world=%dx%d fisheye=%d workers=%d bank_images=%zu instances=%zu projected=%zu changed_pixels=%zu",
                enemyTraceFrame,width,height,video_.preferences.fisheyeEnabled,renderWorkers_!=nullptr,
                enemyScene?enemyScene->bank.images.size():0,enemyScene?enemyScene->objects.size():0,
                cpu::LayerCapture::projected(view,layers[1]),capture.changed);
        }
#ifdef EXTREMIS_DEBUG_MENU
        hudTimer.emplace(profiler_,profiling::Hud);
#endif
        return true;
    };
    const auto paintHud=[&](auto& image) {
        if (!hudRenderer->draw(image,hudState)) return SDL_SetError("Invalid HUD framebuffer");
        if (interactionRenderer && interactionState && !interactionRenderer->draw(image,*interactionState))
            return SDL_SetError("Invalid original interaction framebuffer");
        return true;
    };
    if (!overlay_.draw(request,renderWorld,paintHud,[&](auto& image) {
        return map->draw(image,*mapState,resident) || SDL_SetError("Invalid original map framebuffer");
    })) return false;
#ifdef EXTREMIS_DEBUG_MENU
    hudTimer.reset();
#endif
    // A resumed map uses the original, untinted base on either renderer.
    if (overlay_.retainedBase()) tint={};
#ifdef EXTREMIS_VORTEX_GPU
    if (gpu_) return gpu_->present(overlay_,hudRenderer,tint,outputWidth,outputHeight,mapState ? map : nullptr);
#endif
    if (traceShots && !capture.before.empty()) {
        // Compare both downstream images without touching the displayed one.
        vortex::OverlayFrame baseline;
        if (baseline.draw(request,[&](auto& pixels) {
            pixels=std::move(capture.before);
            return !style.fisheye || style.fisheye->apply(pixels,width,height);
        },paintHud,[](auto&){return true;})) {
            const auto* border=hudRenderer ? &hudRenderer->border() : nullptr;
            vortex::OverlayComposer comparison;
            const auto* a=comparison.compose(request.layout,baseline.world(),
                hudRenderer ? &baseline.image() : nullptr,key,border);
            const auto* b=compositor_.compose(request.layout,overlay_.world(),
                hudRenderer ? &overlay_.image() : nullptr,key,border);
            if (a && b) extremis::shot_trace::event("coverage", "world=%zu composed=%zu",
                capture.changed,cpu::LayerCapture::differences(*a,*b));
        }
    }
    return presentFrame(outputWidth,outputHeight,hudRenderer,tint);
}

const std::vector<std::uint32_t>& FirstPersonRenderer::frame() const
{
    return overlay_.image();
}

bool FirstPersonRenderer::drawResidentEntry(extremis::PaletteTint tint,unsigned fade,bool logical)
{
#ifdef EXTREMIS_VORTEX_GPU
    int w{},h{};
    return hasResidentFrame() && SDL_GetRenderOutputSize(renderer_,&w,&h) &&
           gpu_->present(overlay_,nullptr,tint,w,h,nullptr,true,fade,logical);
#else
    (void)tint;(void)fade;(void)logical;
    return false;
#endif
}
