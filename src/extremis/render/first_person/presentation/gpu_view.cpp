#include "vortex/gpu/presenter.h"
#include "gpu_view.h"
#include "vortex/gpu/diagnostics.h"
#include "game_compose.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace extremis::render_detail {
using namespace vortex;
namespace fp=vortex::first_person;
namespace {
constexpr auto format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr Uint32 uiBytes=64290*sizeof(Uint32);
SDL_GPUShader* shader(SDL_GPUDevice* device,bool fragment) {
    SDL_GPUShaderCreateInfo info{};
    info.entrypoint=fragment?"fs":"vs";
    info.stage=fragment?SDL_GPU_SHADERSTAGE_FRAGMENT:SDL_GPU_SHADERSTAGE_VERTEX;
    info.num_samplers=info.num_uniform_buffers=fragment;
    info.num_storage_buffers=fragment?2:0;
    auto bytes=[&](auto& data){info.code=data;info.code_size=sizeof(data)-1;};
#ifdef __APPLE__
    info.format=SDL_GPU_SHADERFORMAT_MSL;
    bytes(game_compose_hlsl);
#else
    if(SDL_GetGPUShaderFormats(device)&SDL_GPU_SHADERFORMAT_DXIL) {
        info.format=SDL_GPU_SHADERFORMAT_DXIL;
        if(fragment) bytes(game_compose_fs_dxil); else bytes(game_compose_vs_dxil);
    } else {
        info.format=SDL_GPU_SHADERFORMAT_SPIRV;
        if(fragment) bytes(game_compose_fs_spv); else bytes(game_compose_vs_spv);
    }
#endif
    return SDL_CreateGPUShader(device,&info);
}
}
GpuView::GpuView(SDL_Renderer* r):renderer(r),device(gpu::presenterDevice(r)) {}
GpuView::~GpuView() {
    if(worldColor) SDL_ReleaseGPUTexture(device,worldColor);
    if(depth) SDL_ReleaseGPUTexture(device,depth);
    if(compose) SDL_ReleaseGPUGraphicsPipeline(device,compose);
    if(sampler) SDL_ReleaseGPUSampler(device,sampler);
    if(coords) SDL_ReleaseGPUBuffer(device,coords);
    if(ui) SDL_ReleaseGPUBuffer(device,ui);
    if(staging) SDL_ReleaseGPUTransferBuffer(device,staging);
}
bool GpuView::validate(SDL_Renderer* renderer) {
    GpuView view(renderer);
    if(!view.init() || !view.resize(4,4) || !view.post.prepare(format,4,4,{1,0.2})) return false;
    gpu::Sprites sprites(view.device);
    gpu::Materials materials(view.device);
    platform::sdl::FrameTexture target(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,4,4));
    return target && SDL_GetPointerProperty(SDL_GetTextureProperties(target.get()),SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER,nullptr)
        && sprites.initialize(format,view.merged) && materials.initialize({{nullptr,{0,0,0}}});
}

bool GpuView::init() {
    if(compose) return true;
    if(!device || !walls.initialize(format) || !planes.initialize(format) || !paint.initialize(format)) return false;
    SDL_GPUSamplerCreateInfo si{};
    sampler=SDL_CreateGPUSampler(device,&si);
    SDL_GPUBufferCreateInfo bi{};
    bi.usage=SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    bi.size=uiBytes;
    ui=SDL_CreateGPUBuffer(device,&bi);
    SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,uiBytes};
    staging=SDL_CreateGPUTransferBuffer(device,&ti);
    if(!sampler || !ui || !staging) return false;
    auto* vs=shader(device,false);
    if(!vs) return false;
    auto* fs=shader(device,true);
    if(fs) {
        SDL_GPUColorTargetDescription color{};
        color.format=format;
        SDL_GPUGraphicsPipelineCreateInfo pipeline{};
        pipeline.vertex_shader=vs; pipeline.fragment_shader=fs;
        pipeline.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pipeline.target_info.color_target_descriptions=&color; pipeline.target_info.num_color_targets=1;
        compose=SDL_CreateGPUGraphicsPipeline(device,&pipeline);
        SDL_ReleaseGPUShader(device,fs);
    }
    SDL_ReleaseGPUShader(device,vs);
    return compose!=nullptr;
}
bool GpuView::resize(int w,int h) {
    if(width==w && height==h) return true;
    SDL_GPUTextureCreateInfo t{};
    t.type=SDL_GPU_TEXTURETYPE_2D;t.format=format;
    t.width=w;t.height=h;t.num_levels=t.layer_count_or_depth=1;
    t.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;
    auto* color=SDL_CreateGPUTexture(device,&t);
    if(!color) return false;
    t.format=SDL_GPU_TEXTUREFORMAT_D32_FLOAT;t.usage=SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    auto* z=SDL_CreateGPUTexture(device,&t);
    if(!z) {SDL_ReleaseGPUTexture(device,color);return false;}
    if(worldColor) SDL_ReleaseGPUTexture(device,worldColor);
    if(depth) SDL_ReleaseGPUTexture(device,depth);
    worldColor=color;depth=z;width=w;height=h;
    output.reset();return true;
}
bool GpuView::prepareMaterials(const WallMaterials& m,const PlaneBank* surfaces) {
    if(!atlas || m.bank!=bank || surfaces!=planeBank || (m.overrideTexture && !ids.count(m.overrideTexture))) {
        bank=m.bank;planeBank=surfaces;ids.clear();
        std::vector<gpu::SurfaceMaterial> sources;
        auto add=[&](const Texture* t,Rgb color) {
            if(t) ids.emplace(t,sources.size());
            sources.push_back({t,color});
        };
        if(bank) for(auto& t:bank->textures) if(validTexture(t)) add(&t,{});
        if(m.overrideTexture && !ids.count(m.overrideTexture)) add(m.overrideTexture,{});
        flat=sources.size();
        for(unsigned type:{0u,0x2000u,0x3000u}) add(nullptr,wallBaseColor(type));
        floor=sources.size();add(surfaces?&surfaces->floor:nullptr,{45,39,34});
        ceiling=sources.size();add(surfaces?&surfaces->ceiling:nullptr,{20,23,32});
        atlas=std::make_unique<gpu::Materials>(device);
        if(!atlas->initialize(sources)) return false;
    } else if(bank && revision!=bank->revision) {
        for(size_t i=11;i<=13 && i<bank->textures.size();++i) {
            auto& t=bank->textures[i];
            if(ids.count(&t) && !atlas->update(ids.at(&t),t)) return false;
        }
    }
    revision=bank?bank->revision:0;
    return true;
}
bool GpuView::prepareSprites(const fp::SceneStyle& style) {
    bool changed=false;
    for(size_t i=0;i<style.layerCount;++i) {
        auto* b=style.layers[i].bank;
        if(!b || b->images.empty()) continue;
        auto it=offsets.find(b);
        if(it!=offsets.end() && it->second.second==b->images.size()) continue;
        offsets[b]={merged.images.size(),b->images.size()};
        merged.images.insert(merged.images.end(),b->images.begin(),b->images.end());
        changed=true;
    }
    if(changed) {
        sprites=std::make_unique<gpu::Sprites>(device);
        gpu::traceOperation("initialize merged sprite atlas",device);
        if(!sprites->initialize(format,merged)) {
            gpu::traceOperation("sprite atlas initialization failed",device,SDL_GetError());
            return false;
        }
    }
    objects.clear();
    for(size_t i=0;i<style.layerCount;++i) {
        auto& layer=style.layers[i];
        if(!layer.objects || !layer.bank || layer.bank->images.empty()) continue;
        auto offset=offsets.at(layer.bank).first;
        for(auto object:*layer.objects) if(object.image<layer.bank->images.size()) {
            object.image+=offset;objects.push_back(object);
        }
    }
    return true;
}
bool GpuView::world(const fp::View& v,const fp::SceneStyle& style,const WallMaterials& materials) {
    auto& p=v.projection;
    if(!init() || !resize(p.width,p.height) || !prepareMaterials(materials,style.planes) || !prepareSprites(style)) return false;
    struct Context {GpuView& self;const WallMaterials& m;} context{*this,materials};
    if(!walls.prepare(v,[](const void* ctx,const RayHit& hit) {
        auto& c=*static_cast<const Context*>(ctx);
        auto sample=resolveWallSample(&c.m,hit);
        auto id=sample.texture?c.self.ids.at(sample.texture):c.self.flat+((hit.type&0xf000)==0x2000?1:(hit.type&0xf000)==0x3000?2:0);
        return c.self.atlas->wall(id,sample.textureX);
    },&context,&depths)) return false;
    if(sprites && !sprites->prepare(v.camera,{width,height,v.planeAndSpriteFocal,p.eyeHeight,depths.data()},objects)) return false;
    if(style.decals) {
        palette.assign(style.decalMaterials,style.decalMaterials+style.decalMaterialCount);
        if(!paint.prepare(v,*style.decals,palette,depths)) {
            gpu::traceOperation("paint preparation failed",device,SDL_GetError());
            return false;
        }
    }
    if(!post.prepare(format,width,height,{5.0/6.0,style.fisheye?0.20:0.0})) return false;
    auto* cmd=SDL_AcquireGPUCommandBuffer(device);
    if(!cmd) return false;
    if(!walls.upload(cmd) || (sprites && !sprites->upload(cmd)) || (style.decals && !paint.upload(cmd))) {
        gpu::traceOperation("world upload failed",device,SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);return false;
    }
    SDL_GPUColorTargetInfo color{};
    color.texture=post.sceneTarget(worldColor);color.cycle=true;
    color.clear_color={20/255.f,23/255.f,32/255.f,1};color.load_op=SDL_GPU_LOADOP_CLEAR;color.store_op=SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo z{};
    z.texture=depth;z.cycle=true;z.load_op=SDL_GPU_LOADOP_CLEAR;z.store_op=SDL_GPU_STOREOP_DONT_CARE;
    auto* pass=SDL_BeginGPURenderPass(cmd,&color,1,&z);
    walls.draw(cmd,pass,atlas->binding());
    planes.draw(cmd,pass,v.camera,{width,height,v.planeAndSpriteFocal,p.eyeHeight,v.wallHeight},style.planeRepeat,atlas->binding(),atlas->tile(floor),atlas->tile(ceiling));
    if(style.decals) paint.draw(cmd,pass);
    if(sprites) sprites->draw(cmd,pass);
    SDL_EndGPURenderPass(pass);
    post.composite(cmd,worldColor);
    return gpu::submitCommands(device,cmd,"submit world");
}
// Match the CPU layout's double arithmetic once per resize, including exact
// lround span boundaries and the floor sampling used by the instrument panel.
bool GpuView::layout(bool native) {
    if(layoutWidth==width && layoutHeight==height && native==layoutNative) return true;
    const double scale=double(height)/150, base=width/scale;
    const double inset=native?(base-320)*.5:std::floor((base-320)*.5);
    int h=int(std::lround(scale*200));
    std::vector<std::array<int,4>> table(width+h+320);
    for(int x=0;x<width;++x) {
        table[x]={-1,-1,-1,int(std::floor(x/scale-inset))};
    }
    for(int x=0;x<320;++x) {
        double origins[]={inset+x,double(x),base-320+x};
        for(int k=0;k<3;++k) {
            int a=std::clamp(int(std::lround(origins[k]*scale)),0,width);
            int b=std::clamp(int(std::lround((origins[k]+1)*scale)),0,width);
            for(int j=a;j<b;++j) table[j][k]=x;
        }
        table[width+h+x][0]=std::clamp(int((inset+x+.5)*scale),0,width-1);
        if(x<150) table[width+h+x][1]=std::clamp(int((x+.5)*scale),0,height-1);
    }
    for(int y=0;y<150;++y) {
        int a=int(std::lround(y*scale)), b=int(std::lround((y+1)*scale));
        for(int j=a;j<b;++j) table[width+j][0]=y;
    }
    for(int j=height;j<h;++j) table[width+j][0]=150+std::clamp(int((j-height)/scale),0,49);
    SDL_GPUBufferCreateInfo info{};
    info.usage=SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;info.size=Uint32(table.size()*sizeof(table[0]));
    auto* next=SDL_CreateGPUBuffer(device,&info);
    if(!next) return false;
    SDL_GPUTransferBufferCreateInfo transferInfo{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,info.size};
    auto* transfer=SDL_CreateGPUTransferBuffer(device,&transferInfo);
    auto* data=transfer?SDL_MapGPUTransferBuffer(device,transfer,false):nullptr;
    bool ok=false;
    if(data) {
        SDL_memcpy(data,table.data(),info.size);SDL_UnmapGPUTransferBuffer(device,transfer);
        if(auto* cmd=SDL_AcquireGPUCommandBuffer(device)) {
            auto* copy=SDL_BeginGPUCopyPass(cmd);
            SDL_GPUTransferBufferLocation src{transfer,0};SDL_GPUBufferRegion dst{next,0,info.size};
            SDL_UploadToGPUBuffer(copy,&src,&dst,false);SDL_EndGPUCopyPass(copy);
            ok=SDL_SubmitGPUCommandBuffer(cmd);
        }
    }
    if(transfer) SDL_ReleaseGPUTransferBuffer(device,transfer);
    if(!ok) {SDL_ReleaseGPUBuffer(device,next);return false;}
    if(coords) SDL_ReleaseGPUBuffer(device,coords);
    coords=next;layoutWidth=width;layoutHeight=height;layoutNative=native;
    return true;
}
bool GpuView::present(const std::vector<Uint32>& overlay,const hud::Renderer* hud,PaletteTint tint,int outW,int outH,bool native,const original_map::Renderer* map,bool entry,unsigned fade,bool logical) {
    if(!layout(native)) return false;
    int targetW=entry?320:width;
    int h=entry?200:hud?int(std::lround(height*200./150)):height;
    if(!output || h!=fullHeight || targetW!=outputWidth) {
        output.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,targetW,h));
        if(!output || !SDL_SetTextureScaleMode(output.get(),SDL_SCALEMODE_NEAREST) || !SDL_SetTextureBlendMode(output.get(),SDL_BLENDMODE_NONE)) return false;
        fullHeight=h;outputWidth=targetW;
    }
    auto* target=static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(SDL_GetTextureProperties(output.get()),SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER,nullptr));
    if(!target) return SDL_SetError("Missing SDL GPU target texture");
    size_t first=0,last=0;
    if(hud || entry) {
        uiData.resize(uiBytes/sizeof(Uint32));
        std::copy(overlay.begin(),overlay.end(),uiData.begin());
        if(hud) for(int i=0;i<50;++i) {
            uiData[64000+2*i]=hud->panelBackgroundEdge(i,false);
            uiData[64001+2*i]=hud->panelBackgroundEdge(i,true);
        }
        if(map) for(unsigned i=0;i<=189;++i) uiData[64100+i]=map->backdropColor(i);
        last=uiData.size();
        if(uploadedUi.size()==last) {
            first=size_t(std::mismatch(uiData.begin(),uiData.end(),uploadedUi.begin()).first-uiData.begin());
            while(last>first && uiData[last-1]==uploadedUi[last-1]) --last;
        }
        if(first!=last) {
            auto* mapped=static_cast<Uint32*>(SDL_MapGPUTransferBuffer(device,staging,true));
            if(!mapped) return false;
            std::copy(uiData.begin()+first,uiData.begin()+last,mapped+first);
            SDL_UnmapGPUTransferBuffer(device,staging);
        }
    }
    auto* cmd=SDL_AcquireGPUCommandBuffer(device);
    if(!cmd) return false;
    if(first!=last) {
        auto* copy=SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation src{staging,Uint32(first*4)};
        SDL_GPUBufferRegion dst{ui,Uint32(first*4),Uint32((last-first)*4)};
        SDL_UploadToGPUBuffer(copy,&src,&dst,first==0 && last*4==uiBytes);
        SDL_EndGPUCopyPass(copy);
    }
    SDL_GPUColorTargetInfo color{};color.texture=target;
    color.load_op=SDL_GPU_LOADOP_DONT_CARE;color.store_op=SDL_GPU_STOREOP_STORE;
    auto* pass=SDL_BeginGPURenderPass(cmd,&color,1,nullptr);
    SDL_BindGPUGraphicsPipeline(pass,compose);
    SDL_GPUTextureSamplerBinding source{worldColor,sampler};
    SDL_BindGPUFragmentSamplers(pass,0,&source,1);
    SDL_GPUBuffer* buffers[]={ui,coords};
    SDL_BindGPUFragmentStorageBuffers(pass,0,buffers,2);
    Uint32 frame[]={Uint32(width),Uint32(height),hud!=nullptr || entry,Uint32(std::lround(height*200./150)),tint.dac[0],tint.dac[1],tint.dac[2],std::min(tint.percent,100u),tint.optics,entry,fade,entry};
    SDL_PushGPUFragmentUniformData(cmd,0,frame,sizeof(frame));
    SDL_DrawGPUPrimitives(pass,3,1,0,0);SDL_EndGPURenderPass(pass);
    if(!gpu::submitCommands(device,cmd,"submit composition")) return false;
    if(first!=last) uploadedUi=uiData;
    if(logical || (!hud && !entry)) return SDL_RenderTexture(renderer,output.get(),nullptr,nullptr);
    float aspect=entry?4.f/3:(4.f/3)*(width/(320.f*(height/150.f)));
    float w=std::min(float(outW),outH*aspect);
    SDL_FRect dst{(outW-w)/2,(outH-w/aspect)/2,w,w/aspect};
    return SDL_RenderTexture(renderer,output.get(),nullptr,&dst);
}
}
