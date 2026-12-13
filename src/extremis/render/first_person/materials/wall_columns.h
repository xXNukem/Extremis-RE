#pragma once

#include <cstdint>
#include <vector>
#include "extremis/render/first_person/materials/wall_material.h"
#include "extremis/resources/texture_bank.h"
#include "vortex/render/first_person/walls/wall_catalog.h"

namespace extremis::render_detail {

wall_textures::Rgb wallBaseColor(std::uint16_t type);
void fillBackground(std::vector<std::uint32_t>& pixels, int width, int height);

using WallMaterials=vortex::first_person::WallCatalog;
inline constexpr vortex::first_person::WallPolicy originalWalls{
    wallTextureIndex,wallTextureColumnCount,wallBaseColor};

} // namespace extremis::render_detail
