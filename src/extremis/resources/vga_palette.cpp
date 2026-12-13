#include <vortex/core/graphics/indexed_palette.h>
#include <string_view>
#include <cstdint>
#include "extremis/resources/vga_palette.h"

#include <stdexcept>
#include <string>

namespace vga_palette {
Palette decode(const std::uint8_t* bytes, std::string_view invalidComponent)
{
    try {
        return vortex::palette::decode(bytes,768,vortex::ChannelEncoding::nearestSixBits);
    } catch (const std::invalid_argument&) {
        throw std::runtime_error(std::string(invalidComponent));
    }
}
}
