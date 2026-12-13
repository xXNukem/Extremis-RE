#include <vortex/core/graphics/color.h>
#include <array>
#include <vortex/core/graphics/indexed_material.h>
#include <string_view>
#include <cstddef>
#include <filesystem>
#include "extremis/ui/original_font.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/resources/spr_format.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace original_font {
int casqueIndex(unsigned char c)
{
    if (c>='a' && c<='z') c=static_cast<unsigned char>(c-'a'+'A');
    if (c>='A' && c<='Z') return c-'A';
    if (c>='0' && c<='9') return 26+c-'0';
    constexpr std::string_view punctuation="?!'.,:-";
    const auto pos=punctuation.find(char(c));
    if (c==255) return 43;
    return pos==std::string_view::npos ? -1 : int(pos)+36;
}

bool loadCasque(vortex::presentation::GlyphTextures& glyphs,SDL_Renderer* renderer,
                const std::filesystem::path& path,Ink ink)
{
    const auto sprites=spr_format::load(path);
    if (sprites.size()!=86) return SDL_SetError("Invalid CASQUE.SPR font bank");
    std::array<std::uint32_t,256> palette;
    palette.fill(0xffffffffu);
    palette[0]=ink==Ink::solid ? 0u : 0xffffff00u;
    if (ink==Ink::shaded) palette[104]=0xffffffa5u;
    std::array<vortex::IndexedMaterial,44> images;
    for (std::size_t i=0;i<images.size();++i) {
        const auto& s=sprites[42+i];
        if (s.height!=10 || s.width<1 || s.width>32 || s.indices.size()!=std::size_t(s.width)*s.height)
            return SDL_SetError("Invalid original font glyph");
        images[i]={s.indices.data(),s.width,s.height,palette.data()};
    }
    return glyphs.load(renderer,images.data(),images.size());
}

namespace {
struct LabelGlyph : vortex::GlyphMetrics { int index; char mark; };
auto labelRun(const vortex::presentation::GlyphTextures& glyphs,std::string_view text)
{
    return vortex::GlyphRun{text,[&](std::string_view input,std::size_t offset) {
        const auto g=localization::glyph(input,offset);
        if (g.base=='\r' || g.base=='\n') return LabelGlyph{{0,g.bytes,vortex::GlyphKind::line},-1,0};
        const auto id=casqueIndex(g.base);
        if (id<0) return LabelGlyph{{9,g.bytes,vortex::GlyphKind::gap},-1,0};
        return LabelGlyph{{glyphs.width(id)+1,g.bytes},id,g.mark};
    }};
}
} // namespace

bool drawAccent(SDL_Renderer* renderer, char mark, float middle, float y, float scale)
{
    switch (mark) {
    case 'c': return SDL_RenderLine(renderer,middle,y+9*scale,middle-scale,y+11*scale);
    case 'u': return SDL_RenderLine(renderer,middle-scale,y-scale,middle+scale,y-scale);
    case 'a': return SDL_RenderLine(renderer,middle,y-2*scale,middle+scale,y-scale);
    case 'g': return SDL_RenderLine(renderer,middle-scale,y-scale,middle,y-2*scale);
    case 't': case 'e':
        return SDL_RenderLine(renderer,middle-scale,y-scale,middle,y-2*scale) &&
               SDL_RenderLine(renderer,middle,y-2*scale,middle+scale,y-scale);
    default: return true;
    }
}

Font::Font(SDL_Renderer* renderer, const std::filesystem::path& casqueSpr)
{
    if (!renderer) throw std::invalid_argument("Original font requires an SDL renderer");
    if (!loadCasque(glyphs_,renderer,casqueSpr,Ink::shaded))
        throw std::runtime_error(std::string("Font texture: ")+SDL_GetError());
}

float Font::measure(std::string_view text) const
{
    return float(labelRun(glyphs_,text).width());
}

bool Font::draw(SDL_Renderer* renderer, std::string_view text, float x, float y,
                float scale, SDL_Color tint, float opacity) const
{
    if (!renderer) return false;
    tint.a=vortex::opacity(opacity);
    return labelRun(glyphs_,text).visit(x,y,scale,11,[&](const LabelGlyph& g,float left,float top) {
        if (!glyphs_.draw(renderer,g.index,left,top,scale,tint,g.mark=='i')) return false;
        if (!g.mark || g.mark=='i') return true;
        return SDL_SetRenderDrawColor(renderer,tint.r,tint.g,tint.b,tint.a) &&
               drawAccent(renderer,g.mark,left+glyphs_.width(g.index)*scale*.5f,top,scale);
    });
}

bool Font::drawCentered(SDL_Renderer* renderer, std::string_view text, float centerX,
                        float y, float scale, SDL_Color tint, float opacity) const
{
    return draw(renderer,text,centerX-measure(text)*scale*.5f,y,scale,tint,opacity);
}
} // namespace original_font
