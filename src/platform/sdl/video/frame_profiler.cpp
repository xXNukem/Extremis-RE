#include <cstddef>
#include <cstdint>
#include "platform/sdl/video/frame_profiler.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

namespace platform::sdl::video_profiling {

FrameProfiler::FrameProfiler()
    : vortex::FrameMetrics<Count>([]() -> std::uint64_t { return SDL_GetTicksNS(); },1000000000ULL)
{}

void FrameProfiler::endFrame()
{
    if (!finish()) return;
    const auto& displayed=snapshot();
    SDL_Log("VORTEX PERF DEBUG: fps=%.1f frame=%.2fms ray=%.2fms wall=%.2fms planes=%.2fms sprites=%.2fms hud=%.2fms compose+SDL=%.2fms present=%.2fms other=%.2fms worker_world=%.2fms",
        displayed.fps,displayed.totalMs,displayed.ms[Rays]+displayed.ms[Geometry],displayed.ms[Walls],
        displayed.ms[Planes],displayed.ms[Sprites],displayed.ms[Hud],
        displayed.ms[Composition]+displayed.ms[Queue],displayed.ms[Present],displayed.otherMs,
        displayed.ms[WorkerWorld]);
}

} // namespace platform::sdl::video_profiling
