#pragma once
#include "extremis/resources/spr_format.h"
#include "extremis/ui/utf8_glyph.h"

#include <array>
#include <string_view>
#include <vector>

namespace localization {

// DOS font order shared by the cockpit, communication and boarding screens.
inline int movieGlyph(unsigned char c) {
    if(c>='0' && c<='9') return c-'0';
    if(c>='A' && c<='Z') return c-'A'+10;
    if(c>='a' && c<='z') return c-'a'+36;
    constexpr std::string_view punctuation=":-?!',.\x85\x82\x8a\x88\x93\x96\x97";
    const auto p=punctuation.find(char(c));
    return p==std::string_view::npos ? -1 : int(p)+62;
}

inline vortex::GlyphImage bitmap(const spr_format::Image& s,bool inverted=false) {
    return {s.indices.data(),s.width,s.height,0,0,0,inverted};
}

struct NativeText {
    int spacing=1,missing=4,fixedAdvance=0;
    bool carriageReturn=false,skipLF=false,anchored=false;
};

template<class Map>
auto nativeRun(const std::vector<spr_format::Image>& font,std::string_view text,Map map,NativeText rule={}) {
    return vortex::GlyphRun{text,[&font,map,rule](std::string_view source,std::size_t offset) {
        const auto c=static_cast<unsigned char>(source[offset]);
        if (rule.carriageReturn && c=='\r') return vortex::BitmapGlyph{{0,1,vortex::GlyphKind::line}};
        if (rule.skipLF && c=='\n') return vortex::BitmapGlyph{{0,1,vortex::GlyphKind::skip}};
        if (c==' ') return vortex::BitmapGlyph{{4,1,vortex::GlyphKind::gap}};
        const int id=map(c);
        if (id<0 || std::size_t(id)>=font.size()) return vortex::BitmapGlyph{{rule.missing}};
        const auto& s=font[id];
        auto image=bitmap(s);
        if (rule.anchored) {image.x=-s.anchorX;image.y=-s.anchorY;}
        return vortex::BitmapGlyph{{rule.fixedAdvance ? rule.fixedAdvance : s.width+rule.spacing},image};
    }};
}

template<class Map>
auto movieRun(const std::vector<spr_format::Image>& font,std::string_view text,Map map,
              bool controls,bool slashes=false) {
    return vortex::GlyphRun{text,[&font,map,controls,slashes](std::string_view source,std::size_t offset) {
        const auto g=glyph(source,offset);
        if (controls && (g.base=='\r' || g.base=='\n' || (slashes && g.base=='/')))
            return vortex::BitmapGlyph{{0,g.bytes,vortex::GlyphKind::line}};
        if (controls && g.base==' ') return vortex::BitmapGlyph{{4,g.bytes,vortex::GlyphKind::gap}};
        vortex::BitmapGlyph token{{4,g.bytes}};
        const int index=map(g.base);
        if (index>=0 && std::size_t(index)<font.size()) {
            const auto& s=font[index];
            token.advance=s.width+1;
            token.image=bitmap(s,g.mark=='i');
            token.marks=accents(g.mark,s.width,s.height);
        }
        // The localized ligature is two neighboring images on one reveal tick.
        if (g.mark=='l') {
            const int e=map(g.base=='O'?'E':'e');
            if (e>=0 && std::size_t(e)<font.size()) {
                if (token.image.data) {
                    token.joined=bitmap(font[e]);
                    token.joined.x=token.image.width;
                }
                token.advance+=font[e].width;
            }
        }
        return token;
    }};
}

template<class Map>
int measureIndexed(const std::vector<spr_format::Image>& font,std::string_view text,Map map) {
    return movieRun(font,text,map,false).width();
}

// Original movie timing drives the localized reveal. Accents may extend past
// the line vertically. Only the horizontal text interval clips the ink.
template<class Map>
bool drawIndexed(std::vector<std::uint8_t>& canvas,const std::vector<spr_format::Image>& font,
                 std::string_view text,unsigned sourceProgress,unsigned sourceLength,
                 int left,int top,int right,int bottom,int lineHeight,Map map,bool slashes=false,std::uint8_t overrideInk=0)
{
    if (canvas.size()!=64000 || !sourceLength) return false;
    const int first=std::clamp(left,0,320),past=std::clamp(right,first,320);
    vortex::TextCanvas<std::uint8_t> target{canvas.data()+first,past-first,200,320};
    std::array<std::uint8_t,256> tint;
    if (overrideInk) {tint.fill(overrideInk);target.translation=tint.data();}
    return target.draw(movieRun(font,text,map,true,slashes),
        {left-first,top,lineHeight,right-first,bottom,vortex::TextWrap::words},
        {sourceProgress,sourceLength}).fits;
}
}
