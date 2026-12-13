#pragma once

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <stdexcept>

namespace platform::sdl::diagnostics {
using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;

// Read the diagnostic after the SDL operation, even with unspecified argument order.
inline void checkSdl(bool success, const char* message = nullptr)
{
    if (!success) throw std::runtime_error(message ? message : SDL_GetError());
}

// Only the outer owner of an SDL diagnostic may quit SDL. Declare it before displays and audio.
class SdlSession {
public:
    explicit SdlSession(SDL_InitFlags flags, const char* message = nullptr)
    {
        if (!SDL_Init(flags)) {
            const std::runtime_error error(message ? message : SDL_GetError());
            SDL_Quit();
            throw error;
        }
    }
    SdlSession(const SdlSession&) = delete;
    SdlSession& operator=(const SdlSession&) = delete;
    ~SdlSession() { SDL_Quit(); }
};
} // namespace platform::sdl::diagnostics
