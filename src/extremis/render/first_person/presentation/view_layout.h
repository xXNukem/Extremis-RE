#pragma once
#include <vortex/core/graphics/display_layout.h>
#include <vortex/render/first_person/postprocess/fisheye_effect.h>

struct VideoRenderSettings;

namespace extremis::render_detail {
inline constexpr vortex::FisheyeEffect::Settings fisheyeSettings{5.0 / 6.0, 0.20};
using ViewLayout=vortex::CanvasView;

ViewLayout viewLayout(int outputWidth, int outputHeight, bool withHud,
                      const VideoRenderSettings& video);
} // namespace extremis::render_detail
