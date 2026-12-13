#include "extremis/ui/enhanced_map.h"
#include "extremis/resources/game_lab.h"
#include "extremis/resources/map_geometry.h"
#include "extremis/ui/interface_font.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/ui/original_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace enhanced_map {
namespace {
constexpr int W=320,H=200,left=19,top=31,right=300,bottom=171;
constexpr std::uint32_t background=0x07130bff,scanline=0x09180dff,grid=0x10321bff;
constexpr std::uint32_t border=0x326e40ff,outline=0x295a37ff,halo=0x245d38ff;
constexpr std::uint32_t wallInk=0x74e796ff,portalInk=0x398a52ff,playerInk=0xd2ffcbff;
constexpr std::uint32_t textInk=0x9dfaabff,markerBackground=0x091b0dff;

using Display=vortex::PixelCanvas<std::uint32_t>;
constexpr vortex::IndexedRect mapBox{left,top,right-left,bottom-top};
constexpr vortex::SymbolStroke<std::uint32_t> playerSymbol[]{
    {{10,0},{-3,5},halo},{{10,0},{-3,-5},halo},
    {{11,0},{-3,5},playerInk},{{11,0},{-3,-5},playerInk},
    {{-3,5},{-3,-5},playerInk},{{0,0},{-7,0},playerInk},{{0,0},{0,0},playerInk}
};
auto geometry(const game_lab::Level& level)
{
    return game_lab::mapGeometry(level,game_lab::MapLayers::sectorOrder,
        [](auto type){return (type&0xf000)==0x1000 ? 1u : 2u;});
}

std::vector<Badge> badges(const game_lab::Level& level,const vortex::MapProjection<>& projection,
                          vortex::PixelPoint player)
{
    return projection.labels<LandmarkKind>(landmarks(level),{2,5,2,8,304,true},
        {{player.x,player.y,13,13}},[](LandmarkKind kind,unsigned count) {
            const int characters=2+(count>1?int(std::to_string(count).size()):0);
            return vortex::PixelPoint{(characters*4+5)/2,kind==LandmarkKind::Elevator?7:6};
        });
}

std::optional<LandmarkKind> kindFor(std::uint16_t type)
{
    switch(type&0xff00u) {
    case 0x3000: return LandmarkKind::Elevator;
    case 0x3100: return LandmarkKind::WeaponLocker;
    case 0x3200: return LandmarkKind::SupplyLocker;
    case 0x3300: case 0x3500: return LandmarkKind::Reader;
    case 0x3400: return LandmarkKind::Security;
    case 0x3600: return LandmarkKind::Terminal;
    default: return {};
    }
}
std::string_view glyph(LandmarkKind kind)
{
    const auto language=localization::current();
    switch(kind) {
    case LandmarkKind::Elevator: return localization::byId("map.marker_elevator",language);
    case LandmarkKind::WeaponLocker: return localization::byId("map.marker_weapons",language);
    case LandmarkKind::SupplyLocker: return localization::byId("map.marker_supplies",language);
    case LandmarkKind::Terminal: return localization::byId("map.marker_terminal",language);
    case LandmarkKind::Reader: return localization::byId("map.marker_reader",language);
    case LandmarkKind::Security: return localization::byId("map.marker_security",language);
    }
    return {};
}
std::string_view landmarkName(LandmarkKind kind)
{
    const auto language=localization::current();
    switch(kind) {
    case LandmarkKind::Elevator: return localization::byId("map.name_elevator",language);
    case LandmarkKind::WeaponLocker: return localization::byId("map.name_weapons",language);
    case LandmarkKind::SupplyLocker: return localization::byId("map.name_supplies",language);
    case LandmarkKind::Terminal: return localization::byId("map.name_terminal",language);
    case LandmarkKind::Reader: return localization::byId("map.name_reader",language);
    case LandmarkKind::Security: return localization::byId("map.name_security",language);
    }
    return {};
}
std::uint32_t markerInk(LandmarkKind kind)
{
    switch(kind) {
    case LandmarkKind::Elevator: return 0xe7ffc0ff;
    case LandmarkKind::WeaponLocker: return 0xb9f9a0ff;
    case LandmarkKind::SupplyLocker: return 0x9debb4ff;
    case LandmarkKind::Terminal: return 0xb2ffa3ff;
    case LandmarkKind::Reader: return 0x9eeabaff;
    case LandmarkKind::Security: return 0xcbff9bff;
    }
    return textInk;
}
void drawMarker(const Display& display,const std::vector<std::uint8_t>& font,const Badge& badge)
{
    const auto ink=markerInk(badge.kind);
    badge.draw(display,ink,markerBackground,halo,3);
    if(badge.kind==LandmarkKind::Elevator) for(int y:{badge.y-badge.radiusY+2,badge.y+badge.radiusY-2})
        display.line(badge.x-badge.radiusX+2,y,badge.x+badge.radiusX-2,y,halo);
    auto caption=std::string(glyph(badge.kind));
    if(badge.count>1) caption+=std::to_string(badge.count);
    interface_font::draw(display.pixels,font,ink,caption,badge.x-int(caption.size()*4)/2,badge.y-4);
}
}

std::vector<Landmark> landmarks(const game_lab::Level& level)
{
    std::vector<Landmark> result;
    for(std::size_t sectorIndex=0;sectorIndex<level.sectors.size();++sectorIndex) {
        const auto& sector=level.sectors[sectorIndex];
        for(std::size_t wallIndex=0;wallIndex<sector.walls.size();++wallIndex) {
            const auto& wall=sector.walls[wallIndex];
            const auto kind=kindFor(wall.type);
            if(!kind || wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size()) continue;
            const auto a=game_lab::worldVertex(sector,wall.vertexA),b=game_lab::worldVertex(sector,wall.vertexB);
            const double dx=b.x-a.x,dy=b.y-a.y,length=std::hypot(dx,dy);
            if(length<1) continue;
            // Exactly the player-facing normal used by items::World::reachable.
            result.push_back({*kind,sectorIndex,wallIndex,(a.x+b.x)*.5+dy/length*35,
                              (a.y+b.y)*.5-dx/length*35});
        }
    }
    return result;
}

std::vector<Badge> layoutBadges(const game_lab::Level& level,const Camera& camera)
{
    const vortex::Point player{camera.x,camera.y};
    const auto p=geometry(level).fit(mapBox,11.,vortex::MapFit::pixelCenters,player);
    if(!p) return {};
    return badges(level,*p,p->at(player));
}

bool Renderer::draw(std::vector<std::uint32_t>& pixels,const game_lab::Level& level,
                    const original_map::State& state,const std::vector<std::uint8_t>& originalFont) const
{
    if(pixels.size()!=std::size_t(W)*H || state.zone!=level.zoneIndex ||
       !std::isfinite(state.camera.x) || !std::isfinite(state.camera.y) ||
       !std::isfinite(state.camera.angle) || originalFont.size()<98 || originalFont[1]!=8 ||
       original_map::zoneCode(state.zone).empty()) return false;
    const auto map=geometry(level);
    const vortex::Point player{state.camera.x,state.camera.y};
    const auto p=map.fit(mapBox,11.,vortex::MapFit::pixelCenters,player);
    if(!p) return false;
    const Display screen{{0,0,W,H},pixels};
    const auto display=screen.window(mapBox);
    for(int y=0;y<H;++y) screen.fill(0,y,W,1,y%4==0?scanline:background);
    screen.border({12,24,296,154},border);
    screen.border({17,29,286,145},outline);
    for(int y=top+7;y<bottom;y+=16)
        for(int x=left+7;x<right;x+=16) display.dot(x,y,grid);
    static const std::array<std::vector<vortex::MapStroke<std::uint32_t>>,3> pens{{
        {{outline}},{{portalInk,3}},{{halo,0,{1,0}},{halo,0,{0,1}},{wallInk}}
    }};
    map.draw(*p,display,pens);
    const auto centre=p->at(player);
    for(const auto& badge:badges(level,*p,centre)) drawMarker(display,originalFont,badge);
    vortex::drawMapSymbol(display,centre,state.camera.angle,playerSymbol);
    interface_font::draw(pixels,originalFont,textInk,
        std::string(localization::byId("map.enhanced_zone",localization::current()))+" "+
        std::string(original_map::zoneCode(state.zone)),18,12);
    // Two rows of three fully translated labels. Draw each row from x=18
    // to avoid the original interface font's right-panel text compression.
    // Recolor only the two-letter prefixes, which also appear on the map.
    constexpr std::array<LandmarkKind,6> legend{{LandmarkKind::Elevator,LandmarkKind::WeaponLocker,
        LandmarkKind::SupplyLocker,LandmarkKind::Terminal,LandmarkKind::Reader,LandmarkKind::Security}};
    for(int row=0;row<2;++row) {
        std::string text;
        for(int col=0;col<3;++col) {
            const auto kind=legend[std::size_t(row)*3+col];
            const std::string label=std::string(glyph(kind))+" "+std::string(landmarkName(kind));
            const auto length=localization::letters(label).count();
            if(length>24) return false; // Each of the three 96px columns must fit.
            text+=label;
            if(col<2) text.append(24-length,' ');
        }
        interface_font::draw(pixels,originalFont,textInk,text,18,182+row*9);
    }
    for(std::size_t i=0;i<legend.size();++i)
        interface_font::draw(pixels,originalFont,markerInk(legend[i]),glyph(legend[i]),
                             18+int(i%3)*96,182+int(i/3)*9);
    interface_font::draw(pixels,originalFont,border,
        localization::byId("map.enhanced_hint",localization::current()),18,3);
    return true;
}
} // namespace enhanced_map
