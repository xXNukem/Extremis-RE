#pragma once
#include <vortex/core/graphics/indexed_text.h>

#include <cstddef>
#include <string_view>

namespace localization {
constexpr unsigned char asciiUpper(unsigned char c)
{
    return c >= 'a' && c <= 'z' ? static_cast<unsigned char>(c - 'a' + 'A') : c;
}

// INVENT_T, TYPOOVER and the movie fonts share their first 69 sprites.
constexpr int basicGlyph(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    if (c >= 'a' && c <= 'z') return c - 'a' + 36;
    constexpr std::string_view punctuation = ":-?!',.";
    const auto index = punctuation.find(char(c));
    return index == punctuation.npos ? -1 : 62 + int(index);
}

// Absolute indices into CASQUE.SPR. The HUD keeps the original case.
// Only the credits and menu fold lowercase letters before lookup.
inline constexpr int firstCasqueGlyph = 42;
constexpr int casqueAlphanumeric(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') return firstCasqueGlyph + c - 'A';
    if (c >= '0' && c <= '9') return 68 + c - '0';
    return -1;
}

constexpr int casqueGlyph(unsigned char c)
{
    if (const int index = casqueAlphanumeric(c); index >= 0) return index;
    if (c == 255) return 85;
    constexpr std::string_view punctuation = "?!'.,:-";
    const auto index = punctuation.find(char(c));
    return index == punctuation.npos ? -1 : 78 + int(index);
}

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
    if (c == 0xc3) {
        // Paired upper/lower forms differ by 0x20 in the continuation byte.
        // The original mapping treats only uppercase Ò as an O with a circumflex.
        if (d == 0x92) return {'O', 'e', 2};
        const bool lower = d >= 0xa0;
        const auto letter = [lower](char upper, char mark) -> Glyph {
            const auto base = lower ? upper - 'A' + 'a' : upper;
            return {static_cast<unsigned char>(base), mark, 2};
        };
        switch (lower ? d - 0x20 : d) {
        case 0x80: return letter('A', 'g');
        case 0x81: return letter('A', 'a');
        case 0x82:
        case 0x86: return letter('A', 'e');
        case 0x87: return letter('C', 'c');
        case 0x88: return letter('E', 'g');
        case 0x89: return letter('E', 'a');
        case 0x8a: return letter('E', 'e');
        case 0x8b: return letter('E', 'u');
        case 0x8c: return letter('I', 'g');
        case 0x8d: return letter('I', 'a');
        case 0x8e: return letter('I', 'e');
        case 0x8f: return letter('I', 'u');
        case 0x91: return letter('N', 't');
        case 0x93: return letter('O', 'a');
        case 0x94: return letter('O', 'e');
        case 0x96: return letter('O', 'u');
        case 0x99: return letter('U', 'g');
        case 0x9a: return letter('U', 'a');
        case 0x9b: return letter('U', 'e');
        case 0x9c: return letter('U', 'u');
        }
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
