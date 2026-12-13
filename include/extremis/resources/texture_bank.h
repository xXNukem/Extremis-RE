#pragma once

#include "vortex/render/first_person/planes/plane_material.h"
#include "vortex/core/graphics/texture_bank.h"

#include <cstdint>
#include <array>
#include <filesystem>

namespace wall_textures {

using Rgb = vortex::Rgb;
using Texture = vortex::Texture;
using PlaneBank = vortex::PlaneBank;

std::array<Rgb, 256> loadPalette(const std::filesystem::path& path);

using Bank = vortex::TextureBank;

inline constexpr double solRepeatPeriod = 400.0;

// SOL<n>: 128 rows, each containing 128 floor indices followed by 128 ceiling indices.
PlaneBank loadPlanes(const std::filesystem::path& dataDirectory, std::uint16_t solBank,
                     std::uint16_t palBank);

// Reads DALLE<n>.DAL and PAL<n>.PAL without SDL, PNGs or a GAME.LAB dependency.
// DALLE5 has 35 images, the other banks have 54. An unexpected size is an error.
Bank load(const std::filesystem::path& dataDirectory, std::uint16_t dalleBank,
          std::uint16_t palBank);

// The 20 validated ADALLE.SPR overlays, in file order, using the same palette.
Bank loadWallOverlays(const std::filesystem::path& dataDirectory, std::uint16_t palBank);

} // namespace wall_textures
