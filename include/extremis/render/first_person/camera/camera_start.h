#pragma once

#include "extremis/gameplay/player/camera.h"

namespace game_lab { struct Level; struct PlayerStart; }

// Resolve local coordinates and a 720-unit angle without changing the level's start.
// Throws for a sector outside this level.
Camera cameraAtStart(const game_lab::Level& level, const game_lab::PlayerStart& start);

// Use the original player start when available. Otherwise select the interior
// sample with the greatest clearance and face the longest finite sightline.
// Throws if no polygon interior clear of walls can be found.
Camera initialCamera(const game_lab::Level& level);
