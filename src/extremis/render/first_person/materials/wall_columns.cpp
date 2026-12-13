#include "wall_columns.h"

#include <cstdint>
#include <vector>

namespace extremis::render_detail {
wall_textures::Rgb wallBaseColor(std::uint16_t type)
{
    switch (type & 0xf000) {
    case 0x2000: return {255, 220, 60};
    case 0x3000: return {255, 100, 190};
    default: return {170, 170, 170};
    }
}

void fillBackground(std::vector<std::uint32_t>& pixels, int width, int height)
{
    vortex::first_person::fillBackground(pixels, width, height,
        ceilingColor, floorColor);
}

} // namespace extremis::render_detail
