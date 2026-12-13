#include "vortex/gpu/presenter.h"
#include "gpu_view.h"

#include <SDL3/SDL.h>

namespace extremis::render_detail {
using namespace vortex;
namespace fp=vortex::first_person;
namespace {
constexpr auto format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
}
GpuView::GpuView(SDL_Renderer* r):renderer(r),device(gpu::presenterDevice(r)),
    catalog_(device,{wallBaseColor(0),wallBaseColor(0x2000),wallBaseColor(0x3000)},true) {}
GpuView::~GpuView()=default;
bool GpuView::validate(SDL_Renderer* renderer) {
    GpuView view(renderer);
    if(!view.init() || !view.scene.resize(4,4)) return false;
    gpu::Postprocess post(view.device);
    if(!post.prepare(format,4,4,{1,0.2})) return false;
    sprites::Bank emptyBank;
    gpu::Sprites sprites(view.device);
    gpu::Materials materials(view.device);
    presentation::FrameTarget target;
    return target.prepare(renderer,4,4,presentation::FrameSource::Gpu)
        && sprites.initialize(format,emptyBank) && materials.initialize({{nullptr,{0,0,0}}});
}

bool GpuView::init() {
    return device && scene.initialize() && compositor.initialize();
}
bool GpuView::world(const fp::View& v,const fp::SceneStyle& style,const WallMaterials& materials) {
    return init() && catalog_.renderCatalog(scene,v,style,materials,{5.0/6.0,style.fisheye?0.20:0.0});
}
bool GpuView::present(const OverlayFrame& frame,const hud::Renderer* hud,PaletteTint tint,int outW,int outH,
                      const original_map::Renderer* map,bool entry,unsigned fade,bool logical) {
    const auto& layout=frame.request().layout;
    const auto extent=layout.output(hud || entry,entry,logical ? 0.f : 4.f/3);
    if (!output.prepare(renderer,extent.width,extent.height,presentation::FrameSource::Gpu)) return false;
    auto* target=output.beginGpu();
    if (!target) return false;
    gpu::OverlayLayers layers;
    layers.logicalTarget=entry;
    if (hud || entry) layers.pixels=&frame.image();
    if (map) {
        layers.backdrop=&map->backdropPalette();
        layers.backdropKey=1;
        layers.channelMaximum=63;
    }
    vortex::ChannelTables channels;
    if (tint.percent || tint.optics || entry || fade) {
        channels=tintChannels(tint,entry && !fade,fade);
        layers.channels=&channels;
    }
    if (!compositor.drawLayers(scene.colorTarget(),target,layout,layers,hud ? &hud->border() : nullptr))
        return false;
    return output.queue(nullptr,outW,outH,extent.aspect);
}
}
