#pragma once
#include "../materials/wall_columns.h"
#include "extremis/ui/ambient_effects.h"
#include "extremis/ui/original_hud.h"
#include "platform/sdl/video/frame_texture.h"
#include "vortex/gpu/materials.h"
#include "vortex/gpu/scene_renderer.h"
#include "vortex/gpu/sprites.h"
#include "vortex/gpu/surface_effects.h"
#include "extremis/ui/original_map.h"
#include <unordered_map>
#include <vortex/gpu/overlay_pass.h>

namespace extremis::render_detail {
class GpuView {
public:
    explicit GpuView(SDL_Renderer*);
    ~GpuView();
    static bool validate(SDL_Renderer*);
    void clearPaint() { scene.clearPaint(); }
    bool world(const vortex::first_person::View&, const vortex::first_person::SceneStyle&, const WallMaterials&);
    bool present(const std::vector<Uint32>& overlay,const hud::Renderer*,PaletteTint,int outW,int outH,bool native,const original_map::Renderer* map=nullptr,bool entry=false,unsigned fade=0,bool logical=false);
private:
    bool prepareMaterials(const WallMaterials&,const vortex::PlaneBank*);
    bool init();
    SDL_Renderer* renderer;
    SDL_GPUDevice* device;
    vortex::gpu::SceneRenderer scene{device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM};
    std::unique_ptr<vortex::gpu::Materials> atlas;
    std::unordered_map<const vortex::Texture*,size_t> ids;
    const wall_textures::Bank* bank{};
    const vortex::PlaneBank* planeBank{};
    Uint64 generation{}, revision{};
    std::vector<vortex::gpu::Materials::BankBinding> bindings;
    size_t flat{},floor{},ceiling{};
    vortex::gpu::OverlayPass compositor{device};
    std::vector<int> margins;
    std::vector<Uint32> panelEdges;
    platform::sdl::FrameTexture output;
    int width{},height{},fullHeight{},outputWidth{};
};
}
