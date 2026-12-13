#include "platform/sdl/video/frame_profiler.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <cstddef>
#include <cstdint>

namespace platform::sdl::video_profiling {

FrameProfiler::FrameProfiler()
    : vortex::FrameMetrics<Count>([]() -> std::uint64_t { return SDL_GetTicksNS(); },1000000000ULL)
{}

void FrameProfiler::endFrame()
{
    if (!finish()) return;
    const auto& displayed = snapshot();
    const auto& ms = displayed.ms;
    SDL_Log("VORTEX PERF DEBUG: fps=%.1f frame=%.2fms ray=%.2fms wall=%.2fms planes=%.2fms "
            "sprites=%.2fms hud=%.2fms compose+SDL=%.2fms present=%.2fms other=%.2fms worker_world=%.2fms",
            displayed.fps, displayed.totalMs, ms[Rays] + ms[Geometry], ms[Walls], ms[Planes], ms[Sprites],
            ms[Hud], ms[Composition] + ms[Queue], ms[Present], displayed.otherMs, ms[WorkerWorld]);
}

} // namespace platform::sdl::video_profiling
