#include "extremis/render/first_person/presentation/view_scale.h"
#include "extremis/ui/original_hud.h"

namespace extremis {

// Original non-square pixels and panel. Horizontal extension is capped at 3x.
const vortex::CanvasProfile displayProfile{hud::width,hud::viewHeight,hud::height,4.0/3.0,hud::width*3};

double selectedAspect(unsigned choice, int automaticWidth, int automaticHeight)
{
    switch (choice) {
    case 0: return displayProfile.displayAspect;
    case 1: return 16.0 / 9.0;
    case 2: return 21.0 / 9.0;
    default: return double(automaticWidth) / automaticHeight;
    }
}

int dosViewWidth(double aspect)
{
    return displayProfile.logicalWidth(aspect);
}

} // namespace extremis
