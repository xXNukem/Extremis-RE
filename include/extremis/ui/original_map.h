#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>
#include "extremis/gameplay/player/camera.h"
#include "extremis/resources/spr_format.h"
#include "extremis/resources/texture_bank.h"
#include <array>
#include <optional>

namespace original_map {
constexpr unsigned levelCount=30;
struct Resources {
    std::vector<spr_format::Image> maps, compass;
    std::vector<std::uint8_t> font;
    std::array<wall_textures::Rgb,256> palette{};
};
Resources load(const std::filesystem::path& directory);
// Return the exact 4-character zone code from the original DOS map table.
std::string_view zoneCode(unsigned zone);
struct Placement { int x, y, markerX, markerY; unsigned direction; };
std::optional<Placement> placement(int width, int height, const Camera& camera);
struct State { unsigned zone=0; Camera camera; bool markerVisible=false; };
class Renderer {
public:
    explicit Renderer(Resources resources);
    // Consumes the freshly composed, frozen game frame; never changes game palettes.
    bool draw(std::vector<std::uint32_t>& pixels, const State& state,bool preserveWorld=false,
              bool simplifiedNames=false) const;
    std::uint32_t backdropColor(unsigned sum) const { return colors_[std::min(254u,255u-sum/6)]; }
    const std::vector<std::uint32_t>& backdropPalette() const { return backdrop_; }
    const std::vector<std::uint8_t>& interfaceFont() const { return resources_.font; }
private:
    std::vector<std::uint32_t> backdrop_;
    Resources resources_;
    std::array<std::uint32_t,256> colors_{};
    void image(std::vector<std::uint32_t>& pixels, const spr_format::Image& image, int x, int y) const;
};
}
