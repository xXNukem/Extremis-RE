#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/overlay_layout.h>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "extremis/ui/frame_composition.h"

#include "extremis/ui/original_hud.h"

#include <algorithm>
#include <stdexcept>

namespace extremis {
namespace {
constexpr int cornerCounts[10] = {60, 48, 40, 32, 24, 20, 16, 12, 8, 4};
} // namespace

void copyHudView(const std::vector<std::uint32_t>& pixels, std::vector<std::uint32_t>& composed,
                 int width, int height, bool nativeMax, int renderScale)
{
    const vortex::OverlayLayout layout{width,height,hud::width,hud::viewHeight,hud::height,nativeMax};
    if (!vortex::captureOverlay(layout,pixels,composed,renderScale))
        throw std::invalid_argument("Invalid original HUD view");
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
    const vortex::OverlayLayout layout{width,height,hud::width,hud::viewHeight,hud::height,nativeComposed};
    if (withHud && !hudRenderer && (height>hud::viewHeight || width>hud::width))
        return {nullptr,0,"Missing HUD border"};
    const auto* frame=vortex::resolveOverlay(layout,pixels,withHud ? &composed : nullptr,wideComposed,
        vortex::OverlayKey::capturedWorld,hudRenderer ? &hudRenderer->border() : nullptr,coordinates);
    if (!frame) return {nullptr,0,"Invalid HUD composition"};
    return {frame->data(),layout.output(withHud,false,4.f/3).aspect,nullptr};
}

} // namespace extremis
