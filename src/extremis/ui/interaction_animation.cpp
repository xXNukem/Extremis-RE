#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_text.h>
#include <string_view>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "extremis/ui/original_interactions.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include <algorithm>

namespace interaction {
namespace {
// EXE supply descriptor 0x1835e and weapon descriptor 0x7fe2.
constexpr int supplyPosition[7][8]={{137,53,39,5,174,54,196,82},{108,55,41,10,146,61,197,85},
    {152,49,41,6,188,54,199,86},{146,69,37,9,181,75,195,86},
    {146,69,37,9,181,75,195,86},{146,69,37,9,181,75,195,86},{141,44,36,8,174,47,195,87}};
constexpr int weaponPosition[6][8]={{120,57,45,6,160,54,202,72},{107,61,34,6,139,61,199,76},
    {115,56,40,7,146,54,202,78},{108,42,38,9,139,47,193,75},
    {106,50,34,9,139,54,189,77},{109,58,40,4,146,54,200,76}};

}
void Renderer::scaled(std::vector<std::uint32_t>& pixels,const spr_format::Image& sprite,
                      int x,int y,int width,int height) const
{
    vortex::IndexedMaterial material{sprite.indices.data(),sprite.width,sprite.height,colors_.data(),nullptr,-1};
    vortex::composeIndexed(material,sprite.width,{0,0,sprite.width,sprite.height},
                           pixels.data(),320,150,320,{x,y,width,height});
}
void Renderer::shutters(std::vector<std::uint32_t>& pixels,const State& s) const
{
    const bool plan=s.screen==Screen::Plan, weapon=s.screen==Screen::Weapon;
    const auto& bank=plan?resources_.plan:weapon?resources_.weaponOpening:resources_.supplyOpening;
    image(pixels,bank[0],62,25,false);
    if(plan) {
        smallText(pixels,"TRANSFER",142,51);
        const auto value=std::min(s.transfer,100u);
        char digits[4]{};
        vortex::visitDigits(value,3,[&](unsigned i,unsigned digit){digits[i]=char('0'+digit);});
        smallText(pixels,digits,154,81); smallText(pixels,"ZONE "+s.zoneName,140,112);
    } else {
        const unsigned kind=s.contents>>12;
        if(kind<(weapon?6u:7u)) {
            const auto& pos=weapon?weaponPosition[kind]:supplyPosition[kind];
            image(pixels,bank[5+kind],pos[0],pos[1],true,25,125,100,219);
        }
    }
    const int offset=s.phase==Phase::Shutters?4*int(std::min(s.frame,22u)):88;
    image(pixels,bank[1],100-offset,30,true,25,125,100,219);
    image(pixels,bank[2],145+offset,30,true,25,125,100,219);
    image(pixels,bank[3],83,30,true,25,125,100,219);
    image(pixels,bank[4],192,30,true,25,125,100,219);
}
void Renderer::reader(std::vector<std::uint32_t>& pixels,const State& s) const
{
    const auto& bank=s.codeReader?resources_.codes:resources_.reader;
    image(pixels,bank[0],62,25,false);
    int x=85,y=52;
    if(s.phase==Phase::Opening) y=152;
    if(s.phase==Phase::CardInsert) {
        const int percent=5*int(std::min(s.frame,20u));
        x=vortex::FrameTween{percent,100}.between(62,85); y=152-percent;
    } else if(s.phase==Phase::CardWithdraw) y+=8*int(s.frame+1);
    image(pixels,bank[1],x,y,true,65,125,62,258);
    if(!s.codeReader) {
        if(((s.frame>>4)&3)==3) image(pixels,bank[2],164,58);
        if(((s.frame>>2)&3)==3) image(pixels,bank[3],198,58);
        if(((s.frame>>2)&12)==12) image(pixels,bank[4],198,74);
    }
    const auto translated=localization::translate(s.notice);
    const auto text=(s.phase==Phase::CardCheck || s.phase==Phase::CardResult)?
        localization::letters(translated).bytePrefix(s.frame/2):std::string_view(translated);
    smallText(pixels,text,76,37);
}
void Renderer::movie(std::vector<std::uint32_t>& pixels,const State& s) const
{
    const unsigned frame=s.phase==Phase::MovieIn?0:s.phase==Phase::MovieOut?4:
        pickupClip.sample(std::max(0.0,s.movieSeconds)).frame;
    const unsigned percent=s.phase==Phase::MovieIn?std::min(100u,4*s.frame):
        s.phase==Phase::MovieOut?100-std::min(100u,2*s.frame):100;
    const auto& film=resources_.pickupMovie;
    vortex::IndexedMaterial{film.frames[frame].data(),320,200,film.palette.data()}.writeChannels(
        pixels.data(),320,vortex::ChannelTransfer::brightness(percent));
}
bool Renderer::sequence(std::vector<std::uint32_t>& pixels,const State& s) const
{
    if(isPickupMovie(s.phase)) { movie(pixels,s); return true; }
    if(s.phase==Phase::Ready || s.phase==Phase::HandIn || s.phase==Phase::CodeResult || s.phase==Phase::HandOut ||
       s.phase==Phase::CardInsert || s.phase==Phase::CardCheck ||
       s.phase==Phase::CardResult || s.phase==Phase::CardWithdraw) return false;
    if(s.phase==Phase::Opening || s.phase==Phase::Closing) {
        const auto background=pixels;
        State stable=s; stable.phase=Phase::Ready;
        if(s.phase==Phase::Opening && (stable.screen==Screen::Reader || stable.screen==Screen::Elevator)) {
            stable.notice.clear(); stable.phase=Phase::CardInsert; stable.frame=0;
        }
        if(s.phase==Phase::Opening && stable.screen==Screen::Code) { stable.phase=Phase::HandIn; stable.frame=0; }
        draw(pixels,stable);
        const int percent=s.phase==Phase::Opening?4+4*int(std::min(s.frame,24u)):
            100-4*int(std::min(s.frame,24u));
        const bool pocket=s.screen==Screen::Cards || s.screen==Screen::Inventory;
        const vortex::IndexedRect box=pocket?vortex::IndexedRect{64,6,192,188}:vortex::IndexedRect{58,21,204,108};
        vortex::FrameTween{percent,100}.reveal(background.data(),320,pixels.data(),320,320,200,
                                               160,pocket?100:75,box);
        return true;
    }
    const bool weapon=s.screen==Screen::Weapon;
    if(s.phase==Phase::PanelSlide || s.phase==Phase::PanelZoom) {
        const auto& door=s.screen==Screen::Plan?resources_.planDoor:weapon?resources_.weaponDoor:resources_.supplyDoor;
        if(s.phase==Phase::PanelSlide) {
            // Push the previous keypad down only when the opening came through it.
            if(s.codeAccepted) {
                State keyboard=s; keyboard.screen=Screen::Code; keyboard.phase=Phase::Ready; keyboard.notice.clear();
                auto previous=pixels; code(previous,keyboard,false);
                const int down=std::min(100,4*int(s.frame));
                vortex::blitNearest(previous.data(),320,200,320,pixels.data()+(25+down)*320+62,
                                    320,196,100-down,62,25,1,1);
            }
            scaled(pixels,door[0],-36,-231+4*int(s.frame),392,256);
        } else {
            const int percent=100-2*int(std::min(s.frame,25u));
            const auto r=vortex::FrameTween{percent,100}.rectangle({160,75,0,0},{-36,-45,392,256});
            scaled(pixels,door[0],r.x,r.y,r.width,r.height);
        }
        return true;
    }
    if(s.phase==Phase::Shutters) { shutters(pixels,s); return true; }
    const auto& bank=weapon?resources_.weaponOpening:resources_.supplyOpening;
    const unsigned kind=s.contents>>12;
    if(kind>=(weapon?6u:7u)) return false;
    const auto& pos=weapon?weaponPosition[kind]:supplyPosition[kind];
    image(pixels,bank[0],62,25,false);
    if(s.phase==Phase::ContentExpand) {
        const int percent=4+2*int(std::min(s.frame,48u));
        const auto box=vortex::FrameTween{percent,100}.expand(98,50,{-4,-4,204,108});
        vortex::fillRect(pixels.data()+25*320+62,196,100,320,box,colors_[0]);
        image(pixels,bank[5+kind],pos[0],pos[1],true,25,125,62,258);
    } else if(s.phase==Phase::ContentMove) {
        vortex::fillRect(pixels.data(),320,200,320,{62,25,196,100},colors_[0]);
        const vortex::FrameTween path{1+int(std::min(s.frame,9u)),10};
        image(pixels,bank[5+kind],path.between(pos[0],pos[0]+pos[2]),
              path.between(pos[1],pos[1]+pos[3]),true,25,125,62,258);
    } else if(s.phase==Phase::ContentReveal) {
        // Reveal the final question/display from the object towards the panel edges.
        vortex::fillRect(pixels.data(),320,200,320,{62,25,196,100},colors_[0]);
        image(pixels,bank[5+kind],pos[0]+pos[2],pos[1]+pos[3],true,25,125,62,258);
        const auto background=pixels;
        supply(pixels,s,weapon);
        const int percent=2*int(std::min(s.frame,49u));
        vortex::FrameTween{percent,100}.reveal(background.data(),320,pixels.data(),320,320,200,
                                               pos[6],pos[7],{58,21,204,108});
    }
    return true;
}
}
