#pragma once

#include <vortex/platform/sdl_presentation.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace startup_credits {
class CreditsFont {
public:
    CreditsFont() = default;
    CreditsFont(const CreditsFont&) = delete;
    CreditsFont& operator=(const CreditsFont&) = delete;
    ~CreditsFont() = default;

    bool load(SDL_Renderer* renderer, const std::filesystem::path& path);
    float advance(unsigned char c) const;
    float extent(std::string_view text) const;
    bool glyph(SDL_Renderer* renderer, unsigned char c, float x, float y, float scale,
               Uint8 red, Uint8 green, Uint8 blue, float alpha) const;

private:
    vortex::presentation::GlyphTextures glyphs;
};

bool drawCredit(SDL_Renderer* renderer, const CreditsFont* font, double time, std::uint32_t launchSeed);
}
