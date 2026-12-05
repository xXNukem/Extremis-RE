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
#include "extremis/gameplay/enemies/gore_palette.h"
#ifdef EXTREMIS_DEBUG_MENU
#include "platform/sdl/video/frame_profiler.h" // VORTEX_DEBUG_PROFILER_V1
#endif
#include "extremis/ui/frame_composition.h"
#include "extremis/diagnostics/shot_trace.h"
#include "view_layout.h"
#include "../scene/ray_scene.h"
#include "../materials/wall_columns.h"
#include "vortex/render/first_person/render_workers.h"
#include "vortex/render/first_person/sprites/sprite_renderer.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <string_view>
#include <system_error>
#include <thread>

namespace {
namespace cpu = vortex::first_person;
namespace profiling = platform::sdl::video_profiling;
using extremis::render_detail::CameraProjection;
using extremis::render_detail::StaticRayGrid;
using extremis::render_detail::fov;
using extremis::render_detail::prepareRayScene;
using extremis::render_detail::wallBaseColor;
using extremis::render_detail::wallHeight;
using vortex::ProjectedColumn;
using vortex::distanceShade;

constexpr VideoRenderSettings defaultVideoSettings{};

bool drawBackground(SDL_Renderer* renderer, int width, int height)
{
    const float split = float((height + 1) / 2);
    const SDL_FRect ceiling{0, 0, float(width), split};
    const SDL_FRect floor{0, split, float(width), float(height) - split};
    return SDL_SetRenderDrawColor(renderer, 20, 23, 32, 255) &&
           SDL_RenderFillRect(renderer, &ceiling) &&
           SDL_SetRenderDrawColor(renderer, 45, 39, 34, 255) &&
           SDL_RenderFillRect(renderer, &floor);
}

bool drawWallColumn(SDL_Renderer* renderer, int column, const ProjectedColumn& projected,
                    std::uint16_t type)
{
    const auto color = wallBaseColor(type);
    const double shade = distanceShade(projected.depth);
    return SDL_SetRenderDrawColor(renderer, Uint8(color.r * shade),
               Uint8(color.g * shade), Uint8(color.b * shade), 255) &&
           SDL_RenderLine(renderer, float(column), projected.top, float(column), projected.bottom);
}

CameraProjection columnProjection(const Camera& camera, int width, int height,
                                  int referenceWidth)
{
    // Extra width adds rays on both sides while preserving vertical FOV.
    const double reference = referenceWidth > 0 ? referenceWidth : width;
    const double plane = std::tan(fov * 0.5) * double(width) / reference;
    return {width, height, std::cos(camera.angle), std::sin(camera.angle),
            plane, width / (2 * plane), camera.viewHeight()};
}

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

vortex::PreparedRayScene prepareProfiledScene(const game_lab::Level& level, const Camera& camera,
                                              const std::vector<doors::Door>* doors,
                                              cpu::Timing timing)
{
    const auto start = timing.now ? timing.now() : 0;
    auto scene = prepareRayScene(level, camera, doors);
#ifdef EXTREMIS_DEBUG_MENU
    if (timing.now) profiling::FrameProfiler::addSample(
        static_cast<profiling::FrameProfiler*>(timing.context), profiling::Geometry, timing.now() - start);
#else
    (void)start;
#endif
    return scene;
}

struct ShotCapture {
    std::size_t layer;
    std::vector<std::uint32_t> pixels;
    std::size_t changed = 0;
};

bool drawFlatView(SDL_Renderer* renderer, const game_lab::Level& level, const Camera& camera,
                  const std::vector<doors::Door>* doors, StaticRayGrid* grid,
                  profiling::FrameProfiler* profiler)
{
    int width = 0, height = 0;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height)) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return true;
    }
    if (!drawBackground(renderer, width, height)) {
        return false;
    }
    const auto timing = renderTiming(profiler);
    const auto scene = prepareProfiledScene(level, camera, doors, timing);
    const auto projection = columnProjection(camera, width, height, 0);
    return cpu::visitWallColumns({camera.renderPose(), projection, wallHeight, projection.focal,
                                  scene, grid ? &grid->index : nullptr},
        [](void* context, int column, const WallHit& hit, const ProjectedColumn& projected) {
            return drawWallColumn(static_cast<SDL_Renderer*>(context), column, projected, hit.type);
        }, renderer, timing);
}

} // namespace

bool drawFirstPerson(SDL_Renderer* renderer, const game_lab::Level& level,
                     const Camera& camera, const std::vector<doors::Door>* doors)
{
    return drawFlatView(renderer, level, camera, doors, nullptr, nullptr);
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
        // The public API does not expose a count. Report its documented auto policy.
        const auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        SDL_Log("VORTEX RenderWorkers: auto, %u render threads including the caller", threads);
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
    residentFrame_=frameReady_=showingMap_=false;
    rayGrid_.reset();
    try {
        auto grid = std::make_unique<StaticRayGrid>(level);
        if (grid->valid()) rayGrid_ = std::move(grid);
    } catch (const std::bad_alloc&) {
        // The renderer can still use the prepared scan without an index.
    }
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
    auto* grid = rayGrid_ && rayGrid_->matches(level) ? rayGrid_.get() : nullptr;
    if (!provisionalTexture && !materials && !planes && !spriteScene && !projectileScene && !hudRenderer) {
        return drawFlatView(renderer_, level, camera, doors, grid, profiler_);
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
    if (hudRenderer && interactionRenderer && interactionState &&
        interaction::isPickupMovie(interactionState->phase)) {
        // A_ARME replaces the entire DOS canvas, including the HUD rows.
        if (!pickupTexture_)
            pickupTexture_ = platform::sdl::createFrameTexture(renderer_, hud::width, hud::height);
        if (!pickupTexture_) return false;
        composed_.resize(hud::width * hud::height);
        if (!interactionRenderer->draw(composed_, *interactionState))
            return SDL_SetError("Invalid original interaction framebuffer");
        residentFrame_=frameReady_ = false;
        showingMap_ = false;
        return platform::sdl::queueFrameTexture(renderer_, pickupTexture_.get(), composed_.data(),
                                                 hud::width, outputWidth, outputHeight, 4.f/3.f);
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
    if(gpu_) {
        if(width!=width_ || height!=height_ || nativeComposed_!=layout.nativeMax || withHud_!=(hudRenderer!=nullptr))
            frameReady_=showingMap_=false;
        width_=width;height_=height;nativeComposed_=layout.nativeMax;withHud_=hudRenderer!=nullptr;
        composed_.resize(withHud_?hud::width*hud::height:0);
        uploadTexture_.reset();
    } else
#endif
    if (!resizeFrame(width, height, hudRenderer != nullptr)) {
        return false;
    }
    if (hudRenderer && map && mapState && frameReady_) {
        if (!showingMap_) mapBackground_=composed_;
        showingMap_=true;
        composed_=mapBackground_;
        if (!map->draw(composed_,*mapState,residentFrame_)) return SDL_SetError("Invalid original map framebuffer");
#ifdef EXTREMIS_VORTEX_GPU
        if(gpu_) return gpu_->present(composed_,hudRenderer,{},outputWidth,outputHeight,layout.nativeMax,map);
#endif
        return presentFrame(true,outputWidth,outputHeight,hudRenderer);
    }
    showingMap_=false;
    const auto timing = renderTiming(profiler_);
    const auto scene = prepareProfiledScene(level, camera, doors, timing);
    const auto projection = columnProjection(camera, width, height,
                                              hudRenderer ? projectionReferenceWidth : 0);
    const double focal = projectionReferenceWidth / (2 * std::tan(fov * 0.5));
    const cpu::View view{camera.renderPose(), projection, wallHeight, focal,
                         scene, grid ? &grid->index : nullptr};

    const extremis::render_detail::WallMaterials walls{materials, provisionalTexture};
    cpu::SceneStyle style;
    style.wallMaterial = extremis::render_detail::resolveWallSample;
    style.wallContext = &walls;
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

    struct EnemyCapture { std::vector<std::uint32_t> before; std::size_t changed=0; } enemyCapture;
    static unsigned enemyTraceFrame=0;
    const bool traceEnemies=SDL_getenv("EXTREMIS_ENEMY_TRACE") &&
        (++enemyTraceFrame<=120 || enemyTraceFrame%120==0);
    if (traceEnemies) {
        style.observeLayer=[](void* context,std::size_t layer,bool after,const auto& colors) {
            if (layer!=1) return;
            auto& capture=*static_cast<EnemyCapture*>(context);
            if (!after) capture.before=colors;
            else for (std::size_t i=0;i<colors.size();++i)
                capture.changed+=capture.before[i]!=colors[i];
        };
        style.layerContext=&enemyCapture;
    }
    ShotCapture capture{layers.size() - 1, {}};
    const bool traceShots = !traceEnemies && extremis::shot_trace::pixels && projectileScene &&
                            !projectileScene->objects.empty() && !mapState;
    if (traceShots) {
        style.observeLayer = [](void* context, std::size_t layer, bool after, const auto& pixels) {
            auto& capture = *static_cast<ShotCapture*>(context);
            if (layer != capture.layer) return;
            if (!after) {
                capture.pixels = pixels;
                return;
            }
            for (std::size_t i = 0; i < pixels.size(); ++i)
                capture.changed += capture.pixels[i] != pixels[i];
        };
        style.layerContext = &capture;
    }
    if (video_.preferences.fisheyeEnabled) style.fisheye = &fisheye_;
#ifdef EXTREMIS_VORTEX_GPU
    if(gpu_) {
        if(!gpu_->world(view,style,walls)) return false;
        if(hudRenderer) {
            std::fill(composed_.begin(),composed_.end(),0);
            if(!hudRenderer->draw(composed_,hudState)) return false;
            if(interactionRenderer && interactionState && !interactionRenderer->draw(composed_,*interactionState)) return false;
            if(map && mapState) {
                mapBackground_=composed_; showingMap_=true;
                if(!map->draw(composed_,*mapState,true)) return false;
            }
        }
        frameReady_=true;
        residentFrame_=hudRenderer!=nullptr;
        return gpu_->present(composed_,hudRenderer,tint,outputWidth,outputHeight,layout.nativeMax,mapState?map:nullptr);
    }
#endif
    bool rendered;
    if (renderWorkers_) {
#ifdef EXTREMIS_DEBUG_MENU
        profiling::FrameProfiler::Scope worldTimer(profiler_, profiling::WorkerWorld);
#endif
        rendered = renderWorkers_->render(view, style, pixels_, worldBuffers_);
    } else {
        rendered = cpu::render(view, style, pixels_, worldBuffers_, timing);
    }
    if (!rendered)
        return SDL_SetError("Invalid fisheye world framebuffer");
    if (traceEnemies) {
        std::size_t projected=0;
        if (enemyScene) {
            const vortex::sprites::Projection spriteProjection{
                width,height,view.planeAndSpriteFocal,projection.eyeHeight};
            for (const auto& object:enemyScene->objects) {
                if (object.image>=enemyScene->bank.images.size()) continue;
                const auto rectangle=vortex::sprites::project(object,
                    enemyScene->bank.images[object.image],view.camera,spriteProjection);
                if (rectangle && rectangle->left<width && rectangle->left+rectangle->width>0 &&
                    rectangle->top<height && rectangle->top+rectangle->height>0) ++projected;
            }
        }
        SDL_Log("ENEMY TRACE: frame=%u world=%dx%d fisheye=%d workers=%d bank_images=%zu instances=%zu projected=%zu changed_pixels=%zu",
            enemyTraceFrame,width,height,video_.preferences.fisheyeEnabled,renderWorkers_!=nullptr,
            enemyScene?enemyScene->bank.images.size():0,enemyScene?enemyScene->objects.size():0,
            projected,enemyCapture.changed);
    }

    auto& withoutShots = capture.pixels;
#ifdef EXTREMIS_DEBUG_MENU
    const auto hudBegin=SDL_GetTicksNS();
#endif
    if (hudRenderer) {
        extremis::copyHudView(pixels_, composed_, width, height, layout.nativeMax, layout.renderScale);
        if (!hudRenderer->draw(composed_,hudState)) return SDL_SetError("Invalid HUD framebuffer");
        if (interactionRenderer && interactionState && !interactionRenderer->draw(composed_,*interactionState))
            return SDL_SetError("Invalid original interaction framebuffer");
        if (map && mapState) {
            mapBackground_=composed_; showingMap_=true;
            if (!map->draw(composed_,*mapState)) return SDL_SetError("Invalid original map framebuffer");
        }
    }
#ifdef EXTREMIS_DEBUG_MENU
    profiling::FrameProfiler::addSample(profiler_,profiling::Hud,SDL_GetTicksNS()-hudBegin);
#endif
    if (!withoutShots.empty()) {
        // Apply the same downstream transformations with the projectile layer absent.
        // The actual frame, texture upload and SDL presentation remain on their normal path.
        bool ok=!video_.preferences.fisheyeEnabled || fisheye_.apply(withoutShots,width,height);
        auto baselineHud=composed_;
        if (ok && hudRenderer) {
            extremis::copyHudView(withoutShots,baselineHud,width,height,layout.nativeMax,layout.renderScale);
            ok=hudRenderer->draw(baselineHud,hudState) &&
                (!interactionRenderer || !interactionState ||
                 interactionRenderer->draw(baselineHud,*interactionState));
        }
        if (ok) {
            std::vector<std::uint32_t> baselineWide(wideComposed_.size());
            const auto baseline=extremis::composeFrame(withoutShots,baselineHud,baselineWide,
                width,height,hudRenderer!=nullptr,layout.nativeMax,hudRenderer);
            const auto actual=extremis::composeFrame(pixels_,composed_,wideComposed_,
                width,height,hudRenderer!=nullptr,layout.nativeMax,hudRenderer);
            if (!baseline.error && !actual.error) {
                const auto count=!wideComposed_.empty() ? wideComposed_.size()
                    : hudRenderer ? composed_.size() : pixels_.size();
                std::size_t composedChanged=0;
                for (std::size_t i=0;i<count;++i) composedChanged+=baseline.pixels[i]!=actual.pixels[i];
                extremis::shot_trace::event("coverage", "world=%zu composed=%zu",capture.changed,composedChanged);
            }
        }
    }
    frameReady_=true;
    return presentFrame(hudRenderer != nullptr,outputWidth,outputHeight,hudRenderer,tint);
}

const std::vector<std::uint32_t>& FirstPersonRenderer::frame() const
{
    return composed_;
}

bool FirstPersonRenderer::drawResidentEntry(extremis::PaletteTint tint,unsigned fade,bool logical)
{
#ifdef EXTREMIS_VORTEX_GPU
    int w{},h{};
    return residentFrame_ && SDL_GetRenderOutputSize(renderer_,&w,&h) &&
           gpu_->present(composed_,nullptr,tint,w,h,nativeComposed_,nullptr,true,fade,logical);
#else
    (void)tint;(void)fade;(void)logical;
    return false;
#endif
}
