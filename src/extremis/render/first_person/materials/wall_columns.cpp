#include "wall_columns.h"

namespace extremis::render_detail {
wall_textures::Rgb wallBaseColor(std::uint16_t type)
{
    wall_textures::Rgb color{170, 170, 170};
    switch (type & 0xf000) {
    case 0x2000: color = {255, 220, 60}; break;
    case 0x3000: color = {255, 100, 190}; break;
    }
    return color;
}

void fillBackground(std::vector<std::uint32_t>& pixels, int width, int height)
{
    vortex::first_person::fillBackground(pixels, width, height,
        vortex::packOpaqueRgb(20, 23, 32), vortex::packOpaqueRgb(45, 39, 34));
}

} // namespace extremis::render_detail
