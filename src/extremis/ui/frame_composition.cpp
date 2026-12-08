#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/overlay_layout.h>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "extremis/ui/frame_composition.h"

#include "extremis/ui/original_hud.h"

#include <algorithm>
#include <cmath>

namespace extremis {
namespace {
constexpr int cornerCounts[10] = {60, 48, 40, 32, 24, 20, 16, 12, 8, 4};
} // namespace

void copyHudView(const std::vector<std::uint32_t>& pixels, std::vector<std::uint32_t>& composed,
                 int width, int height, bool nativeMax, int renderScale)
{
    if (width==hud::width && height<=hud::viewHeight) {
        std::copy(pixels.begin(),pixels.end(),composed.begin());
        return;
    }
    const double scale=height<=hud::viewHeight ? 1 :
        (nativeMax ? double(height)/hud::viewHeight : renderScale);
    const double inset=nativeMax && height>hud::viewHeight ? (width/scale-hud::width)*.5 :
        double((width/int(scale)-hud::width)/2);
    vortex::blitNearest(pixels.data(),width,height,width,composed.data(),hud::width,
                        hud::width,hud::viewHeight,inset,0,scale,scale);
}

int helmetMargin(int y) {
    const int row=std::min(y,hud::viewHeight-1-y);
    return row>=0 && row<10 ? cornerCounts[row] : 0;
}

ComposedFrame composeFrame(const std::vector<std::uint32_t>& pixels,
    const std::vector<std::uint32_t>& composed, std::vector<std::uint32_t>& wideComposed,
    int width, int height, bool withHud, bool nativeComposed, const hud::Renderer* hudRenderer,
    vortex::OverlayCoordinates* coordinates)
{
    if (withHud && (height>hud::viewHeight || width>hud::width)) {
        const vortex::OverlayLayout layout{width,height,hud::width,hud::viewHeight,hud::height,nativeComposed};
        if (!hudRenderer || !vortex::composeOverlay(layout,pixels,composed,wideComposed,helmetMargin,
            [&](int row,bool right) {return hudRenderer->panelBackgroundEdge(row,right);},coordinates))
            return {nullptr,0,"Invalid HUD composition"};
        return {wideComposed.data(),(4.f/3)*(float(width)/(hud::width*float(layout.scale()))),nullptr};
    }
    // 320x200 was displayed on a 4:3 CRT (non-square VGA pixels).
    const float ratio = withHud ? (4.f/3.f)*(float(width)/float(hud::width)) : 0.f;
    return {(withHud ? composed : pixels).data(), ratio, nullptr};
}

} // namespace extremis
