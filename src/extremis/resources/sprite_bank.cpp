#include "extremis/resources/sprite_bank.h"

#include "extremis/resources/spr_format.h"
#include "resource_io.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace sprites {
namespace {
std::vector<std::uint8_t> read(const std::filesystem::path& path)
{
    return extremis::resources::readBoundedFile(path, 0, 64 * 1024 * 1024,
                                                "Cannot read monster resource: ",
                                                "Truncated monster resource");
}
Bank colorImages(const std::vector<spr_format::Image>& indexed,
                 const std::array<wall_textures::Rgb, 256>& palette)
{
    Bank bank;
    bank.appendIndexed(indexed,[](const auto& s,auto) {
        return vortex::sprites::IndexedImageSource{{s.indices.data(),s.indices.size(),s.width,s.height},
                                                  s.anchorX,s.anchorY};
    },&palette);
    return bank;
}
} // namespace

Bank decode(const std::vector<std::uint8_t>& bytes,
            const std::array<wall_textures::Rgb, 256>& palette)
{
    return colorImages(spr_format::decode(bytes), palette);
}

Bank load(const std::filesystem::path& file, const std::array<wall_textures::Rgb,256>& palette)
{
    return colorImages(spr_format::load(file),palette);
}
Bank load(const std::filesystem::path& directory, std::uint16_t objetBank,
          std::uint16_t palBank)
{
    return colorImages(spr_format::load(directory / ("OBJET" + std::to_string(objetBank) + ".SPR")),
        wall_textures::loadPalette(directory / ("PAL" + std::to_string(palBank) + ".PAL")));
}
MonsterBank loadMonsterBank(const std::filesystem::path& directory,unsigned id,unsigned palette) {
    const auto name="MONS"+std::to_string(id);
    MonsterBank result;
    result.images=decode(read(directory/(name+".SPR")),
        wall_textures::loadPalette(directory/("PAL"+std::to_string(palette)+".PAL")));
    const auto raw=read(directory/(name+".SPT"));
    constexpr auto maskBytes = MonsterBank::Mask{}.size();
    if (result.images.images.empty() || !result.images.images.front().texture.height ||
        raw.size() != result.images.images.size() * maskBytes)
        throw std::runtime_error("Invalid monster bank: " + name);
    result.masks.resize(result.images.images.size());
    for (std::size_t i=0;i<result.masks.size();++i)
        std::copy_n(raw.data() + maskBytes * i, maskBytes, result.masks[i].begin());
    return result;
}
} // namespace sprites
