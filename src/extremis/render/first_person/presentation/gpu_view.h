#pragma once
#include "../materials/wall_columns.h"
#include "extremis/ui/ambient_effects.h"
#include "extremis/ui/original_hud.h"
#include "platform/sdl/video/frame_texture.h"
#include "vortex/gpu/materials.h"
#include "vortex/gpu/postprocess.h"
#include "vortex/gpu/sprites.h"
#include "vortex/gpu/surface_effects.h"
#include "extremis/ui/original_map.h"
#include <unordered_map>

namespace extremis::render_detail {
class GpuView {
public:
    explicit GpuView(SDL_Renderer*);
    ~GpuView();
    static bool validate(SDL_Renderer*);
    void clearPaint() { paint.clear(); }
    bool world(const vortex::first_person::View&, const vortex::first_person::SceneStyle&, const WallMaterials&);
    bool present(const std::vector<Uint32>& overlay,const hud::Renderer*,PaletteTint,int outW,int outH,bool native,const original_map::Renderer* map=nullptr,bool entry=false,unsigned fade=0,bool logical=false);
private:
    bool prepareMaterials(const WallMaterials&,const vortex::PlaneBank*);
    bool prepareSprites(const vortex::first_person::SceneStyle&);
    bool resize(int,int);
    bool init();
    SDL_Renderer* renderer;
    SDL_GPUDevice* device;
    vortex::gpu::Walls walls{device};
    vortex::gpu::Planes planes{device};
    vortex::gpu::SurfaceEffects paint{device};
    vortex::gpu::Postprocess post{device};
    std::unique_ptr<vortex::gpu::Materials> atlas;
    std::unique_ptr<vortex::gpu::Sprites> sprites;
    vortex::sprites::Bank merged;
    std::unordered_map<const vortex::sprites::Bank*,std::pair<size_t,size_t>> offsets;
    std::vector<vortex::sprites::Instance> objects;
    std::vector<double> depths;
    std::vector<vortex::decals::Material> palette;
    std::unordered_map<const vortex::Texture*,size_t> ids;
    const wall_textures::Bank* bank{};
    const vortex::PlaneBank* planeBank{};
    Uint64 revision{};
    size_t flat{},floor{},ceiling{};
    SDL_GPUTexture *worldColor{},*depth{};
    SDL_GPUGraphicsPipeline* compose{};
    SDL_GPUSampler* sampler{};
    SDL_GPUBuffer* ui{};
    std::vector<Uint32> uiData,uploadedUi;
    SDL_GPUBuffer* coords{};
    bool layoutNative{};
    int layoutWidth{},layoutHeight{};
    bool layout(bool native);
    SDL_GPUTransferBuffer* staging{};
    platform::sdl::FrameTexture output;
    int width{},height{},fullHeight{},outputWidth{};
};
}
