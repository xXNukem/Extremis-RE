#pragma once

#include "platform/sdl/video/frame_profiler.h"

struct SDL_Renderer;

namespace app::diagnostics {
bool drawGameplayFps(SDL_Renderer* renderer, double gameplayFps,
                     const platform::sdl::video_profiling::Snapshot& snapshot);
}
