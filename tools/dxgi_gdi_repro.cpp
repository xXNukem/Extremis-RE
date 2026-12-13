// Manual visual test. Space switches after an actual D3D12 presentation.
#include "../src/platform/sdl/diagnostic_session.h"

#include <SDL3/SDL.h>
#include "vortex/gpu/presenter.h"

#include <cstdio>
#include <exception>
#include <string_view>

namespace {
int run(bool freshWindow)
{
    using platform::sdl::diagnostics::Renderer;
    using platform::sdl::diagnostics::Window;
    Window window(SDL_CreateWindow("D3D12 blue - press Space for GDI green", 640, 360, 0), SDL_DestroyWindow);
    Renderer renderer(window ? SDL_CreateRenderer(window.get(), "gpu") : nullptr, SDL_DestroyRenderer);
    if (!renderer) {
        std::fprintf(stderr, "Presentation failed: %s\n", SDL_GetError());
        return 1;
    }
    auto* device = vortex::gpu::presenterDevice(renderer.get());
    const char* driver = device ? SDL_GetGPUDeviceDriver(device) : nullptr;
    bool ok = driver && std::string_view(driver) == "direct3d12";
    bool software=false, presented=false, running=true;
    auto report=[&] {
        const char* name = SDL_GetRendererName(renderer.get());
        std::printf("renderer=%s id=%lu HWND=%p\n", name ? name : "",
            static_cast<unsigned long>(SDL_GetWindowID(window.get())),
            SDL_GetPointerProperty(SDL_GetWindowProperties(window.get()),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
        std::fflush(stdout);
    };
    if (ok) report();
    while (ok && running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type==SDL_EVENT_QUIT || (e.type==SDL_EVENT_KEY_DOWN && e.key.key==SDLK_ESCAPE))
                running=false;
            if (presented && !software && e.type==SDL_EVENT_KEY_DOWN && e.key.key==SDLK_SPACE) {
                // This probe deliberately retires DXGI first in both runs.
                // The independent variable is reuse of the previous HWND.
                renderer.reset();
                if (freshWindow) {
                    SDL_Renderer* softwareRenderer = nullptr;
                    auto* replacement = vortex::gpu::createSoftwarePresentationWindow(window.get(), &softwareRenderer);
                    if (replacement) window.reset(replacement);
                    renderer.reset(softwareRenderer);
                } else {
                    renderer.reset(SDL_CreateRenderer(window.get(), SDL_SOFTWARE_RENDERER));
                }
                ok = bool(renderer);
                if (!ok) break;
                software=true;
                report();
            }
        }
        if (!ok || !running) break;
        SDL_FRect marker{float((SDL_GetTicks()/4)%600),150,40,60};
        auto* current = renderer.get();
        ok=SDL_SetRenderDrawColor(current,0,software?140:0,software?0:160,255) &&
            SDL_RenderClear(current) && SDL_SetRenderDrawColor(current,255,255,255,255) &&
            SDL_RenderFillRect(current,&marker) && SDL_RenderPresent(current);
        presented=ok;
    }
    if (!ok) std::fprintf(stderr,"Presentation failed: %s\n",SDL_GetError());
    return ok ? 0 : 1;
}
} // namespace

int main(int argc,char** argv) {
    if (argc!=2 || (std::string_view(argv[1])!="same" && std::string_view(argv[1])!="fresh")) {
        std::fprintf(stderr,"Usage: dxgi_gdi_repro same|fresh\n");
        return 2;
    }
    SDL_SetHintWithPriority(SDL_HINT_GPU_DRIVER,"direct3d12",SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0",SDL_HINT_OVERRIDE);
    try {
        const platform::sdl::diagnostics::SdlSession video(SDL_INIT_VIDEO);
        return run(std::string_view(argv[1]) == "fresh");
    } catch (const std::exception&) {
        return 1;
    }
}
