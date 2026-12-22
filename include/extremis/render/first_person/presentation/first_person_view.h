#pragma once
#include <vortex/core/graphics/indexed_light_grid.h>
#include "extremis/ui/ambient_effects.h"
#include "extremis/resources/game_lab.h"
#include "extremis/resources/texture_bank.h"
#include "extremis/world/door.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/ui/original_hud.h"
#include "extremis/ui/original_interactions.h"
#include "extremis/ui/original_map.h"
#include "extremis/render/first_person/presentation/video_render_settings.h"

#include <vortex/core/graphics/overlay_frame.h>
#include <vortex/effects/decal.h>
#include "vortex/effects/particle_visuals.h"
#include <vortex/render/first_person/postprocess/fisheye_effect.h>
#include <vortex/render/first_person/ray_world.h>
#include <vortex/platform/sdl_presentation.h>

#include <cstdint>
#include <memory>
#include <vector>

struct SDL_Renderer;
namespace extremis::render_detail { class GpuView; class WorldLights; }
namespace platform::sdl::video_profiling { class FrameProfiler; }
namespace vortex::first_person { class RenderWorkers; }

#ifdef EXTREMIS_VORTEX_GPU
// Check world, composition and postprocess initialization on a candidate SDL renderer.
bool validateFirstPersonGpu(SDL_Renderer*);
#endif

// Draws background and projected wall columns at the current output size.
// Borrows the renderer; the caller owns clearing, presenting and SDL resources.
// Returns false on an SDL error.
bool drawFirstPerson(SDL_Renderer* renderer, const game_lab::Level& level,
                     const Camera& camera, const std::vector<doors::Door>* doors = nullptr);

// Owns the CPU framebuffer and its SDL upload texture; borrows the renderer.
// Destroy this object before destroying its SDL_Renderer.
class FirstPersonRenderer {
public:
    // Optional video settings and frame profiler are borrowed for the lifetime of this view.
    explicit FirstPersonRenderer(SDL_Renderer* renderer,
                                 const VideoRenderSettings* video = nullptr,
                                 platform::sdl::video_profiling::FrameProfiler* profiler = nullptr);
    ~FirstPersonRenderer();
    // Optional trial field. Borrowed until the next draw completes.
    const vortex::IndexedLightField* exposure = nullptr;
    void enableRenderWorkers();
    // Only advance during active play, with the same delta as combat presentation.
    void advanceLighting(double seconds) { lightingSeconds_ += seconds; }
    // Borrow the live Gameplay preference, just as this renderer borrows video settings.
    void setEnhancedMapPreference(const bool* enabled) { enhancedMapPreference_=enabled; }
    void setSimplifiedNamesPreference(const bool* enabled) { simplifiedNamesPreference_=enabled; }
    bool simplifiedNames() const { return simplifiedNamesPreference_ && *simplifiedNamesPreference_; }
    void clearSurfacePaint();
    // Import static walls and material IDs, repeating on level replacement
    // or static edits. Without an explicit binding draw reads live geometry.
    void setRaycastLevel(const game_lab::Level& level);
    // Borrowed logical image. A draw, canvas replacement or destruction may invalidate its pixels.
    const std::vector<std::uint32_t>& frame() const;
    // Map a window click through the last presented HUD placement on CPU or GPU.
    interaction::Point interactionPoint(float windowX, float windowY) const;
    bool hasResidentFrame() const {
        return overlay_.ready() && overlay_.request().key==vortex::OverlayKey::zero;
    }
    bool drawResidentEntry(extremis::PaletteTint,unsigned fade=0,bool logical=false);
    bool drawFrame(const std::vector<std::uint32_t>& pixels);
    bool draw(const game_lab::Level& level, const Camera& camera,
              const wall_textures::Texture* provisionalTexture = nullptr,
              const wall_textures::Bank* materials = nullptr,
              const std::vector<doors::Door>* doors = nullptr,
              const wall_textures::PlaneBank* planes = nullptr,
              const sprites::Scene* sprites = nullptr,
              const hud::Renderer* hud = nullptr, const hud::State& hudState = {},
              const interaction::Renderer* interaction = nullptr,
              const interaction::State* interactionState = nullptr,
              const sprites::Scene* projectiles = nullptr,
              const sprites::Scene* enemies = nullptr,
              const std::vector<sprites::Instance>* enemyEffects = nullptr,
              const original_map::Renderer* map = nullptr, const original_map::State* mapState = nullptr,
              extremis::PaletteTint tint = {}, const sprites::Scene* bomb = nullptr,
              const std::vector<vortex::effects::Decal>* enhancedDecals = nullptr,
              const vortex::effects::ParticleVisuals* particleVisuals = nullptr);

private:
    void startRenderWorkers();
    bool presentFrame(int outputWidth, int outputHeight, const vortex::OverlayBorder*, extremis::PaletteTint);

    SDL_Renderer* renderer_;
    const VideoRenderSettings& video_;
    const bool* enhancedMapPreference_ = nullptr;
    const bool* simplifiedNamesPreference_ = nullptr;
    [[maybe_unused]] platform::sdl::video_profiling::FrameProfiler* profiler_;
    vortex::first_person::RayWorld rayWorld_;
    std::unique_ptr<extremis::render_detail::WorldLights> lights_;
    double lightingSeconds_{};
    const game_lab::Level* rayLevel_{};
#ifdef EXTREMIS_VORTEX_GPU
    std::unique_ptr<extremis::render_detail::GpuView> gpu_;
#endif
    vortex::presentation::FrameTarget uploadTexture_;
    vortex::presentation::FrameTarget pickupTexture_;
    vortex::OverlayFrame overlay_;
    vortex::OverlayComposer compositor_;
    vortex::OverlayBorder surgeBorder_;
    vortex::first_person::RenderBuffers worldBuffers_;
    vortex::FisheyeEffect fisheye_;
    bool workersStarted_{};
    std::unique_ptr<vortex::first_person::RenderWorkers> renderWorkers_;
};
