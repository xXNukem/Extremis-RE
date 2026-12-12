#include "extremis/ui/enhanced_map.h"
#include "extremis/resources/game_lab.h"
#include "extremis/resources/sector_coordinates.h"
#include "extremis/ui/interface_font.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/ui/original_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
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

struct Point { int x,y; };
struct Bounds {
    double minX=std::numeric_limits<double>::infinity(), minY=std::numeric_limits<double>::infinity();
    double maxX=-std::numeric_limits<double>::infinity(), maxY=-std::numeric_limits<double>::infinity();
    bool valid() const { return minX<=maxX && minY<=maxY; }
    void add(double x,double y) {
        minX=std::min(minX,x); minY=std::min(minY,y);
        maxX=std::max(maxX,x); maxY=std::max(maxY,y);
    }
};

void dot(std::vector<std::uint32_t>& pixels,int x,int y,std::uint32_t color)
{
    if(x>=left && x<right && y>=top && y<bottom) pixels[std::size_t(y)*W+x]=color;
}
void line(std::vector<std::uint32_t>& pixels,Point a,Point b,std::uint32_t color,bool dashed=false)
{
    const int dx=std::abs(b.x-a.x),dy=std::abs(b.y-a.y);
    const int sx=a.x<b.x?1:-1,sy=a.y<b.y?1:-1;
    int error=dx-dy,step=0;
    for(;;) {
        if(!dashed || (step/3)%2==0) dot(pixels,a.x,a.y,color);
        if(a.x==b.x && a.y==b.y) break;
        const int e=2*error;
        if(e>-dy) { error-=dy; a.x+=sx; }
        if(e<dx) { error+=dx; a.y+=sy; }
        ++step;
    }
}
void frame(std::vector<std::uint32_t>& pixels,int x0,int y0,int x1,int y1,std::uint32_t c)
{
    for(int x=x0;x<=x1;++x) { pixels[std::size_t(y0)*W+x]=c; pixels[std::size_t(y1)*W+x]=c; }
    for(int y=y0;y<=y1;++y) { pixels[std::size_t(y)*W+x0]=c; pixels[std::size_t(y)*W+x1]=c; }
}
struct Projection {
    Bounds bounds;
    double scale=1,centerX=0,centerY=0;
    Point at(double x,double y) const {
        return {int(std::lround((left+right-1)*.5+(x-centerX)*scale)),
                int(std::lround((top+bottom-1)*.5-(y-centerY)*scale))};
    }
};

bool prepare(const game_lab::Level& level,const Camera& camera,Projection& p)
{
    // Include all sectors, even ones never visited; no fog or progression gate.
    std::size_t segments=0;
    for(const auto& sector:level.sectors) {
        auto add=[&](unsigned index) {
            if(index>=sector.vertices.size()) return;
            const auto v=game_lab::worldVertex(sector,std::uint16_t(index));
            p.bounds.add(v.x,v.y);
        };
        for(const auto& w:sector.walls) {
            if(w.vertexA>=sector.vertices.size() || w.vertexB>=sector.vertices.size()) continue;
            add(w.vertexA);add(w.vertexB);++segments;
        }
        for(const auto& poly:sector.polygons) {
            if(poly.vertices.size()<2) continue;
            for(const auto vertex:poly.vertices) add(vertex);
            ++segments;
        }
    }
    if(!segments || !p.bounds.valid()) return false;
    p.bounds.add(camera.x,camera.y);
    const double extentX=std::max(1.,p.bounds.maxX-p.bounds.minX);
    const double extentY=std::max(1.,p.bounds.maxY-p.bounds.minY);
    p.scale=std::min(double(right-left-22)/extentX,double(bottom-top-22)/extentY);
    p.centerX=(p.bounds.minX+p.bounds.maxX)*.5;
    p.centerY=(p.bounds.minY+p.bounds.maxY)*.5;
    return std::isfinite(p.scale) && p.scale>0;
}
void arrow(std::vector<std::uint32_t>& pixels,Point center,double angle)
{
    const double dx=std::cos(angle),dy=-std::sin(angle);
    const auto offset=[&](double forward,double side) {
        return Point{center.x+int(std::lround(forward*dx-side*dy)),
                     center.y+int(std::lround(forward*dy+side*dx))};
    };
    const auto tip=offset(10,0),tail=offset(-7,0),a=offset(-3,5),b=offset(-3,-5);
    line(pixels,tip,a,halo);line(pixels,tip,b,halo);
    line(pixels,offset(11,0),a,playerInk);line(pixels,offset(11,0),b,playerInk);
    line(pixels,a,b,playerInk);line(pixels,center,tail,playerInk);
    dot(pixels,center.x,center.y,playerInk);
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
std::size_t glyphCount(std::string_view text)
{
    std::size_t count=0;
    for(std::size_t i=0;i<text.size();) {i+=localization::glyph(text,i).bytes;++count;}
    return count;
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
void drawMarker(std::vector<std::uint32_t>& pixels,const std::vector<std::uint8_t>& font,
                const Badge& badge)
{
    const Point pos{badge.x,badge.y},anchor{badge.anchorX,badge.anchorY};
    const auto ink=markerInk(badge.kind);
    if(pos.x!=anchor.x || pos.y!=anchor.y) {
        line(pixels,anchor,pos,halo,true);
        dot(pixels,anchor.x,anchor.y,ink);
    }
    // Opaque badges keep the original font readable, even above wall lines.
    for(int y=pos.y-badge.radiusY+1;y<pos.y+badge.radiusY;++y)
        for(int x=pos.x-badge.radiusX+1;x<pos.x+badge.radiusX;++x) dot(pixels,x,y,markerBackground);
    for(int x=pos.x-badge.radiusX;x<=pos.x+badge.radiusX;++x) {
        dot(pixels,x,pos.y-badge.radiusY,ink);dot(pixels,x,pos.y+badge.radiusY,ink);
    }
    for(int y=pos.y-badge.radiusY;y<=pos.y+badge.radiusY;++y) {
        dot(pixels,pos.x-badge.radiusX,y,ink);dot(pixels,pos.x+badge.radiusX,y,ink);
    }
    if(badge.kind==LandmarkKind::Elevator) for(int x=pos.x-badge.radiusX+2;x<=pos.x+badge.radiusX-2;++x) {
        dot(pixels,x,pos.y-badge.radiusY+2,halo);dot(pixels,x,pos.y+badge.radiusY-2,halo);
    }
    auto caption=std::string(glyph(badge.kind));
    if(badge.count>1) caption+=std::to_string(badge.count);
    interface_font::draw(pixels,font,ink,caption,pos.x-int(caption.size()*4)/2,pos.y-4);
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
    Projection p;
    if(!prepare(level,camera,p)) return {};
    std::vector<Badge> badges;
    for(const auto& landmark:landmarks(level)) {
        const auto point=p.at(landmark.x,landmark.y);
        const int ax=std::clamp(point.x,left+2,right-3),ay=std::clamp(point.y,top+2,bottom-3);
        auto existing=std::find_if(badges.begin(),badges.end(),[&](const Badge& b) {
            return b.kind==landmark.kind && std::abs(b.anchorX-ax)<=5 && std::abs(b.anchorY-ay)<=5;
        });
        if(existing!=badges.end()) {
            existing->anchorX=int(std::lround((double(existing->anchorX)*existing->count+ax)/(existing->count+1)));
            existing->anchorY=int(std::lround((double(existing->anchorY)*existing->count+ay)/(existing->count+1)));
            ++existing->count;
        } else badges.push_back({landmark.kind,ax,ay,0,0,0,0,1});
    }
    struct Occupied { int x,y,rx,ry; };
    std::vector<Occupied> occupied;
    const auto player=p.at(camera.x,camera.y);
    occupied.push_back({player.x,player.y,13,13}); // Keep player arrow unobstructed.
    for(std::size_t i=0;i<badges.size();++i) {
        auto& badge=badges[i];
        const int characters=2+(badge.count>1?int(std::to_string(badge.count).size()):0);
        badge.radiusX=(characters*4+5)/2;
        badge.radiusY=badge.kind==LandmarkKind::Elevator?7:6;
        bool placed=false;
        // Deterministic near-first square spiral. The original interaction
        // location remains visible as a dot, with a thin leader to the badge.
        for(int radius=0;radius<=304 && !placed;radius+=8)
            for(int dy=-radius;dy<=radius && !placed;dy+=8)
                for(int dx=-radius;dx<=radius && !placed;dx+=8) {
                    if(std::max(std::abs(dx),std::abs(dy))!=radius) continue;
                    const int x=badge.anchorX+dx,y=badge.anchorY+dy;
                    if(x-badge.radiusX<=left || x+badge.radiusX>=right-1 ||
                       y-badge.radiusY<=top || y+badge.radiusY>=bottom-1) continue;
                    const auto overlap=[&](const Occupied& o) {
                        return std::abs(x-o.x)<=badge.radiusX+o.rx+2 &&
                               std::abs(y-o.y)<=badge.radiusY+o.ry+2;
                    };
                    if(std::any_of(occupied.begin(),occupied.end(),overlap)) continue;
                    badge.x=x;badge.y=y;occupied.push_back({x,y,badge.radiusX,badge.radiusY});
                    placed=true;
                }
        // A physically overfull display cannot contain additional independent
        // badges. Count them in the closest already-positioned badge of the
        // same kind rather than draw unreadable overlapping labels.
        if(!placed) {
            auto other=std::find_if(badges.begin(),badges.begin()+i,[&](const Badge& b) {
                return b.kind==badge.kind && b.x>0 && b.y>0;
            });
            if(other!=badges.begin()+i) other->count+=badge.count;
        }
    }
    badges.erase(std::remove_if(badges.begin(),badges.end(),[](const Badge& b) { return b.x==0; }),badges.end());
    return badges;
}

bool Renderer::draw(std::vector<std::uint32_t>& pixels,const game_lab::Level& level,
                    const original_map::State& state,const std::vector<std::uint8_t>& originalFont) const
{
    if(pixels.size()!=std::size_t(W)*H || state.zone!=level.zoneIndex ||
       !std::isfinite(state.camera.x) || !std::isfinite(state.camera.y) ||
       !std::isfinite(state.camera.angle) || originalFont.size()<98 || originalFont[1]!=8 ||
       original_map::zoneCode(state.zone).empty()) return false;
    Projection p;
    if(!prepare(level,state.camera,p)) return false;
    for(int y=0;y<H;++y) {
        const auto color=y%4==0?scanline:background;
        std::fill_n(pixels.begin()+std::size_t(y)*W,W,color);
    }
    frame(pixels,12,24,307,177,border);
    frame(pixels,17,29,302,173,outline);
    for(int y=top+7;y<bottom;y+=16)
        for(int x=left+7;x<right;x+=16) dot(pixels,x,y,grid);

    for(const auto& sector:level.sectors) {
        for(const auto& poly:sector.polygons) {
            if(poly.vertices.size()<2) continue;
            for(std::size_t i=0;i<poly.vertices.size();++i) {
                const auto a=poly.vertices[i],b=poly.vertices[(i+1)%poly.vertices.size()];
                if(a>=sector.vertices.size() || b>=sector.vertices.size()) continue;
                const auto va=game_lab::worldVertex(sector,a),vb=game_lab::worldVertex(sector,b);
                line(pixels,p.at(va.x,va.y),p.at(vb.x,vb.y),outline);
            }
        }
        for(const auto& wall:sector.walls) {
            if(wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size()) continue;
            const auto va=game_lab::worldVertex(sector,wall.vertexA),vb=game_lab::worldVertex(sector,wall.vertexB);
            const auto a=p.at(va.x,va.y),b=p.at(vb.x,vb.y);
            const bool portal=(wall.type&0xf000)==0x1000;
            if(portal) line(pixels,a,b,portalInk,true);
            else {
                line(pixels,{a.x+1,a.y},{b.x+1,b.y},halo);
                line(pixels,{a.x,a.y+1},{b.x,b.y+1},halo);
                line(pixels,a,b,wallInk);
            }
        }
    }
    for(const auto& badge:layoutBadges(level,state.camera)) drawMarker(pixels,originalFont,badge);
    // The player is always on top, remains visible, and points along world heading.
    arrow(pixels,p.at(state.camera.x,state.camera.y),state.camera.angle);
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
            const auto length=glyphCount(label);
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
