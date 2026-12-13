#pragma once

#include "extremis/gameplay/player/camera.h"
#include <functional>
#include "extremis/world/player_collision.h"

namespace player {
struct Settings {
    double moveSpeed = 300.0; // Provisional world units / second.
    double runMultiplier = 2.0; // DOS maximum speed is twice the walking step.
    double turnSpeed = 1.5; // Existing arrow rotation, radians / second.
    double mouseSensitivity = 0.003; // Provisional radians / relative mouse unit.
    collision::Settings collision;
};
struct Input {
    double forward = 0;
    double right = 0;
    double turnLeft = 0;
    double mouseX = 0;
    bool run = false;
    bool crouch = false;
    bool blockMovement = false; // Reaction suppresses translation, not turning/posture.
};

// Planar movement and fixed-step camera posture with optional static collisions.
// Throws std::invalid_argument if the gait increment cannot be represented.
using MovementConstraint = std::function<void(const Camera&, Camera&)>;
unsigned update(Camera& camera, const Input& input, double seconds,
            const Settings& settings = {}, const collision::World* world = nullptr,
            bool audioEnabled = true, const MovementConstraint& constrain = {},
            const MovementConstraint& beforeWalls = {});
// One reaction tick; duration and damage remain owned by enemies::System.
void recoil(Camera& camera, const collision::World& world,
            const collision::Settings& settings = {}, const MovementConstraint& beforeWalls = {},
            const MovementConstraint& constrain = {});
} // namespace player
