#pragma once
#include <vortex/core/graphics/display_layout.h>

struct VideoRenderSettings;

namespace extremis::render_detail {
using ViewLayout=vortex::CanvasView;

ViewLayout viewLayout(int outputWidth, int outputHeight, bool withHud,
                      const VideoRenderSettings& video);
} // namespace extremis::render_detail
