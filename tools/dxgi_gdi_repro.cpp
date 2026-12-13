// Manual visual test. Space switches after an actual D3D12 presentation.
#include <SDL3/SDL.h>
#include "vortex/gpu/presenter.h"
#include <vortex/platform/sdl_presentation.h>
#include <cstdio>
#include <string_view>

int main(int argc,char** argv) {
    if (argc!=2 || (std::string_view(argv[1])!="same" && std::string_view(argv[1])!="fresh")) {
        std::fprintf(stderr,"Usage: dxgi_gdi_repro same|fresh\n");
        return 2;
    }
    SDL_SetHintWithPriority(SDL_HINT_GPU_DRIVER,"direct3d12",SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0",SDL_HINT_OVERRIDE);
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    vortex::presentation::Display display;
    if (!display.open({"D3D12 blue - press Space for GDI green",640,360},
                      [](SDL_Window* w){return SDL_CreateRenderer(w,"gpu");})) {
        std::fprintf(stderr,"Presentation failed: %s\n",SDL_GetError());
        SDL_Quit();
        return 1;
    }
    const auto handles=display.handles();
    auto& window=handles.window;
    auto& renderer=handles.renderer;
    auto* device=vortex::gpu::presenterDevice(renderer);
    bool ok=device && std::string_view(SDL_GetGPUDeviceDriver(device))=="direct3d12";
    bool software=false, presented=false, running=true;
    auto report=[&] {
        std::printf("renderer=%s id=%u HWND=%p\n",SDL_GetRendererName(renderer),SDL_GetWindowID(window),
            SDL_GetPointerProperty(SDL_GetWindowProperties(window),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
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
                SDL_DestroyRenderer(renderer);
                renderer=nullptr;
                if (std::string_view(argv[1])=="fresh") {
                    auto* replacement=vortex::gpu::createSoftwarePresentationWindow(window,&renderer);
                    if (replacement) { SDL_DestroyWindow(window); window=replacement; }
                } else renderer=SDL_CreateRenderer(window,SDL_SOFTWARE_RENDERER);
                ok=renderer!=nullptr;
                if (!ok) break;
                software=true;
                report();
            }
        }
        if (!ok || !running) break;
        SDL_FRect marker{float((SDL_GetTicks()/4)%600),150,40,60};
        ok=SDL_SetRenderDrawColor(renderer,0,software?140:0,software?0:160,255) &&
            SDL_RenderClear(renderer) && SDL_SetRenderDrawColor(renderer,255,255,255,255) &&
            SDL_RenderFillRect(renderer,&marker) && SDL_RenderPresent(renderer);
        presented=ok;
    }
    if (!ok) std::fprintf(stderr,"Presentation failed: %s\n",SDL_GetError());
    display.close();
    SDL_Quit();
    return ok?0:1;
}
