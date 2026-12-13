#include "extremis/ui/frame_composition.h"

#include "extremis/ui/original_hud.h"

#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/overlay_layout.h>

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace extremis {
void copyHudView(const std::vector<std::uint32_t>& pixels, std::vector<std::uint32_t>& composed,
                 int width, int height, bool nativeMax, int renderScale)
{
    const vortex::OverlayLayout layout{width,height,hud::width,hud::viewHeight,hud::height,nativeMax};
    if (!vortex::captureOverlay(layout,pixels,composed,renderScale))
        throw std::invalid_argument("Invalid original HUD view");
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
    return {frame->data(),layout.output(withHud,false,hud::displayAspect).aspect,nullptr};
}

} // namespace extremis
