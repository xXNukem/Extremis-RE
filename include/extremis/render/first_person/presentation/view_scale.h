#pragma once

#include "extremis/render/first_person/presentation/video_render_settings.h"

#include <vortex/core/graphics/display_layout.h>

namespace extremis {
extern const vortex::CanvasProfile displayProfile;
double selectedAspect(unsigned choice, int automaticWidth, int automaticHeight);
int dosViewWidth(double aspect);
RequestedVideoSize composedViewSize(int outputWidth, int outputHeight, const VideoRenderSettings& video);
}
