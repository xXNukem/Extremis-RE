#include "extremis/gameplay/player/player_control.h"
#include <vortex/world/player_motion.h>
#include <algorithm>
#include <cmath>

namespace player {
namespace {
vortex::WalkState walkState(Camera& camera)
{
    return {camera.postureTime,camera.bobStartX,camera.bobStartY,camera.bobPhase};
}
}

unsigned update(Camera& camera, const Input& input, double seconds, const Settings& settings,
            const collision::World* world, bool audioEnabled, const MovementConstraint& constrain,
            const MovementConstraint& beforeWalls)
{
    if (!std::isfinite(seconds) || seconds<0) return 0;
    const vortex::PlanarMotion<Camera> motion{world,settings.collision.slide()};
    const vortex::PlanarInput control{input.forward,input.right,input.turnLeft*settings.turnSpeed,
                                       -input.mouseX,settings.mouseSensitivity};
    // Port movement speed. Native step 10 at 18 Hz supplies the ratio for
    // deceleration by two and the audio-dependent head-bob restart phase.
    const vortex::WalkCycle cycle{1./18,1e-12,144,audioEnabled ? 28u : 7u};
    return motion.advance(camera,walkState(camera),control,seconds,cycle,[&] {
        if (camera.postureHeight>=150)
            camera.movementStep=input.run ? 10*settings.runMultiplier : 10;
        if (input.blockMovement) return vortex::WalkRate{};
        return vortex::WalkRate{settings.moveSpeed*(camera.movementStep/10),
                                unsigned(std::floor(16*camera.movementStep/10))};
    },[&] {
        camera.postureHeight=std::clamp(camera.postureHeight+(input.crouch ? -10 : 10),100.,165.);
        if (camera.postureHeight<150)
            camera.movementStep=std::max(10.,camera.movementStep-2);
    },beforeWalls,constrain);
}

void recoil(Camera& camera, const collision::World& world, const collision::Settings& settings,
            const MovementConstraint& beforeWalls, const MovementConstraint& constrain)
{
    // DOS 2 * min(30, floor(180/FPS)), adapted to the existing 18 Hz clock.
    const vortex::PlanarMotion<Camera> motion{&world,settings.slide()};
    motion.impulse(camera,walkState(camera),-20,beforeWalls,constrain);
}
} // namespace player
