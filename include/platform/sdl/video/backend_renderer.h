#pragma once
#include <SDL3/SDL.h>
#ifdef EXTREMIS_VORTEX_GPU
#include "vortex/gpu/presenter.h"
#endif
#include <string>
#include <string_view>

namespace platform::sdl {
enum class RenderBackend : unsigned { Automatic, CPU, GPU };

inline RenderBackend requestedBackend(RenderBackend saved, const char* overrideValue)
{
    const std::string_view value = overrideValue ? overrideValue : "";
    if (value == "gpu") return RenderBackend::GPU;
    if (value == "cpu") return RenderBackend::CPU;
    if (value == "auto") return RenderBackend::Automatic;
    if (!value.empty()) {
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Ignoring invalid EXTREMIS_RENDER_BACKEND: %s", overrideValue);
    }
    return saved;
}

inline const char* activeGpuApi(SDL_Renderer* renderer)
{
#ifdef EXTREMIS_VORTEX_GPU
    return vortex::gpu::presenterApi(renderer);
#else
    (void)renderer;
    return nullptr;
#endif
}

// The caller owns the renderer. Automatic fallback is logged, but a failure
// message for the UI is only returned for an explicit GPU request.
inline SDL_Renderer* createBackendRenderer(SDL_Window* window, RenderBackend saved = RenderBackend::CPU,
                                           bool (*validateGpu)(SDL_Renderer*) = nullptr,
                                           std::string* forcedGpuFailure = nullptr)
{
    if (forcedGpuFailure) forcedGpuFailure->clear();
    const auto request = requestedBackend(saved, SDL_getenv("EXTREMIS_RENDER_BACKEND"));
    if (request != RenderBackend::CPU) {
#ifdef EXTREMIS_VORTEX_GPU
#ifdef __APPLE__
        constexpr auto formats = SDL_GPU_SHADERFORMAT_MSL;
#else
        constexpr auto formats = SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV;
#endif
        if (auto* renderer = vortex::gpu::createPresenter(window, formats, validateGpu)) return renderer;
        const std::string reason = SDL_GetError();
#else
        (void)validateGpu;
        const std::string reason = "VORTEX_ENABLE_GPU=OFF";
#endif
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Vortex GPU unavailable (%s). Using Vortex CPU.", reason.c_str());
        if (request == RenderBackend::GPU && forcedGpuFailure) {
            *forcedGpuFailure = reason.empty() ? "SDL GPU" : reason;
        }
    }
    return SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER);
}
} // namespace platform::sdl
