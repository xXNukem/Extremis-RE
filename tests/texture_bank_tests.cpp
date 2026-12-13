#include "resource_fixture.h"
#include "test_check.h"
#include "extremis/resources/texture_bank.h"
#include "extremis/render/first_person/materials/texture_preview.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {
using extremis_test::check;

using extremis_test::writeFixture;
constexpr auto writeFailure = "Cannot write synthetic texture fixture";

void expectFailure(const std::filesystem::path& directory, std::uint16_t bank = 1)
{
    extremis_test::expectRejection([&] { wall_textures::load(directory, bank, 2); },
                                   "Invalid texture input accepted");
}

constexpr std::size_t texturePixels = 60 * 74;
constexpr std::size_t bankPixels = 54 * texturePixels;

unsigned expectedRed(unsigned index)
{
    return ((index % 64) * 255 + 31) / 63;
}

void checkColumns(const std::filesystem::path& directory, const std::vector<std::uint8_t>& pixels)
{
    const auto bank = wall_textures::load(directory, 1, 2);
    check(bank.textures.size() == 54, "Incorrect texture count");
    for (std::size_t i = 0; i < bank.textures.size(); ++i) {
        const auto& texture = bank.textures[i];
        check(texture.width == 60 && texture.height == 74 && texture.pixels.size() == texturePixels,
              "Incorrect texture dimensions");
        for (std::size_t p = 0; p < texture.pixels.size(); ++p) {
            const auto x = p % texture.width, y = p / texture.width;
            const auto index = pixels[i * texturePixels + x * texture.height + y];
            const auto rgb = texture.pixels[p];
            check(rgb.r == expectedRed(index) && rgb.g == 255 && rgb.b == 0,
                  "Palette / column-to-row conversion or axis direction mismatch");
        }
    }
}

void checkPreview(const std::filesystem::path& directory, TexturePreview& preview)
{
    preview.load(directory, 1, 2);
    const auto* materials = preview.materials();
    check(!preview.selectedTexture() && materials && materials->textures.size() == 54 &&
          preview.windowTitle().find("original wall materials") != std::string::npos,
          "Original material mode did not load");
    preview.changeIndex(-1);
    check(preview.windowTitle().find("texture 53/") != std::string::npos,
          "Previous texture wrap failed");
    check(preview.selectedTexture() != nullptr, "Manual texture override not enabled");
    preview.changeIndex(1);
    check(preview.windowTitle().find("texture 0/") != std::string::npos,
          "Next texture wrap failed");
}

void checkBanks(const std::filesystem::path& directory, const std::vector<std::uint8_t>& pixels)
{
    writeFixture(directory / "DALLE2.DAL", pixels, writeFailure);
    check(wall_textures::load(directory, 2, 2).textures.size() == 54, "DALLE2 rejected");
    writeFixture(directory / "DALLE5.DAL", std::vector<std::uint8_t>(35 * texturePixels, 1), writeFailure);
    check(wall_textures::load(directory, 5, 2).textures.size() == 35, "DALLE5 count");
    writeFixture(directory / "SOL2.DAS", std::vector<std::uint8_t>(32768, 1), writeFailure);
    check(wall_textures::loadPlanes(directory, 2, 2).ceiling.pixels.at(0).g == 255,
          "SOL2 palette selection");
    expectFailure(directory, 99);
    const auto colors = wall_textures::loadPalette(directory / "PAL2.PAL");
    for (unsigned i = 0; i < colors.size(); ++i) {
        check(colors[i].r == expectedRed(i) && colors[i].g == 255,
              "VGA palette channel expansion");
    }
}

void textureFiles(const std::filesystem::path& directory)
{
    std::filesystem::create_directories(directory);
    std::vector<std::uint8_t> pixels(bankPixels);
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        pixels[i] = i % 256;
    }
    std::vector<std::uint8_t> palette(768);
    for (std::size_t i = 0; i < 256; ++i) {
        palette[i * 3] = i % 64;
        palette[i * 3 + 1] = 63;
    }
    const auto dalPath = directory / "DALLE1.DAL";
    const auto palPath = directory / "PAL2.PAL";
    writeFixture(dalPath, pixels, writeFailure);
    writeFixture(palPath, palette, writeFailure);

    checkColumns(directory, pixels);
    TexturePreview preview;
    checkPreview(directory, preview);
    checkBanks(directory, pixels);

    auto invalid = palette;
    invalid[0] = 64;
    writeFixture(palPath, invalid, writeFailure);
    expectFailure(directory);
    writeFixture(palPath, std::vector<std::uint8_t>(767), writeFailure);
    expectFailure(directory);
    writeFixture(palPath, palette, writeFailure);
    pixels.pop_back();
    writeFixture(dalPath, pixels, writeFailure);
    expectFailure(directory);
    pixels.resize(bankPixels + 1);
    writeFixture(dalPath, pixels, writeFailure);
    expectFailure(directory);
    std::filesystem::remove(dalPath);
    expectFailure(directory);
    preview.load(directory, 1, 2);
    check(!preview.selectedTexture() && !preview.materials(),
          "Missing texture did not enable flat-color fallback");
    std::filesystem::remove(palPath);
    expectFailure(directory);
    expectFailure(directory, 2); // DALLE2 still exists. Only the palette is absent.
}
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2) return 1;
    try {
        textureFiles(argv[1]);
        std::cout << "Texture decoding, selected bank, invalid files and N/M preview passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
