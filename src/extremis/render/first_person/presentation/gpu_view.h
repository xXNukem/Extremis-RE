#pragma once
#include "../materials/wall_columns.h"
#include "extremis/ui/ambient_effects.h"
#include "extremis/ui/original_hud.h"
#include "extremis/ui/original_map.h"

#include <vortex/platform/sdl_presentation.h>
#include "vortex/gpu/scene_materials.h"
#include "vortex/gpu/scene_renderer.h"
#include <vortex/gpu/overlay_pass.h>

namespace extremis::render_detail {
class GpuView {
public:
    explicit GpuView(SDL_Renderer*);
    ~GpuView();
    static bool validate(SDL_Renderer*);
    void clearPaint() { scene.clearPaint(); }
    bool world(const vortex::first_person::View&, const vortex::first_person::SceneStyle&, const WallMaterials&);
    bool present(const vortex::OverlayFrame& frame, const vortex::OverlayBorder*, PaletteTint, int outW, int outH,
                 const original_map::Renderer* map = nullptr, bool entry = false, unsigned fade = 0,
                 bool logical = false);
private:
    bool init();
    SDL_Renderer* renderer;
    SDL_GPUDevice* device;
    static constexpr auto format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    vortex::gpu::SceneRenderer scene{device, format};
    vortex::gpu::SceneMaterials catalog_;
    vortex::gpu::OverlayPass compositor{device};
    vortex::presentation::FrameTarget output;
};
}
