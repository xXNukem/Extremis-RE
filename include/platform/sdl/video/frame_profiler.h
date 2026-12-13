#pragma once
// VORTEX_DEBUG_PROFILER_V1
// SDL frame telemetry, collected only by instrumented builds.
#include <vortex/core/frame_metrics.h>
#include <cstddef>

namespace platform::sdl::video_profiling {
enum Stage : std::size_t { Rays, Walls, Planes, Sprites, Hud, Composition, Present, Geometry, Queue, WorkerWorld, Count };

using Snapshot = vortex::FrameMetrics<Count>::Snapshot;

class FrameProfiler : public vortex::FrameMetrics<Count> {
public:
    FrameProfiler();
    void endFrame();
};
} // namespace platform::sdl::video_profiling
