#include "extremis/gameplay/player/player_control.h"
#include <vortex/world/player_motion.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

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
    const vortex::WalkCycle cycle{1. / 18, 1e-12, Camera::bobCycle, audioEnabled ? 28u : 7u};
    const auto sampleRate = [&] {
        if (camera.postureHeight >= Camera::runHeight) {
            camera.movementStep = input.run ? Camera::walkingStep * settings.runMultiplier : Camera::walkingStep;
        }
        if (input.blockMovement) return vortex::WalkRate{};

        // Multiply before dividing to preserve rounding at gait boundaries.
        const double phase = std::floor(16 * camera.movementStep / Camera::walkingStep);
        if (!(phase >= 0 && phase <= std::numeric_limits<unsigned>::max())) {
            throw std::invalid_argument("Invalid gait increment");
        }
        const double speed = settings.moveSpeed * (camera.movementStep / Camera::walkingStep);
        return vortex::WalkRate{speed, static_cast<unsigned>(phase)};
    };
    const auto advancePosture = [&] {
        const double next = camera.postureHeight + (input.crouch ? -10 : 10);
        camera.postureHeight = std::clamp(next, 100., Camera::eyeHeight);
        if (camera.postureHeight < Camera::runHeight)
            camera.movementStep = std::max(Camera::walkingStep, camera.movementStep - 2);
    };
    return motion.advance(camera, walkState(camera), control, seconds, cycle, sampleRate, advancePosture,
                          beforeWalls, constrain);
}

void recoil(Camera& camera, const collision::World& world, const collision::Settings& settings,
            const MovementConstraint& beforeWalls, const MovementConstraint& constrain)
{
    // DOS 2 * min(30, floor(180/FPS)), adapted to the existing 18 Hz clock.
    const vortex::PlanarMotion<Camera> motion{&world,settings.slide()};
    motion.impulse(camera,walkState(camera),-20,beforeWalls,constrain);
}
} // namespace player
