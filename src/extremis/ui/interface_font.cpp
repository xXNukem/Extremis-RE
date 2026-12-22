#include <string_view>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>
#include "extremis/ui/interface_font.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/ui/localization.h"
#include <array>
#include <vortex/core/graphics/indexed_blit.h>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace interface_font {
namespace {
std::array<std::uint8_t,5> missingPunctuation(unsigned char c)
{
    switch(c) {
    case '?': return {6,1,2,0,2};
    case '!': return {2,2,2,0,2};
    case '.': return {0,0,0,0,2};
    case ',': return {0,0,0,2,4};
    case ':': return {0,2,0,2,0};
    case '-': return {0,0,7,0,0};
    case '+': return {0,2,7,2,0};
    case '%': return {5,1,2,4,5};
    case '<': return {1,2,4,2,1};
    case '\'': return {2,2,0,0,0};
    case '/': return {1,1,2,4,4};
    default: return {};
    }
}
}
void validate(const std::vector<std::uint8_t>& font, unsigned height)
{
    const auto size=height==8?634u:height==5?278u:0u;
    if (!size || font.size()!=size || font[0]!=3 || font[1]!=height)
        throw std::runtime_error("Unsupported original interface font");
    for (unsigned i=2;i<98;++i)
        if (font[i]!=255 && 98+height*unsigned(font[i])+height>font.size())
            throw std::runtime_error("Invalid original font mapping");
}
std::vector<std::uint8_t> load(const std::filesystem::path& path, unsigned height)
{
    std::ifstream file(path,std::ios::binary);
    std::vector<std::uint8_t> font{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
    validate(font,height);
    return font;
}
void draw(std::vector<std::uint32_t>& pixels, const std::vector<std::uint8_t>& font,
          std::uint32_t color, std::string_view text, int x, int y)
{
    if (pixels.size()!=320*200 || font.size()<98) return;
    const int height=font[1];
    vortex::TextLayout box{x,y,1,320};
    box.wrap=vortex::TextWrap::clipStarts;
    if (localization::current()!=localization::Language::English && x>=70 && x<248)
        box.columnScale=localization::letters(text,4).fit(248-x);
    std::array<std::uint32_t,256> ink{};
    ink[1]=color;
    std::array<std::uint8_t,3*256> indices;
    const auto decodeRows=[&](const std::uint8_t* rows,int count,unsigned firstBit,int offset,bool flip) {
        // Original glyph heights are encoded in one byte. Decode only the three stored bits.
        for(int row=0;row<count;++row)
            for(int col=0;col<3;++col) indices[3*row+col]=(rows[row] & (firstBit>>col))!=0;
        return vortex::GlyphImage{indices.data(),3,count,0,0,offset,flip};
    };
    const vortex::GlyphRun run{text,[&](std::string_view input,std::size_t offset) {
        const auto g=localization::glyph(input,offset);
        vortex::BitmapGlyph token{{4,g.bytes}};
        const auto c=g.base;
        if (c>=32 && c<128) {
            unsigned glyph=font[2+c-32];
            if(glyph==255 && c>='a' && c<='z') glyph=font[2+c-'a'+'A'-32];
            if (glyph!=255 && 98+height*(glyph+1)<=font.size()) {
                token.image=decodeRows(font.data()+98+height*glyph,height,128,0,g.mark=='i');
            } else if(glyph==255) {
                const auto rows=missingPunctuation(c);
                token.image=decodeRows(rows.data(),5,4,height==8?2:0,g.mark=='i');
            }
        }
        token.marks=localization::accents(g.mark,3,height);
        return token;
    }};
    const vortex::TextCanvas<std::uint32_t> canvas{pixels.data(),320,200,320,ink.data(),0,nullptr,color};
    canvas.draw(run,box);
}
}
