#include "extremis/render/first_person/presentation/view_scale.h"
#include "view_layout.h"
#include "extremis/render/first_person/presentation/video_render_settings.h"
#include <algorithm>

namespace extremis::render_detail {
ViewLayout viewLayout(int outputWidth, int outputHeight, bool withHud,
                      const VideoRenderSettings& video)
{
    if (!withHud) return {outputWidth,outputHeight,outputWidth,1,false};
    const auto aspect=extremis::selectedAspect(video.preferences.aspectChoice,outputWidth,outputHeight);
    const auto& mode=video.mode;
    vortex::DisplayExtent native{mode.nativeWidth,mode.nativeHeight};
    auto view=displayProfile.project(aspect,std::max(1,mode.renderScale),
                                    mode.nativeMax && native.valid() ? native : vortex::DisplayExtent{});
    view.nativeMax=mode.nativeMax;
    return view;
}
} // namespace extremis::render_detail

namespace extremis {
RequestedVideoSize composedViewSize(int outputWidth, int outputHeight, const VideoRenderSettings& video)
{
    const auto layout = render_detail::viewLayout(outputWidth,outputHeight,true,video);
    return {layout.width,displayProfile.overlay(layout).rows()};
}
}
