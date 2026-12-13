#pragma once

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>
#include <array>
#include <memory>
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
double percentile(std::vector<double> samples, double fraction);
} // namespace render_benchmark
