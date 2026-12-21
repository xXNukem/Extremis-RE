#include "extremis/ui/original_interactions.h"
#include "extremis/ui/campaign_names.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"

#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_material.h>
#include <vortex/core/graphics/indexed_text.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

namespace interaction {

// Original descriptors contain both a movement vector and an independent
// destination for the final still. The end of the animation can differ.
const Renderer::ContentPosition* Renderer::contentPosition(bool weapon, unsigned kind)
{
    static constexpr ContentPosition supplies[]{ // EXE 0x1835e
        {137, 53, 39, 5, 174, 54, 196, 82},
        {108, 55, 41, 10, 146, 61, 197, 85},
        {152, 49, 41, 6, 188, 54, 199, 86},
        {146, 69, 37, 9, 181, 75, 195, 86},
        {146, 69, 37, 9, 181, 75, 195, 86},
        {146, 69, 37, 9, 181, 75, 195, 86},
        {141, 44, 36, 8, 174, 47, 195, 87},
    };
    static constexpr ContentPosition weapons[]{ // EXE 0x7fe2
        {120, 57, 45, 6, 160, 54, 202, 72},
        {107, 61, 34, 6, 139, 61, 199, 76},
        {115, 56, 40, 7, 146, 54, 202, 78},
        {108, 42, 38, 9, 139, 47, 193, 75},
        {106, 50, 34, 9, 139, 54, 189, 77},
        {109, 58, 40, 4, 146, 54, 200, 76},
    };
    if (weapon) return kind < std::size(weapons) ? &weapons[kind] : nullptr;
    return kind < std::size(supplies) ? &supplies[kind] : nullptr;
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
        smallText(pixels,digits,154,81);
        smallText(pixels, simplified() ? campaign_names::level(s.elevatorZone) : "ZONE "+s.zoneName, 140, 112);
    } else {
        const unsigned kind=s.contents>>12;
        if (const auto* pos = contentPosition(weapon, kind))
            image(pixels, bank[5 + kind], pos->startX, pos->startY, true, 25, 125, 100, 219);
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
    } else if (s.phase == Phase::CardWithdraw) {
        y += 8 * (travelFrame(s.frame) + 1);
    }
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
    unsigned frame = 0;
    unsigned percent = 100;
    if (s.consumable) {
        frame = s.frame; // 0x1485d..0x148b6 selects the original palette immediately.
    } else if (s.phase == Phase::MovieIn) {
        percent = std::min(100u, 4 * s.frame);
    } else if (s.phase == Phase::MovieOut) {
        frame = pickupClip.length - 1;
        percent -= std::min(100u, 2 * s.frame);
    } else {
        frame = pickupClip.sample(std::max(0.0, s.movieSeconds)).frame;
    }
    const auto& film = s.consumable ? resources_.movie(*s.consumable) : resources_.pickupMovie;
    vortex::IndexedMaterial{film.frames[frame].data(),320,200,film.palette.data()}.writeChannels(
        pixels.data(),320,vortex::ChannelTransfer::brightness(percent));
}

void Renderer::panelTransition(std::vector<std::uint32_t>& pixels, const State& s) const
{
    // Composite the opening or closing frame from a stable, non-transition phase.
    const auto background = pixels;
    State stable = s;
    stable.phase = Phase::Ready;
    const bool opening = s.phase == Phase::Opening;
    if (opening && (s.screen == Screen::Reader || s.screen == Screen::Elevator)) {
        stable.notice.clear();
        stable.phase = Phase::CardInsert;
        stable.frame = 0;
    } else if (opening && s.screen == Screen::Code) {
        stable.phase = Phase::HandIn;
        stable.frame = 0;
    }
    draw(pixels, stable);

    const int progress = 4 * int(std::min(s.frame, 24u));
    const int percent = opening ? 4 + progress : 100 - progress;
    const bool pocket = s.screen == Screen::Cards || s.screen == Screen::Inventory;
    const auto box = pocket ? vortex::IndexedRect{64, 6, 192, 188} : vortex::IndexedRect{58, 21, 204, 108};
    vortex::FrameTween{percent, 100}.reveal(background.data(), 320, pixels.data(), 320, 320, 200,
                                             160, pocket ? 100 : 75, box);
}

void Renderer::panelDoor(std::vector<std::uint32_t>& pixels, const State& s) const
{
    const auto& door = s.screen == Screen::Plan ? resources_.planDoor :
                       s.screen == Screen::Weapon ? resources_.weaponDoor : resources_.supplyDoor;
    if (s.phase == Phase::PanelZoom) {
        const int percent = 100 - 2 * int(std::min(s.frame, 25u));
        const auto r = vortex::FrameTween{percent, 100}.rectangle({160, 75, 0, 0}, {-36, -45, 392, 256});
        scaled(pixels, door[0], r.x, r.y, r.width, r.height);
        return;
    }

    // Push the previous keypad down only when the opening came through it.
    const int movement = 4 * travelFrame(s.frame);
    if (s.codeAccepted) {
        State keyboard = s;
        keyboard.screen = Screen::Code;
        keyboard.phase = Phase::Ready;
        keyboard.notice.clear();
        auto previous = pixels;
        code(previous, keyboard, false);
        const int down = std::min(100, movement);
        vortex::blitNearest(previous.data(), 320, 200, 320, pixels.data() + (25 + down) * 320 + 62,
                            320, 196, 100 - down, 62, 25, 1, 1);
    }
    scaled(pixels, door[0], -36, -231 + movement, 392, 256);
}

bool Renderer::animateContent(std::vector<std::uint32_t>& pixels, const State& s) const
{
    const bool weapon = s.screen == Screen::Weapon;
    const unsigned kind = s.contents >> 12;
    const auto* pos = contentPosition(weapon, kind);
    if (!pos) return false;

    const auto& bank = weapon ? resources_.weaponOpening : resources_.supplyOpening;
    image(pixels, bank[0], 62, 25, false);
    const auto show = [&](int x, int y) {
        image(pixels, bank[5 + kind], x, y, true, 25, 125, 62, 258);
    };
    if (s.phase == Phase::ContentExpand) {
        const int percent = 4 + 2 * int(std::min(s.frame, 48u));
        const auto box = vortex::FrameTween{percent, 100}.expand(98, 50, {-4, -4, 204, 108});
        vortex::fillRect(pixels.data() + 25 * 320 + 62, 196, 100, 320, box, colors_[0]);
        show(pos->startX, pos->startY);
        return true;
    }

    vortex::fillRect(pixels.data(), 320, 200, 320, {62, 25, 196, 100}, colors_[0]);
    const int endX = pos->startX + pos->moveX;
    const int endY = pos->startY + pos->moveY;
    if (s.phase == Phase::ContentMove) {
        const vortex::FrameTween path{1 + int(std::min(s.frame, 9u)), 10};
        show(path.between(pos->startX, endX), path.between(pos->startY, endY));
    } else {
        // Reveal the final question from the object towards the panel edges.
        show(endX, endY);
        const auto background = pixels;
        supply(pixels, s, weapon);
        const int percent = 2 * int(std::min(s.frame, 49u));
        vortex::FrameTween{percent, 100}.reveal(background.data(), 320, pixels.data(), 320, 320, 200,
                                                 pos->revealX, pos->revealY, {58, 21, 204, 108});
    }
    return true;
}

bool Renderer::sequence(std::vector<std::uint32_t>& pixels, const State& s) const
{
    if (isMovie(s.phase)) {
        movie(pixels, s);
        return true;
    }
    switch (s.phase) {
    case Phase::Opening:
    case Phase::Closing:
        panelTransition(pixels, s);
        return true;
    case Phase::PanelSlide:
    case Phase::PanelZoom:
        panelDoor(pixels, s);
        return true;
    case Phase::Shutters:
        shutters(pixels, s);
        return true;
    case Phase::ContentExpand:
    case Phase::ContentMove:
    case Phase::ContentReveal:
        return animateContent(pixels, s);
    default:
        return false; // The selected screen draws its own hand, keypad and card states.
    }
}
} // namespace interaction
