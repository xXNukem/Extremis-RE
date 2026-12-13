#pragma once

#include <SDL3/SDL.h>
#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace render_benchmark {
enum Stage { Clear, Background, Planes, Rays, Walls, Upload, Queue, Overlay, Present, Total, Count };
using Timings = std::array<double, Count>;
struct Target {
    vortex::presentation::Display display;
    vortex::presentation::FrameTexture texture;
    int width = 0, height = 0;
};
struct Samples {
    std::vector<Timings> stages;
    std::vector<double> production;
};
Target createTarget(int width, int height, bool windowed);
double mean(const std::vector<double>& samples);

// Both benchmarks report nearest ranks. For even counts p50 is the lower middle sample.
inline double nearestRank(const std::vector<double>& sorted, double fraction)
{
    if (sorted.empty() || !(fraction > 0 && fraction <= 1))
        throw std::invalid_argument("Invalid percentile or empty sample");
    const auto rank = static_cast<std::size_t>(std::ceil(fraction * static_cast<double>(sorted.size())));
    return sorted.at(rank - 1);
}

inline void pumpEvents(const char* onClose)
{
    const auto status = vortex::input::pollWindow(0, [](const SDL_Event& event) {
        return !vortex::input::closeRequested(event, 0, true);
    });
    if (status != vortex::input::PumpStatus::ready) throw std::runtime_error(onClose);
}
} // namespace render_benchmark
