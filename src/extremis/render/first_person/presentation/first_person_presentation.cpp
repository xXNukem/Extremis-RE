#include "extremis/render/first_person/presentation/first_person_view.h"
#ifdef EXTREMIS_DEBUG_MENU
#include "platform/sdl/video/frame_profiler.h"
#endif
#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

bool FirstPersonRenderer::presentFrame(int outputWidth,int outputHeight,const hud::Renderer* hud,
                                       extremis::PaletteTint tint)
{
    const auto& request=overlay_.request();
    const auto extent=request.layout.output(hud!=nullptr,false,hud::displayAspect);
    const auto* upload=[&] {
#ifdef EXTREMIS_DEBUG_MENU
        using namespace platform::sdl::video_profiling;
        FrameProfiler::Scope timer(profiler_,Composition);
#endif
        vortex::ChannelTables tables;
        const bool filter=tint.percent || tint.optics;
        if (filter) tables=extremis::tintChannels(tint,false,0);
        return compositor_.compose(request.layout,overlay_.world(),hud ? &overlay_.image() : nullptr,
            vortex::OverlayKey::capturedWorld,hud ? &hud->border() : nullptr,filter ? &tables : nullptr);
    }();
    if (!upload) return SDL_SetError("Invalid HUD composition");
#ifdef EXTREMIS_DEBUG_MENU
    using namespace platform::sdl::video_profiling;
    FrameProfiler::Scope queueTimer(profiler_,Queue);
#endif
    const auto* previous=uploadTexture_.texture();
    if (!uploadTexture_.prepare(renderer_,extent.width,extent.height)) return false;
    if (hud && previous!=uploadTexture_.texture())
        SDL_Log("VORTEX VIDEO: salida SDL=%dx%d; selector=%dx%d; mundo 3D=%dx%d; HUD DOS=320x200",
                outputWidth,outputHeight,video_.mode.requestedSize.width,video_.mode.requestedSize.height,
                request.layout.width,request.layout.height);
    return uploadTexture_.queue(upload,outputWidth,outputHeight,extent.aspect);
}

bool FirstPersonRenderer::drawFrame(const std::vector<std::uint32_t>& pixels)
{
    if (pixels.size()!=hud::width*hud::height) return SDL_SetError("Invalid presentation framebuffer");
    if (!pickupTexture_.prepare(renderer_,hud::width,hud::height)) return false;
    auto& image=overlay_.canvas(hud::width,hud::height);
    image=pixels;
    int width,height;
    return SDL_GetRenderOutputSize(renderer_,&width,&height) && pickupTexture_.queue(&image,width,height,hud::displayAspect);
}
