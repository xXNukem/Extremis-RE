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
    case '%': return {5,1,2,4,5};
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
    unsigned glyphCount=0;for(std::size_t i=0;i<text.size();) {const auto g=localization::glyph(text,i);i+=g.bytes;++glyphCount;}
    const int origin=x;
    const float factor=localization::current()!=localization::Language::English && x>=70 && x<248 && glyphCount*4>248-x
        ? float(248-x)/float(glyphCount*4) : 1.f;
    std::array<std::uint32_t,256> ink{};
    ink[1]=color;
    const auto drawRows=[&](const std::uint8_t* rows,int count,unsigned firstBit,int left,int top,bool flip) {
        // Original glyph heights are encoded in one byte. Decode only the three stored bits.
        std::array<std::uint8_t,3*256> indices;
        for(int row=0;row<count;++row)
            for(int col=0;col<3;++col) indices[3*row+col]=(rows[row] & (firstBit>>col))!=0;
        vortex::composeIndexed({indices.data(),3,count,ink.data(),nullptr,0},3,
            {0,0,3,count},pixels.data(),320,200,320,{left,top,3,count},
            vortex::IndexedSampling::Ratio,flip,flip,factor);
    };
    unsigned column=0;
    for (std::size_t i=0;i<text.size();) {
        const auto decoded=localization::glyph(text,i); i+=decoded.bytes;
        const unsigned char c=decoded.base;
        x=origin+int(column*4*factor);++column;
        if (x>=320) break;
        if (c>=32 && c<128) {
            unsigned glyph=font[2+c-32];
            if(glyph==255 && c>='a' && c<='z') glyph=font[2+c-'a'+'A'-32];
            if (glyph!=255 && 98+height*(glyph+1)<=font.size()) {
                drawRows(font.data()+98+height*glyph,height,128,x,y,decoded.mark=='i');
            } else if(glyph==255) {
                const auto rows=missingPunctuation(c);
                drawRows(rows.data(),5,4,x,y+(height==8?2:0),decoded.mark=='i');
            }
        }
        if(decoded.mark && decoded.mark!='i') localization::markPixels(pixels,x,y,3,height,color,decoded.mark);
    }
}
}
