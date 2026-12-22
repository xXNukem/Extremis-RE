#pragma once

#include "extremis/gameplay/enemies/motion_detector.h"
#include "extremis/resources/spr_format.h"
#include "extremis/resources/texture_bank.h"

#include <vortex/core/graphics/overlay_frame.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace hud {
constexpr int width = 320, height = 200, viewHeight = 150;
inline constexpr float displayAspect = 4.f / 3;

// Visual inputs only. The runtime adapter supplies the protagonist's vitals;
// this module owns no health, oxygen, inventory, weapon or message timers.
struct State {
    int health = 1000;       // Original full-scale value.
    int oxygen = 288000;     // Original full-scale value, not seconds.
    std::optional<unsigned> weapon;
    bool firing = false;
    unsigned barrelPhase = 0;
    int ammunition = 0;      // Three decimal digits, when a weapon is supplied.
    std::optional<unsigned> slimePhase; // GOUTTE counter0..29.
    detector::Reading detector;
    int batteryCharge=-1;
    bool batteryInUse=false;
    bool oxygenBottle = false;
    bool hasBomb = false;
    unsigned cards = 0, injectors = 0; // Occupied original slots, including empty injectors.
    std::string_view message; // Already visible text; no invented typewriter clock.
    std::array<std::string_view,5> messages{};
    unsigned suitFlashes = 0; // Six temporary CASQUE layers, in DOS table order.
};

struct Resources {
    std::vector<spr_format::Image> casque;
    std::vector<spr_format::Image> slime;
    std::array<spr_format::Image, 6> weaponIcons{};
    std::array<spr_format::Image, 6> weaponViews{};
    std::array<std::array<spr_format::Image,2>,6> weaponEffects{};
    std::array<wall_textures::Rgb, 256> palette{};
};
Resources load(const std::filesystem::path& directory, unsigned paletteBank = 1);

struct Presentation { float x, y, width, height; };
// VGA 320x200 displayed on a 4:3 screen (original pixels are not square).
Presentation presentation(int outputWidth, int outputHeight);

class Renderer {
public:
    explicit Renderer(Resources resources);
    // Composes onto a complete 320x200 software framebuffer. Localized messages may allocate.
    // Returns false, without writes, for an invalid framebuffer size.
    bool draw(std::vector<std::uint32_t>& pixels, const State& state) const;
    void drawLevel(std::vector<std::uint32_t>& pixels, unsigned zone,
                   const std::vector<std::uint8_t>& font) const;
    // One untouched background pixel per scanline, directly from CASQUE[1].
    // Never sample the composed HUD: its edges can contain radar/other overlays.
    std::uint32_t panelBackgroundEdge(int row, bool right) const;
    const vortex::OverlayBorder& border() const { return border_; }
private:
    void image(std::vector<std::uint32_t>& pixels, const spr_format::Image& sprite,
               int x, int y, bool transparent = false) const;
    void slime(std::vector<std::uint32_t>& pixels, unsigned phase) const;
    void corners(std::vector<std::uint32_t>& pixels) const;
    void bar(std::vector<std::uint32_t>& pixels, int value, int maximum, int y) const;
    void weaponView(std::vector<std::uint32_t>& pixels, const State& state) const;
    void weapon(std::vector<std::uint32_t>& pixels, const State& state) const;
    int message(std::vector<std::uint32_t>& pixels, std::string_view text, int y = 16) const;
    void radar(std::vector<std::uint32_t>& pixels, const detector::Reading& reading) const;
    void equipment(std::vector<std::uint32_t>& pixels, const State& state) const;
    Resources resources_;
    vortex::OverlayBorder border_;
    std::array<std::uint32_t, 256> colors_{};
    std::vector<std::uint32_t> panel_;
};
} // namespace hud
