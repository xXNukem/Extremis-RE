#pragma once

#include "extremis/render/first_person/materials/wall_material.h"
#include "extremis/resources/texture_bank.h"

#include <vortex/core/graphics/color.h>
#include <vortex/render/first_person/walls/wall_catalog.h>

#include <cstdint>
#include <vector>

namespace extremis::render_detail {

inline constexpr auto ceilingColor = vortex::packOpaqueRgb(20, 23, 32);
inline constexpr auto floorColor = vortex::packOpaqueRgb(45, 39, 34);

wall_textures::Rgb wallBaseColor(std::uint16_t type);
void fillBackground(std::vector<std::uint32_t>& pixels, int width, int height);

using WallMaterials=vortex::first_person::WallCatalog;
inline constexpr vortex::first_person::WallPolicy originalWalls{
    wallTextureIndex,wallTextureColumnCount,wallBaseColor};

} // namespace extremis::render_detail
