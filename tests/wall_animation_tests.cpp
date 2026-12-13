#include "resource_fixture.h"
#include "test_check.h"
#include "extremis/render/first_person/materials/wall_animation.h"
#include "extremis/render/first_person/materials/texture_preview.h"
#include "extremis/resources/texture_bank.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string_view>
#include <vector>

namespace {
using extremis_test::check;

bool equal(const wall_textures::Bank& a, const wall_textures::Bank& b)
{
    if (a.textures.size() != b.textures.size()) return false;
    for (std::size_t i = 0; i < a.textures.size(); ++i) {
        const auto& x = a.textures[i];
        const auto& y = b.textures[i];
        if (x.width != y.width || x.height != y.height || x.pixels.size() != y.pixels.size())
            return false;
        for (std::size_t p = 0; p < x.pixels.size(); ++p) {
            if (x.pixels[p].r != y.pixels[p].r || x.pixels[p].g != y.pixels[p].g ||
                x.pixels[p].b != y.pixels[p].b) return false;
        }
    }
    return true;
}

using extremis_test::writeFixture;
constexpr std::size_t overlayBytes = 9972;

void fixtures(const std::filesystem::path& directory)
{
    std::filesystem::create_directories(directory);
    writeFixture(directory / "DALLE1.DAL", std::vector<std::uint8_t>(239760, 1));
    std::vector<std::uint8_t> palette(768);
    for (unsigned i = 0; i < 256; ++i) palette[3 * i] = i % 64;
    writeFixture(directory / "PAL1.PAL", palette);
    struct Group { unsigned count; std::uint8_t width, height; };
    constexpr Group groups[] = {{4,38,31}, {8,24,17}, {6,15,17}, {2,37,3}};
    auto bytes = extremis_test::spriteDirectory(20);
    unsigned image = 0;
    for (const auto& group : groups) {
        const unsigned pixels = group.width * group.height;
        for (unsigned frame = 0; frame < group.count; ++frame, ++image) {
            extremis_test::recordSpriteOffset(bytes, image);
            bytes.insert(bytes.end(), {group.width, 0, group.height, 0, 0, 0, 0, 0});
            for (unsigned p = 0; p < pixels; ++p) bytes.push_back((p + 13 * image) % 64);
        }
    }
    check(image == 20 && bytes.size() == overlayBytes, "Invalid synthetic SPR");
    writeFixture(directory / "ADALLE.SPR", bytes);
}

void sequences()
{
    for (unsigned i = 0; i < 54; ++i)
        check(wall_animation::isAnimated(i) == (i == 11 || i == 12 || i == 13),
              "Static material identified as animated");
    for (unsigned t = 0; t < 65536; ++t) {
        const auto frame = wall_animation::overlays(t);
        check(frame[0].image == 4 + t % 8 && frame[1].image == 12 + t % 6 &&
              frame[2].image == (t / 32) % 4, "Wrong ADALLE order/duration");
    }
    const auto first = wall_animation::overlays(1);
    const auto reversed = wall_animation::overlays(33);
    check(first[3].image == 19 && first[4].image == 18 &&
          reversed[9].image == 19 && reversed[3].image == 18, "Indicator reversal failed");
    check(wall_animation::overlays(21)[9].image == 19 &&
          wall_animation::overlays(30)[3].image == 18 &&
          wall_animation::overlays(31)[9].image == 19, "Indicator flash sequence failed");
    for (unsigned t = 0; t < 384; ++t) {
        const auto a = wall_animation::overlays(t), b = wall_animation::overlays(t + 384);
        for (unsigned i = 0; i < a.size(); ++i)
            check(a[i].image == b[i].image, "Combined cycle does not repeat");
    }
}

void timing()
{
    wall_animation::Clock batch, partitioned;
    check(batch.tick() == 0 && !batch.advance(0.099), "Wrong initial frame/duration");
    check(batch.advance(0.001) && batch.tick() == 1, "Tick boundary failed");
    for (int i = 0; i < 60; ++i) partitioned.advance(1.0 / 60);
    batch.advance(0.9);
    check(batch.tick() == 10 && batch.tick() == partitioned.tick(), "FPS-dependent animation");
    batch.advance(-1);
    batch.advance(std::numeric_limits<double>::quiet_NaN());
    check(batch.tick() == 10, "Invalid time advances clock");
    batch.advance(6553.6);
    check(batch.tick() == 10, "Original 16-bit clock wrap failed");
    batch.advance(100);
    check(batch.tick() == 1010, "Large delta lost animation steps");
}

void composition(const std::filesystem::path& directory)
{
    auto bank = wall_textures::load(directory, 1, 1);
    const auto base = bank;
    const auto images = wall_textures::loadWallOverlays(directory, 1);
    for (unsigned tick : {0u, 1u, 31u, 32u, 63u, 127u, 384u, 65535u}) {
        auto expected = base;
        for (const auto& overlay : wall_animation::overlays(tick)) {
            const auto& source = images.textures.at(overlay.image);
            auto& target = expected.textures.at(overlay.material);
            check(overlay.x >= 0 && overlay.y >= 0 && source.width > 0 && source.height > 0 &&
                  overlay.x <= target.width - source.width && overlay.y <= target.height - source.height,
                  "Wall overlay exceeds the reference material");
            for (int y = 0; y < source.height; ++y) {
                for (int x = 0; x < source.width; ++x) {
                    const auto dst = extremis_test::pixelOffset(target.width, overlay.x + x, overlay.y + y);
                    const auto src = extremis_test::pixelOffset(source.width, x, y);
                    target.pixels.at(dst) = source.pixels.at(src);
                }
            }
        }
        wall_animation::compose(bank, images, tick);
        check(equal(bank, expected), "Overlay orientation/bounds/static pixels changed");
    }
    TexturePreview uninterrupted, switching;
    uninterrupted.load(directory, 1, 1);
    switching.load(directory, 1, 1);
    uninterrupted.update(3.3);
    // Neither updater takes a view mode: the same clock advances while in 2D.
    for (int i = 0; i < 33; ++i) switching.update(0.1);
    check(uninterrupted.materials() && switching.materials() &&
          equal(*uninterrupted.materials(), *switching.materials()),
          "View-independent global clock/partitioned update differs");
    std::filesystem::remove(directory / "ADALLE.SPR");
    switching.load(directory, 1, 1);
    switching.update(10);
    check(switching.materials() && equal(*switching.materials(), base), "Missing overlays broke static fallback");
}

void invalidResources(const std::filesystem::path& directory)
{
    fixtures(directory);
    const auto path = directory / "ADALLE.SPR";
    std::ifstream file(path, std::ios::binary);
    const std::vector<std::uint8_t> valid((std::istreambuf_iterator<char>(file)), {});
    check(!file.bad() && valid.size() == overlayBytes, "Cannot read synthetic SPR");
    file.close();
    for (unsigned kind = 0; kind < 5; ++kind) {
        auto bytes = valid;
        if (kind == 0) bytes[2] = 19;             // Unsupported count.
        if (kind == 1) bytes[4] = 0xff;           // Wrong first offset.
        if (kind == 2) bytes[84] = 0;             // Invalid width.
        if (kind == 3) bytes[11] = 0xff;          // Offset beyond EOF.
        if (kind == 4) bytes.pop_back();         // Truncated image.
        writeFixture(path, bytes);
        extremis_test::expectRejection([&] { wall_textures::loadWallOverlays(directory, 1); },
                                       "Invalid ADALLE accepted");
    }
}

// Optional, read-only integration check with external resources. Never create
// fixtures or remove files in this branch.
void originalResources(const std::filesystem::path& directory)
{
    TexturePreview preview;
    preview.load(directory, 1, 1);
    check(preview.materials() != nullptr, "Original DALLE failed to load");
    const auto initial = *preview.materials();
    preview.update(0.1);
    check(preview.materials() && !equal(initial, *preview.materials()), "Original animation did not advance");
    preview.update(38.3);
    check(preview.materials() && equal(initial, *preview.materials()), "Original resource cycle did not repeat");
}
} // namespace

int main(int argc, char* argv[])
{
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--original-data") {
            originalResources(argv[2]);
            std::cout << "Original resources: global animation and cycle passed (read-only).\n";
            return 0;
        }
        if (argc != 2) return 1;
        sequences();
        timing();
        fixtures(argv[1]);
        composition(argv[1]);
        invalidResources(argv[1]);
        std::cout << "ADALLE sequences, global timing, composition and static fallback passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
