#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>
#include "extremis/resources/texture_bank.h"
#include "extremis/resources/spr_format.h"
#include "extremis/resources/vga_palette.h"

#include <array>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace wall_textures {
namespace {
constexpr int width = 60;
constexpr int height = 74;
constexpr std::size_t imageBytes = width * height;
constexpr std::size_t bankBytes = 239760;

std::vector<std::uint8_t> readExactFile(const std::filesystem::path& path,
                                      std::size_t expectedSize)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Cannot open " + path.string());
    }
    if (file.tellg() != static_cast<std::streamoff>(expectedSize)) {
        throw std::runtime_error("Unsupported size for " + path.string() +
                                 "; expected " + std::to_string(expectedSize) + " bytes");
    }
    std::vector<std::uint8_t> bytes(expectedSize);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
        throw std::runtime_error("Cannot read " + path.string());
    }
    return bytes;
}

} // namespace

std::array<Rgb, 256> loadPalette(const std::filesystem::path& path)
{
    const auto bytes = readExactFile(path, 768);
    const auto decoded = vga_palette::decode(bytes.data(), "Invalid 6-bit palette component in " + path.string());
    std::array<Rgb, 256> palette{};
    for (std::size_t i = 0; i < palette.size(); ++i) {
        const auto& rgb = decoded[i];
        palette[i] = {rgb[0], rgb[1], rgb[2]};
    }
    return palette;
}
Bank loadWallOverlays(const std::filesystem::path& dataDirectory, std::uint16_t palBank)
{
    const auto bytes = readExactFile(dataDirectory / "ADALLE.SPR", 9972);
    const auto palette = loadPalette(dataDirectory / ("PAL" + std::to_string(palBank) + ".PAL"));
    const auto images = spr_format::decode(bytes);
    if (images.size() != 20) {
        throw std::runtime_error("Unsupported ADALLE offset table");
    }
    Bank bank;
    for (std::size_t i = 0; i < 20; ++i) {
        const int w = i < 4 ? 38 : i < 12 ? 24 : i < 18 ? 15 : 37;
        const int h = i < 4 ? 31 : i < 18 ? 17 : 3;
        if (images[i].width != w || images[i].height != h) {
            throw std::runtime_error("Unsupported ADALLE image dimensions");
        }
        bank.textures.push_back(vortex::expandIndexedTexture(images[i].indices.data(),w,h,1,w,w,h,palette));
    }
    return bank;
}

PlaneBank loadPlanes(const std::filesystem::path& dataDirectory, std::uint16_t solBank,
                     std::uint16_t palBank)
{
    const auto palette = loadPalette(dataDirectory / ("PAL" + std::to_string(palBank) + ".PAL"));
    const auto bytes = readExactFile(dataDirectory / ("SOL" + std::to_string(solBank) + ".DAS"), 32768);
    PlaneBank bank{vortex::expandIndexedTexture(bytes.data(),128,128,1,256,128,128,palette),
                   vortex::expandIndexedTexture(bytes.data()+128,128,128,1,256,128,128,palette)};
    return bank;
}

Bank load(const std::filesystem::path& dataDirectory, std::uint16_t dalleBank,
          std::uint16_t palBank)
{
    const auto dalPath = dataDirectory / ("DALLE" + std::to_string(dalleBank) + ".DAL");
    const auto palPath = dataDirectory / ("PAL" + std::to_string(palBank) + ".PAL");
    const auto palette = loadPalette(palPath);
    // Original DAL addressing uses fixed 4440-byte records for every bank.
    // DALLE5 contains 35 records; the other original banks contain 54.
    const auto bytes = readExactFile(dalPath, dalleBank == 5 ? 35 * imageBytes : bankBytes);
    Bank bank;
    bank.textures.reserve(bytes.size() / imageBytes);
    for (std::size_t start = 0; start < bytes.size(); start += imageBytes) {
        // Original DAL stores complete top-to-bottom columns.
        bank.textures.push_back(vortex::expandIndexedTexture(bytes.data()+start,width,height,
            height,1,width,height,palette));
    }
    return bank;
}
} // namespace wall_textures
