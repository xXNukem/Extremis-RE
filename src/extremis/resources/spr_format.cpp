#include "extremis/resources/spr_format.h"

#include "resource_io.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace spr_format {
namespace {
using extremis::resources::littleEndian;
constexpr auto truncated = "Truncated SPR integer";

Image decodeImage(const std::vector<std::uint8_t>& bytes, std::size_t start,
                  std::size_t end)
{
    if (start > end || end > bytes.size() || end - start < 8)
        throw std::runtime_error("Invalid SPR record bounds");
    const auto w = littleEndian<2>(bytes, start, truncated);
    const auto h = littleEndian<2>(bytes, start + 2, truncated);
    if (w == 0 || h == 0 || std::uint64_t(w) * h != end - start - 8)
        throw std::runtime_error("Invalid SPR dimensions");
    return {int(w), int(h), int(littleEndian<2>(bytes, start + 4, truncated)),
            int(littleEndian<2>(bytes, start + 6, truncated)),
            {bytes.begin() + start + 8, bytes.begin() + end}};
}
} // namespace

std::vector<Image> decode(const std::vector<std::uint8_t>& bytes)
{
    const auto count = littleEndian<2>(bytes, 2, truncated);
    const std::size_t tableEnd = 4 + count * 4;
    if (count == 0 || tableEnd > bytes.size()) throw std::runtime_error("Invalid SPR count");
    const auto offset = [&](std::size_t i) {
        return std::uint64_t(4) + littleEndian<4>(bytes, 4 + i * 4, truncated);
    };
    auto start = offset(0);
    if (start != tableEnd) throw std::runtime_error("Invalid first SPR offset");
    std::vector<Image> images;
    images.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto end = i + 1 < count ? offset(i + 1) : bytes.size();
        if (end > bytes.size())
            throw std::runtime_error("SPR offset outside file");
        images.push_back(decodeImage(bytes, static_cast<std::size_t>(start), static_cast<std::size_t>(end)));
        start = end;
    }
    return images;
}

std::vector<Image> load(const std::filesystem::path& path)
{
    return decode(extremis::resources::readBoundedFile(path, 4, 64 * 1024 * 1024,
                                                        "Cannot read SPR or invalid size: "));
}
} // namespace spr_format
