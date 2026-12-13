#pragma once

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>
#include <filesystem>
#include <string_view>

// Authentic In Extremis message glyphs from the player's own DATA/CASQUE.SPR.
// No original game assets are embedded or redistributed with the source port.
// Reusable by introductory credits and future SDL menu screens.
namespace original_font {
enum class Ink { shaded, solid };
bool loadCasque(vortex::presentation::GlyphTextures& glyphs,SDL_Renderer* renderer,
                const std::filesystem::path& path,Ink ink);
int casqueIndex(unsigned char c);

// Draws the decoded accent above or below a glyph using the current ink color.
bool drawAccent(SDL_Renderer* renderer, char mark, float middle, float y, float scale);
class Font {
public:
    explicit Font(SDL_Renderer* renderer, const std::filesystem::path& casqueSpr);
    ~Font() = default;
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    // Width in original font pixels. Height is always 10 pixels per line.
    float measure(std::string_view text) const;
    bool draw(SDL_Renderer* renderer, std::string_view text, float x, float y,
              float scale, SDL_Color tint, float opacity = 1.f) const;
    bool drawCentered(SDL_Renderer* renderer, std::string_view text, float centerX,
                      float y, float scale, SDL_Color tint, float opacity = 1.f) const;

private:
    vortex::presentation::GlyphTextures glyphs_;
};
}
