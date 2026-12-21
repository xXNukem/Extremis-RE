#include "extremis/render/first_person/presentation/first_person_view.h"
#include "../materials/wall_columns.h"
#include "../scene/ray_scene.h"
#include "../scene/world_lights.h"
#include "extremis/diagnostics/shot_trace.h"
#include "extremis/gameplay/enemies/gore_palette.h"
#include "extremis/render/first_person/presentation/view_scale.h"
#include "extremis/ui/enhanced_map.h"
#include "view_layout.h"
#ifdef EXTREMIS_VORTEX_GPU
#include "gpu_view.h"
#include "platform/sdl/video/backend_renderer.h"
#endif
#ifdef EXTREMIS_DEBUG_MENU
#include "platform/sdl/video/frame_profiler.h"
#endif

#include <SDL3/SDL.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/platform/sdl_flat_view.h>
#include <vortex/render/first_person/render_workers.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <new>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace cpu = vortex::first_person;
namespace profiling = platform::sdl::video_profiling;
using extremis::render_detail::ceilingColor;
using extremis::render_detail::floorColor;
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
        ceilingColor, floorColor, [](const vortex::RayHit& hit) { return wallBaseColor(hit.type); },timing);
}


constexpr std::size_t enemyLayer = 1;
using SpriteLayers = std::array<cpu::SpriteLayer, 6>;

cpu::SpriteLayer sceneLayer(const sprites::Scene* scene, bool selfLit = false)
{
    if (!scene) return {};
    return {&scene->bank, &scene->objects, selfLit};
}

cpu::SceneStyle sceneStyle(const cpu::WallCatalog& walls, const wall_textures::PlaneBank* planes,
                           const SpriteLayers& layers, const std::vector<vortex::effects::Decal>* decals,
                           vortex::FisheyeEffect* fisheye)
{
    cpu::SceneStyle style;
    walls.bind(style);
    style.ceilingColor = ceilingColor;
    style.floorColor = floorColor;
    style.planes = planes;
    style.planeRepeat = wall_textures::solRepeatPeriod;
    style.layers = layers.data();
    // Keep the original layer indices even when only one bank is present.
    if (std::any_of(layers.begin(), layers.end(), [](const auto& layer) { return layer.bank != nullptr; }))
        style.layerCount = layers.size();
    if (decals && !decals->empty()) {
        const auto& materials = enemies::gore::alienMaterials;
        style.decals = decals;
        style.decalMaterials = materials.data();
        style.decalMaterialCount = materials.size();
    }
    style.fisheye = fisheye;
    return style;
}

std::optional<unsigned> nextEnemyTrace()
{
    if (!SDL_getenv("EXTREMIS_ENEMY_TRACE")) return {};
    // The diagnostic counts CPU frames across all views on the presentation thread.
    static unsigned frame = 0;
    constexpr unsigned period = 120;
    ++frame;
    if (frame <= period || frame % period == 0) return frame;
    return {};
}

// Repeat only postprocessing and HUD composition on the diagnostic snapshot.
// The two composers must keep distinct scratch buffers until comparison ends.
template<class PaintHud>
void traceCoverage(cpu::LayerCapture& capture, const vortex::OverlayFrame& displayed,
                   vortex::OverlayComposer& compositor, vortex::FisheyeEffect* fisheye,
                   const hud::Renderer* hud, PaintHud paintHud)
{
    const auto& request = displayed.request();
    vortex::OverlayFrame baseline;
    const auto restore = [&](auto& pixels) {
        pixels = std::move(capture.before);
        return !fisheye || fisheye->apply(pixels, request.layout.width, request.layout.height);
    };
    if (!baseline.draw(request, restore, paintHud)) return;
    const auto compose = [&](vortex::OverlayComposer& output, const vortex::OverlayFrame& frame) {
        return output.compose(request.layout, frame.world(), hud ? &frame.image() : nullptr,
                              vortex::OverlayKey::capturedWorld, hud ? &hud->border() : nullptr);
    };
    vortex::OverlayComposer comparison;
    const auto* before = compose(comparison, baseline);
    const auto* after = compose(compositor, displayed);
    if (before && after) {
        extremis::shot_trace::event("coverage", "world=%zu composed=%zu", capture.changed,
                                    cpu::LayerCapture::differences(*before, *after));
    }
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
    : renderer_(renderer), video_(video ? *video : defaultVideoSettings), profiler_(profiler),
      fisheye_(extremis::render_detail::fisheyeSettings) {}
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
    startRenderWorkers();
}

void FirstPersonRenderer::startRenderWorkers()
{
    if (workersStarted_) return;
    workersStarted_ = true;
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
    if (const auto* api = platform::sdl::activeGpuApi(renderer_)) {
        gpu_=std::make_unique<extremis::render_detail::GpuView>(renderer_);
        SDL_Log("Vortex GPU: %s", api);
    }
#endif
    overlay_.invalidate();
    lights_.reset();
    lightingSeconds_ = 0;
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
                               const interaction::State* interactionState,
                               const sprites::Scene* projectileScene, const sprites::Scene* enemyScene,
                               const std::vector<sprites::Instance>* enemyEffects,
                               const original_map::Renderer* map, const original_map::State* mapState,
                               extremis::PaletteTint tint, const sprites::Scene* bomb,
                     const std::vector<vortex::effects::Decal>* enhancedDecals,
                               const vortex::effects::ParticleVisuals* particleVisuals)
{
    const bool aliases = simplifiedNames();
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
    int outputWidth = 0, outputHeight = 0;
    if (!SDL_GetRenderOutputSize(renderer_, &outputWidth, &outputHeight)) return false;
    if (outputWidth <= 0 || outputHeight <= 0) return true;
    // Both screens replace the entire original canvas, including the corners.
    const bool fullMap=enhancedMap && hudRenderer && map && mapState;
    const bool movie=hudRenderer && interactionRenderer && interactionState &&
                     interaction::isMovie(interactionState->phase);
    if (fullMap || movie) {
        if (!pickupTexture_.prepare(renderer_,hud::width,hud::height)) return false;
        auto& canvas=overlay_.canvas(hud::width,hud::height);
        if (fullMap) {
            if (!enhanced_map::Renderer{}.draw(canvas,level,*mapState,map->interfaceFont(),aliases))
                return SDL_SetError("Invalid enhanced map framebuffer");
        } else if (!interactionRenderer->draw(canvas,*interactionState))
            return SDL_SetError("Invalid original interaction framebuffer");
        return pickupTexture_.queue(&canvas,outputWidth,outputHeight,hud::displayAspect);
    }
    const auto layout = extremis::render_detail::viewLayout(outputWidth, outputHeight,
                                                            hudRenderer != nullptr, video_);
    extremis::shot_trace::event("layout", "output=%dx%d world=%dx%d scale=%d native=%d fisheye=%d",
        outputWidth,outputHeight,layout.width,layout.height,layout.renderScale,layout.nativeMax,
        video_.preferences.fisheyeEnabled);
    const int width = layout.width, height = layout.height;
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
    const auto* particles = particleVisuals ? &particleVisuals->instances() : nullptr;
    // Keep the six borrowed layers alive through the CPU or GPU draw.
    SpriteLayers layers{{
        sceneLayer(spriteScene),
        sceneLayer(enemyScene),
        {enemyScene ? &enemyScene->bank : nullptr, enemyEffects},
        sceneLayer(bomb,true),
        {particles && !particles->empty() ? &particleVisuals->bank() : nullptr, particles},
        sceneLayer(projectileScene,true),
    }};
    const auto& preferences = video_.preferences;
    // Only the proximity wash is replaced by local world emitters.
    if (preferences.lighting == LightingMode::Vortex && tint.proximity) tint.percent = 0;
    auto style=sceneStyle(walls, preferences.floorAndCeiling ? planes : nullptr, layers, enhancedDecals,
                            preferences.fisheyeEnabled ? &fisheye_ : nullptr);

    cpu::LayerCapture capture;
    bool traceShots=false;
#ifdef EXTREMIS_DEBUG_MENU
    std::optional<profiling::FrameProfiler::Scope> hudTimer;
#endif
    bool panelSurge = false;
    const auto* border = hudRenderer ? &hudRenderer->border() : nullptr;
    const auto renderWorld=[&](auto& pixels) {
        const auto timing=renderTiming(profiler_);
        auto view=prepareProfiledScene(world,level,camera,doors,
            {width,height,camera.viewHeight(),wallHeight,horizontalFov,
             hudRenderer ? projectionReferenceWidth : 0,projectionReferenceWidth},timing);
        view.lightField = exposure;
        if (preferences.lighting == LightingMode::Vortex && !exposure && !tint.optics &&
            !provisionalTexture && !view.scene.walls.empty()) {
            try {
                if (!lights_ || &world == &live)
                    lights_ = std::make_unique<extremis::render_detail::WorldLights>(view,level);
#ifdef EXTREMIS_VORTEX_GPU
                if (gpu_) startRenderWorkers();
#endif
                lights_->prepare(view,materials,spriteScene,projectileScene,bomb,hudState,
                                 lightingSeconds_,tint.blackout,renderWorkers_.get(),enemyScene);
                if (const auto* lit = lights_->litObjects()) layers.front().objects = lit;
                // The field already accounts for power loss. Applying the black
                // DAC pulse globally would also extinguish independent effects.
                panelSurge = tint.blackout && tint.percent && tint.dac == std::array<unsigned,3>{};
            } catch (const std::exception& e) {
                lights_.reset();
                return SDL_SetError("Vortex lighting: %s",e.what());
            }
        } else lights_.reset();
#ifdef EXTREMIS_VORTEX_GPU
        if (gpu_) return gpu_->world(view,style,walls);
#endif
        const auto traceFrame = nextEnemyTrace();
        traceShots = !traceFrame && extremis::shot_trace::pixels && projectileScene &&
                     !projectileScene->objects.empty() && !mapState;
        if (traceFrame || traceShots) capture.bind(style, traceFrame ? enemyLayer : layers.size() - 1);
        bool rendered;
        if (renderWorkers_) {
#ifdef EXTREMIS_DEBUG_MENU
            profiling::FrameProfiler::Scope workerTimer(profiler_,profiling::WorkerWorld);
#endif
            rendered=renderWorkers_->render(view,style,pixels,worldBuffers_);
        } else rendered=cpu::render(view,style,pixels,worldBuffers_,timing);
        if (!rendered) return SDL_SetError("Invalid fisheye world framebuffer");
        if (traceFrame) {
            SDL_Log("ENEMY TRACE: frame=%u world=%dx%d fisheye=%d workers=%d bank_images=%zu instances=%zu projected=%zu changed_pixels=%zu",
                *traceFrame,width,height,video_.preferences.fisheyeEnabled,renderWorkers_!=nullptr,
                enemyScene?enemyScene->bank.images.size():0,enemyScene?enemyScene->objects.size():0,
                cpu::LayerCapture::projected(view,layers[enemyLayer]),capture.changed);
        }
#ifdef EXTREMIS_DEBUG_MENU
        hudTimer.emplace(profiler_,profiling::Hud);
#endif
        return true;
    };
    const auto paintHud=[&](auto& image) {
        if (!hudRenderer->draw(image,hudState)) return SDL_SetError("Invalid HUD framebuffer");
        if (aliases && map) hudRenderer->drawLevel(image, level.zoneIndex, map->interfaceFont());
        if (interactionRenderer && interactionState && !interactionRenderer->draw(image,*interactionState))
            return SDL_SetError("Invalid original interaction framebuffer");
        if (panelSurge) {
            const auto channels = extremis::tintChannels(tint,false,0);
            constexpr auto panel = hud::width * hud::viewHeight;
            auto* start = image.data()+panel;
            vortex::applyChannelTables(start,start,image.size()-panel,channels);
            surgeBorder_ = hudRenderer->border();
            auto& edges = surgeBorder_.edges;
            vortex::applyChannelTables(edges.data(),edges.data(),edges.size(),channels);
            border = &surgeBorder_;
        }
        return true;
    };
    if (!overlay_.draw(request,renderWorld,paintHud,[&](auto& image) {
        return map->draw(image,*mapState,resident,aliases) || SDL_SetError("Invalid original map framebuffer");
    })) return false;
#ifdef EXTREMIS_DEBUG_MENU
    hudTimer.reset();
#endif
    // A resumed map uses the original, untinted base on either renderer.
    if (overlay_.retainedBase() || panelSurge) tint={};
#ifdef EXTREMIS_VORTEX_GPU
    if (gpu_) return gpu_->present(overlay_,border,tint,outputWidth,outputHeight,mapState ? map : nullptr);
#endif
    if (traceShots && !capture.before.empty())
        traceCoverage(capture, overlay_, compositor_, style.fisheye, hudRenderer, paintHud);
    return presentFrame(outputWidth,outputHeight,border,tint);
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
