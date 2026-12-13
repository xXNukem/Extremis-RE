#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vortex/core/graphics/indexed_text.h>
namespace localization {
struct Glyph { unsigned char base; char mark; unsigned bytes; };
inline Glyph glyph(std::string_view text, std::size_t i) {
    const auto c=static_cast<unsigned char>(text[i]);
    if(c<128) return {c,0,1};
    if(i+1>=text.size()) return {'?',0,1};
    const auto d=static_cast<unsigned char>(text[i+1]);
    if(c==0xc5 && (d==0x92 || d==0x93)) return {static_cast<unsigned char>(d==0x92?'O':'o'),'l',2};
    if(c==0xe2 && i+2<text.size() && d==0x80 && static_cast<unsigned char>(text[i+2])==0x99) return {'\'',0,3};
    if(c==0xc2 && d==0xbf) return {'?', 'i',2};
    if(c==0xc2 && d==0xa1) return {'!', 'i',2};
    if(c==0xc3) {
        const auto letter=[&](char upper,char mark)->Glyph {
            return {static_cast<unsigned char>(d>=0xa0?upper-'A'+'a':upper),mark,2};
        };
        if(d==0x91 || d==0xb1) return letter('N','t');
        if(d==0x87 || d==0xa7) return letter('C','c');
        if(d==0x86 || d==0xa6) return letter('A','e');
        if(d==0x92) return letter('O','e');
        if(d==0x80 || d==0xa0 || d==0x81 || d==0xa1 || d==0x82 || d==0xa2) return letter('A',d==0x80||d==0xa0?'g':d==0x81||d==0xa1?'a':'e');
        if(d==0x88 || d==0xa8 || d==0x8a || d==0xaa || d==0x89 || d==0xa9 || d==0x8b || d==0xab) return letter('E',d==0x89||d==0xa9?'a':d==0x8b||d==0xab?'u':d==0x88||d==0xa8?'g':'e');
        if(d==0x8c || d==0xac || d==0x8e || d==0xae || d==0x8f || d==0xaf || d==0x8d || d==0xad) return letter('I',d==0x8d||d==0xad?'a':d==0x8f||d==0xaf?'u':d==0x8c||d==0xac?'g':'e');
        if(d==0x93 || d==0xb3 || d==0x94 || d==0xb4 || d==0x96 || d==0xb6) return letter('O',d==0x93||d==0xb3?'a':d==0x96||d==0xb6?'u':'e');
        if(d==0x99 || d==0xb9 || d==0x9a || d==0xba || d==0x9b || d==0xbb || d==0x9c || d==0xbc) return letter('U',d==0x9a||d==0xba?'a':d==0x9c||d==0xbc?'u':d==0x99||d==0xb9?'g':'e');
    }
    return {'?',0,2};
}
// The port's hand-drawn accents are font data. Placement, clipping and ink
// selection belong to the receiving bitmap canvas.
inline vortex::GlyphMarks accents(char mark,int width,int height) {
    static constexpr vortex::GlyphPoint acute[]{{1,-1}},grave[]{{-1,-1}},
        circumflex[]{{-1,-1},{1,-2}},umlaut[]{{-1,-1},{1,-1}},cedilla[]{{0,0},{-1,1}};
    switch (mark) {
    case 'a': return {acute,1,width/2,0};
    case 'g': return {grave,1,width/2,0};
    case 'e': case 't': return {circumflex,2,width/2,0};
    case 'u': return {umlaut,2,width/2,0};
    case 'c': return {cedilla,2,width/2,height};
    default: return {};
    }
}

struct Letter : vortex::GlyphMetrics { unsigned char base; char mark; };
inline auto letters(std::string_view text,int advance=1) {
    return vortex::GlyphRun{text,[advance](std::string_view source,std::size_t offset) {
        const auto g=glyph(source,offset);
        return Letter{{advance,g.bytes},g.base,g.mark};
    }};
}
}
