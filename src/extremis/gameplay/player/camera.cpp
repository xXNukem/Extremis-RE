#include "extremis/gameplay/player/camera.h"

#include <array>

vortex::CameraPose Camera::renderPose() const
{
    return {x,y,angle};
}

double Camera::viewHeight() const
{
    constexpr std::array offsets{0, 5, 8, 9, 10, 9, 8, 5, 0};
    static_assert(offsets.size() * 16 == bobCycle);
    return postureHeight + offsets.at(bobPhase >> 4);
}
