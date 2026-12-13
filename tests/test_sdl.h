#pragma once

#include "../src/platform/sdl/diagnostic_session.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace extremis_test {
using platform::sdl::diagnostics::checkSdl;
using platform::sdl::diagnostics::Renderer;
using platform::sdl::diagnostics::SdlSession;
using platform::sdl::diagnostics::Window;

// SDL borrows writable storage while saving the 320x200 RGBA canvas.
inline void saveDosFrame(std::vector<std::uint32_t>& pixels, const char* path)
{
    checkSdl(pixels.size() == 320 * 200, "Unexpected DOS frame size");
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurfaceFrom(320, 200, SDL_PIXELFORMAT_RGBA8888, pixels.data(), 320 * 4),
        SDL_DestroySurface);
    checkSdl(bool(surface));
    checkSdl(SDL_SaveBMP(surface.get(), path));
}

// Wait for the dummy audio callback. The caller checks the final counters.
template<class Ready>
void waitForMixer(Ready ready)
{
    const auto deadline = SDL_GetTicks() + 1500;
    while (!ready() && SDL_GetTicks() < deadline) SDL_Delay(5);
}

inline bool pushQuit() noexcept
{
    SDL_Event event{};
    event.type = SDL_EVENT_QUIT;
    return SDL_PushEvent(&event);
}

inline SDL_Renderer* defaultRenderer(SDL_Window* window)
{
    return SDL_CreateRenderer(window, nullptr);
}

inline SDL_Renderer* softwareRenderer(SDL_Window* window)
{
    return SDL_CreateRenderer(window, "software");
}

class SdlSubsystem {
public:
    SdlSubsystem(SDL_InitFlags flags, const char* message) : flags_(flags)
    {
        checkSdl(SDL_InitSubSystem(flags_), message);
    }
    SdlSubsystem(const SdlSubsystem&) = delete;
    SdlSubsystem& operator=(const SdlSubsystem&) = delete;
    ~SdlSubsystem() { SDL_QuitSubSystem(flags_); }

private:
    SDL_InitFlags flags_;
};
} // namespace extremis_test
