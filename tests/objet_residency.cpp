#include "extremis/render/first_person/sprites/sprite_scene.h"

#include <vortex/gpu/copy_pass.h>
#include <vortex/gpu/scene_renderer.h>
#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>
#include <filesystem>
#include <exception>
#include <cstdio>

namespace {
bool readRow(SDL_GPUDevice* device, SDL_GPUTexture* target, SDL_GPUTransferBuffer* transfer,
             Uint8 expectedLeft, Uint8 expectedRight, std::uint64_t referenceHash) {
    auto* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) return false;
    SDL_GPUTextureRegion source{};
    source.texture = target;
    source.x = 64;
    source.y = 18;
    source.w = 64;
    source.h = source.d = 1;
    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = transfer;
    if (!vortex::gpu::recordCopyPass(cmd,[&](SDL_GPUCopyPass* pass) {
        SDL_DownloadFromGPUTexture(pass,&source,&destination);
    })) {
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }
    auto* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence) return false;
    const bool ready = SDL_WaitForGPUFences(device,true,&fence,1);
    SDL_ReleaseGPUFence(device,fence);
    if (!ready) return false;
    auto* pixels = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device,transfer,false));
    if (!pixels) return false;
    bool ok = true;
    if (referenceHash) {
        std::uint64_t hash = 14695981039346656037ull;
        for (unsigned i=0; i<64*4; ++i) hash = (hash ^ pixels[i]) * 1099511628211ull;
        if (hash != referenceHash) ok = SDL_SetError("Original OBJET4 row differs");
    } else for (unsigned x=0; x<64; ++x) {
        const Uint8 expected = x < 2 ? expectedLeft : x >= 62 ? expectedRight : 90;
        if (pixels[4*x] != expected || pixels[4*x+1] != 0 ||
            pixels[4*x+2] != 0 || pixels[4*x+3] != 255) {
            SDL_SetError("OBJET row at column %u: expected red %u, got RGBA %u %u %u %u",
                         x,expected,pixels[4*x],pixels[4*x+1],pixels[4*x+2],pixels[4*x+3]);
            ok = false;
            break;
        }
    }
    SDL_UnmapGPUTransferBuffer(device,transfer);
    return ok;
}

sprites::Scene syntheticScene() {
    // OBJET4 patches two 2x2 regions in image 21 (zero-based), at X=0
    // and X=62, Y=6. Tick 4 selects a different pair of source images.
    sprites::Scene scene;
    scene.objetBank = 4;
    scene.animateImages = true;
    scene.bank.images.resize(26);
    auto setImage = [&](unsigned slot, int w, int h, Uint8 red, Uint8 index) {
        scene.bank.images.at(slot) = {{w,h,std::vector<vortex::Rgb>(w*h,{red,0,0})},
                                      0,0,std::vector<Uint8>(w*h,index)};
    };
    setImage(21,64,8,90,1);
    setImage(22,2,2,12,1);
    setImage(23,2,2,130,0);
    setImage(24,2,2,100,1);
    setImage(25,2,2,220,1);
    scene.objects.push_back({64,0,0,8,21});
    return scene;
}

bool exercise(SDL_GPUDevice* device, SDL_GPUTransferBuffer* transfer, const char* original) {
    auto scene = syntheticScene();
    if (original) {
        scene.bank = sprites::load(std::filesystem::path(original),4,4);
        // Keep the 67x93 image's native anchor (34,88); at unit scale this
        // places its upper-left texel at screen (64,12), like the fixture.
        scene.objects[0] = {64,-34,-88,93,21};
    }
    vortex::PreparedRayScene empty;
    const vortex::first_person::View view{{},{128,24,1,0,1,64,0},2,64,empty};
    vortex::first_person::SpriteLayer layer{&scene.bank,&scene.objects};
    vortex::first_person::SceneStyle style;
    style.layers = &layer;
    style.layerCount = 1;
    style.floorColor = style.ceilingColor = 0x070000ff;
    vortex::gpu::SceneRenderer renderer(device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
    vortex::gpu::Materials materials(device);
    if (!materials.initialize({{nullptr,{0,0,0}}})) return false;
    auto frame = [&](unsigned tick, Uint8 left, Uint8 right, std::uint64_t hash) {
        sprites::composeImages(scene,tick,false);
        return renderer.render(view,style,materials,
                   [](const void*,const vortex::RayHit&) { return vortex::gpu::WallTexels{}; },
                   nullptr,{},{},{1,0})
            && readRow(device,renderer.colorTarget(),transfer,left,right,original ? hash : 0);
    };
    // FNV-1a of the 64 RGBA pixels in source row 6, computed directly from
    // OBJET4.SPR records 21..25 and PAL4.PAL. Source zero reveals dark red.
    constexpr auto initial = 0x6c25cab6ca6c23c5ull, changed = 0x85d9b24e039bbb1dull;
    if (!frame(0,12,100,initial)) return false;
    const auto generation = renderer.spriteAtlasGeneration();
    // The transparent patch reveals the original background; red 130 is masked.
    if (!frame(4,7,220,changed) || !frame(0,12,100,initial)) return false;
    return renderer.spriteAtlasGeneration() == generation ||
           SDL_SetError("OBJET content update rebuilt the resident sprite atlas");
}
}

int main(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 77;
    auto* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_SPIRV |
                                      SDL_GPU_SHADERFORMAT_DXIL,false,nullptr);
    if (!device) {
        SDL_Quit();
        return 77;
    }
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = 64 * 4;
    auto* transfer = SDL_CreateGPUTransferBuffer(device,&info);
    bool ok = false;
    try {
        ok = transfer && exercise(device,transfer,argc == 2 ? argv[1] : nullptr);
    } catch (const std::exception& e) {
        SDL_SetError("%s",e.what());
    }
    if (!ok) std::fprintf(stderr,"%s\n",SDL_GetError());
    if (transfer) SDL_ReleaseGPUTransferBuffer(device,transfer);
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    return ok ? 0 : 1;
}
