#include "extremis/render/first_person/presentation/first_person_view.h"
#ifdef EXTREMIS_DEBUG_MENU
#include "platform/sdl/video/frame_profiler.h"
#endif
#include <SDL3/SDL.h>
#include <vortex/core/graphics/frame_operations.h>

#include <cstdint>
#include <vector>

interaction::Point FirstPersonRenderer::interactionPoint(float windowX, float windowY) const
{
    int width{}, height{};
    float x{}, y{};
    if (!overlay_.ready() || !SDL_GetRenderOutputSize(renderer_, &width, &height) ||
        !SDL_RenderCoordinatesFromWindow(renderer_, windowX, windowY, &x, &y)) return {};
    const auto& layout = overlay_.request().layout;
    const auto output = layout.output(true, false, hud::displayAspect);
    const auto rect = vortex::centeredFrame(width, height, output.aspect);
    if (!(x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height)) return {};
    const int column = int((x - rect.x) * output.width / rect.width);
    const int row = int((y - rect.y) * output.height / rect.height);
    return {layout.panelColumn(column), row < layout.height ? int(row / layout.scale())
                                                           : layout.viewRows + layout.panelRow(row)};
}

bool FirstPersonRenderer::presentFrame(int outputWidth,int outputHeight,const vortex::OverlayBorder* border,
                                       extremis::PaletteTint tint)
{
    const auto& request=overlay_.request();
    const auto extent=request.layout.output(border!=nullptr,false,hud::displayAspect);
    const auto* upload=[&] {
#ifdef EXTREMIS_DEBUG_MENU
        using namespace platform::sdl::video_profiling;
        FrameProfiler::Scope timer(profiler_,Composition);
#endif
        vortex::ChannelTables tables;
        const bool filter=tint.percent || tint.optics;
        if (filter) tables=extremis::tintChannels(tint,false,0);
        return compositor_.compose(request.layout,overlay_.world(),border ? &overlay_.image() : nullptr,
            vortex::OverlayKey::capturedWorld,border,filter ? &tables : nullptr);
    }();
    if (!upload) return SDL_SetError("Invalid HUD composition");
#ifdef EXTREMIS_DEBUG_MENU
    using namespace platform::sdl::video_profiling;
    FrameProfiler::Scope queueTimer(profiler_,Queue);
#endif
    const auto* previous=uploadTexture_.texture();
    if (!uploadTexture_.prepare(renderer_,extent.width,extent.height)) return false;
    if (border && previous!=uploadTexture_.texture())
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
