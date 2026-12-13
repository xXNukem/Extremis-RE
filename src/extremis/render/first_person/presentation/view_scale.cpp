#include "extremis/render/first_person/presentation/view_scale.h"
#include "extremis/ui/original_hud.h"

namespace extremis {

// Original non-square pixels and panel. Horizontal extension is capped at 3x.
const vortex::CanvasProfile displayProfile{hud::width,hud::viewHeight,hud::height,4.0/3.0,hud::width*3};

double selectedAspect(unsigned choice, int automaticWidth, int automaticHeight)
{
    return choice == 0 ? 4.0 / 3.0 :
           choice == 1 ? 16.0 / 9.0 :
           choice == 2 ? 21.0 / 9.0 : double(automaticWidth) / automaticHeight;
}

int dosViewWidth(double aspect)
{
    return displayProfile.logicalWidth(aspect);
}

} // namespace extremis
