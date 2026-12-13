#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace spr_format {
struct Image {
    int width, height, anchorX, anchorY;
    std::vector<std::uint8_t> indices;

    // One byte per pixel. Each caller chooses the usable area and the anchor convention.
    bool fits(int maxWidth, int maxHeight) const
    {
        return width > 0 && height > 0 && width <= maxWidth && height <= maxHeight &&
               indices.size() == std::uint64_t(width) * std::uint64_t(height);
    }

    bool anchorWithin(int maxX, int maxY) const
    {
        return anchorX >= 0 && anchorX <= maxX && anchorY >= 0 && anchorY <= maxY;
    }
};

// Shared OBJET/ADALLE container reader, without palette or transparency policy.
std::vector<Image> decode(const std::vector<std::uint8_t>& bytes);
std::vector<Image> load(const std::filesystem::path& path);
} // namespace spr_format
