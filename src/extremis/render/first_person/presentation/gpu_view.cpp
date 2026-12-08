#include "extremis/ui/frame_composition.h"
#include "vortex/gpu/presenter.h"
#include "gpu_view.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace extremis::render_detail {
using namespace vortex;
namespace fp=vortex::first_person;
namespace {
constexpr auto format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
}
GpuView::GpuView(SDL_Renderer* r):renderer(r),device(gpu::presenterDevice(r)) {
    for (int y=0;y<hud::viewHeight;++y) margins.push_back(helmetMargin(y));
}
GpuView::~GpuView()=default;
bool GpuView::validate(SDL_Renderer* renderer) {
    GpuView view(renderer);
    if(!view.init() || !view.scene.resize(4,4)) return false;
    gpu::Postprocess post(view.device);
    if(!post.prepare(format,4,4,{1,0.2})) return false;
    sprites::Bank emptyBank;
    gpu::Sprites sprites(view.device);
    gpu::Materials materials(view.device);
    platform::sdl::FrameTexture target(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,4,4));
    return target && SDL_GetPointerProperty(SDL_GetTextureProperties(target.get()),SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER,nullptr)
        && sprites.initialize(format,emptyBank) && materials.initialize({{nullptr,{0,0,0}}});
}

bool GpuView::init() {
    return device && scene.initialize() && compositor.initialize();
}
bool GpuView::prepareMaterials(const WallMaterials& m,const PlaneBank* surfaces) {
    if(!atlas || m.bank!=bank || surfaces!=planeBank ||
       (m.bank && m.bank->generation.value()!=generation) || (m.overrideTexture && !ids.count(m.overrideTexture))) {
        decltype(ids) candidateIds;
        decltype(bindings) candidateBindings;
        std::vector<gpu::SurfaceMaterial> sources;
        auto add=[&](const Texture* t,Rgb color) {
            if(t) candidateIds.emplace(t,sources.size());
            sources.push_back({t,color});
        };
        if(m.bank) for(size_t i=0;i<m.bank->textures.size();++i) {
            const auto& texture=m.bank->textures[i];
            if (!validTexture(texture)) continue;
            candidateBindings.push_back({i,sources.size()});
            add(&texture,{});
            sources.back().revision=m.bank->stamp(i);
        }
        if(m.overrideTexture && !candidateIds.count(m.overrideTexture)) add(m.overrideTexture,{});
        const auto next_flat=sources.size();
        for(unsigned type:{0u,0x2000u,0x3000u}) add(nullptr,wallBaseColor(type));
        const auto next_floor=sources.size();add(surfaces?&surfaces->floor:nullptr,{45,39,34});
        const auto next_ceiling=sources.size();add(surfaces?&surfaces->ceiling:nullptr,{20,23,32});
        if(!gpu::Materials::replace(atlas,device,sources)) return false;
        ids.swap(candidateIds);
        bindings.swap(candidateBindings);
        flat=next_flat; floor=next_floor; ceiling=next_ceiling;
        bank=m.bank; planeBank=surfaces;
        generation=bank ? bank->generation.value() : 0;
    } else if(bank && revision!=bank->revision) {
        if (!atlas->synchronize(*bank,bindings)) return false;
    }
    revision=bank?bank->revision:0;
    return true;
}
bool GpuView::world(const fp::View& v,const fp::SceneStyle& style,const WallMaterials& materials) {
    auto& p=v.projection;
    if(!init() || !prepareMaterials(materials,style.planes)) return false;
    struct Context {GpuView& self;const WallMaterials& m;} context{*this,materials};
    if(!scene.render(v,style,*atlas,[](const void* ctx,const RayHit& hit) {
        auto& c=*static_cast<const Context*>(ctx);
        auto sample=resolveWallSample(&c.m,hit);
        auto id=sample.texture?c.self.ids.at(sample.texture):c.self.flat+((hit.type&0xf000)==0x2000?1:(hit.type&0xf000)==0x3000?2:0);
        return c.self.atlas->wall(id,sample.textureX);
    },&context,atlas->tile(floor),atlas->tile(ceiling),{5.0/6.0,style.fisheye?0.20:0.0})) return false;
    if(width!=p.width || height!=p.height) output.reset();
    width=p.width; height=p.height;
    return true;
}
bool GpuView::present(const std::vector<Uint32>& overlay,const hud::Renderer* hud,PaletteTint tint,int outW,int outH,bool native,const original_map::Renderer* map,bool entry,unsigned fade,bool logical) {
    const OverlayLayout layout{width,height,hud::width,hud::viewHeight,hud::height,native};
    const int targetW=entry ? layout.logicalWidth : width;
    const int h=entry ? layout.logicalRows : hud ? layout.rows() : height;
    if(!output || h!=fullHeight || targetW!=outputWidth) {
        platform::sdl::FrameTexture candidate(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,targetW,h));
        if(!candidate || !SDL_SetTextureScaleMode(candidate.get(),SDL_SCALEMODE_NEAREST) || !SDL_SetTextureBlendMode(candidate.get(),SDL_BLENDMODE_NONE)) return false;
        output=std::move(candidate);
        fullHeight=h;outputWidth=targetW;
    }
    auto* target=static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(SDL_GetTextureProperties(output.get()),SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER,nullptr));
    if(!target) return SDL_SetError("Missing SDL GPU target texture");
    gpu::OverlayLayers layers;
    layers.logicalTarget=entry;
    if (hud || entry) layers.pixels=&overlay;
    if (hud) {
        panelEdges.resize((hud::height-hud::viewHeight)*2);
        for (int row=0;row<hud::height-hud::viewHeight;++row) {
            panelEdges[row*2]=hud->panelBackgroundEdge(row,false);
            panelEdges[row*2+1]=hud->panelBackgroundEdge(row,true);
        }
        layers.edgeColors=&panelEdges;
    }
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
    if (!compositor.draw(scene.colorTarget(),target,layout,margins,layers)) return false;
    if(logical || (!hud && !entry)) return SDL_RenderTexture(renderer,output.get(),nullptr,nullptr);
    float aspect=entry?4.f/3:(4.f/3)*(width/(320.f*(height/150.f)));
    float w=std::min(float(outW),outH*aspect);
    SDL_FRect dst{(outW-w)/2,(outH-w/aspect)/2,w,w/aspect};
    return SDL_RenderTexture(renderer,output.get(),nullptr,&dst);
}
}
