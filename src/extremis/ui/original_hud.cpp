#include "extremis/ui/original_hud.h"
#include "extremis/ui/campaign_names.h"
#include "extremis/ui/interface_font.h"

#include "extremis/ui/frame_composition.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/gameplay/player/weapon_definitions.h"

#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/indexed_material.h>
#include <vortex/core/graphics/indexed_overlay.h>
#include <vortex/core/graphics/indexed_palette.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
// The wide border and the native corner blits must mask exactly the same rows.
constexpr std::array<int, 10> cornerWidths{60, 48, 40, 32, 24, 20, 16, 12, 8, 4};
} // namespace

int extremis::helmetMargin(int y)
{
    if (y < 0 || y >= hud::viewHeight) return 0;
    const auto row = std::size_t(std::min(y, hud::viewHeight - 1 - y));
    return row < cornerWidths.size() ? cornerWidths[row] : 0;
}

namespace hud {
namespace {
vortex::IndexedMaterial material(const spr_format::Image& image,
                                 const std::array<std::uint32_t,256>& colors,bool transparent=false)
{
    return {image.indices.data(),image.width,image.height,colors.data(),nullptr,transparent?0:-1};
}

void requireSize(const spr_format::Image& image, int w, int h)
{
    if (image.width != w || image.height != h ||
        image.indices.size() != std::size_t(w) * h)
        throw std::runtime_error("Unsupported original HUD sprite dimensions");
}

void validate(const Resources& resources)
{
    if (!resources.slime.empty()) {
        if (resources.slime.size()!=16) throw std::runtime_error("Expected16 GOUTTE images");
        for (const auto& image:resources.slime) {
            if (image.width<=0 || image.width>320 || image.height<=0 || image.height>150)
                throw std::runtime_error("Invalid GOUTTE dimensions");
            requireSize(image,image.width,image.height);
        }
    }
    if (resources.casque.size() != 86) throw std::runtime_error("Expected 86 CASQUE sprites");
    constexpr std::array<std::array<int, 2>, 26> sizes{{
        {1,150},{320,50},{60,10},{60,10},{46,29},{46,29},{46,29},
        {46,29},{46,29},{46,29},{46,29},{46,29},{46,29},
        {5,5},{3,3},{1,1},{43,10},{43,10},{43,10},{31,41},
        {9,19},{9,19},{11,21},{11,21},{11,15},{13,9}}};
    for (std::size_t i = 0; i < sizes.size(); ++i)
        requireSize(resources.casque[i], sizes[i][0], sizes[i][1]);
    for (std::size_t i = 26; i < 36; ++i) requireSize(resources.casque[i],3,6);
    requireSize(resources.casque[36],18,38);
    requireSize(resources.casque[37],7,10);
    requireSize(resources.casque[38],5,17);
    requireSize(resources.casque[39],15,19);
    for (std::size_t i = 36; i < resources.casque.size(); ++i) {
        const auto& sprite = resources.casque[i];
        if (sprite.width <= 0 || sprite.width > 32 || sprite.height <= 0 || sprite.height > 41)
            throw std::runtime_error("Invalid HUD icon/glyph dimensions");
        requireSize(sprite,sprite.width,sprite.height);
        if (i >= localization::firstCasqueGlyph && sprite.height != 10) throw std::runtime_error("Invalid HUD font height");
    }
    for (const auto& icon : resources.weaponIcons) requireSize(icon,57,30);
    constexpr int viewSizes[6][2]{{25,28},{33,37},{26,34},{27,50},{46,33},{25,47}};
    constexpr int effects[6][4]{{14,11,21,21},{13,12,21,21},{13,13,27,27},
        {14,21,21,21},{28,18,37,37},{15,25,25,24}};
    for (std::size_t i = 0; i < resources.weaponViews.size(); ++i) {
        requireSize(resources.weaponViews[i],viewSizes[i][0],viewSizes[i][1]);
        requireSize(resources.weaponEffects[i][0],effects[i][0],effects[i][1]);
        requireSize(resources.weaponEffects[i][1],effects[i][2],effects[i][3]);
    }
}
} // namespace

Resources load(const std::filesystem::path& directory, unsigned paletteBank)
{
    Resources result;
    result.casque = spr_format::load(directory / "CASQUE.SPR");
    result.slime = spr_format::load(directory / "GOUTTE.SPR");
    result.palette = wall_textures::loadPalette(directory / ("PAL" + std::to_string(paletteBank) + ".PAL"));
    for (unsigned i = 0; i < result.weaponIcons.size(); ++i) {
        auto images = spr_format::load(directory / ("ARME" + std::to_string(i) + ".SPR"));
        if (images.size()!=4) throw std::runtime_error("Expected four original ARME sprites");
        result.weaponIcons[i] = std::move(images.front());
        result.weaponViews[i] = std::move(images[1]);
        result.weaponEffects[i][0]=std::move(images[2]);
        result.weaponEffects[i][1]=std::move(images[3]);
    }
    validate(result);
    return result;
}

Presentation presentation(int outputWidth, int outputHeight)
{
    const auto fit=vortex::centeredFrame(outputWidth,outputHeight,4,3);
    return {fit.x,fit.y,fit.width,fit.height};
}

Renderer::Renderer(Resources resources) : resources_(std::move(resources))
{
    validate(resources_);
    colors_=vortex::palette::pack(resources_.palette);
    // Restore the undamaged suit and full bars from the same opaque panel each frame.
    panel_.resize(width * (height - viewHeight));
    const vortex::IndexedOverlay panel(panel_.data(), width, height - viewHeight, width);
    panel.draw(material(resources_.casque[1], colors_), 0, 0);
    panel.draw(material(resources_.casque[17], colors_), 68, 162 - viewHeight);
    panel.draw(material(resources_.casque[16], colors_), 68, 178 - viewHeight);
    panel.draw(material(resources_.casque[19], colors_), 125, 155 - viewHeight);
    border_=vortex::OverlayBorder::sample(viewHeight,height,extremis::helmetMargin,
        [this](int row,bool right){return panelBackgroundEdge(row,right);});
}

std::uint32_t Renderer::panelBackgroundEdge(int row, bool right) const
{
    // Original EXTENDED v1: prolong the real outer edge, not the instruments.
    // CASQUE[1] reserves palette index 216 for the radar and weapon graphics.
    // Outside the original HUD those displays must remain empty, using the
    // same background as Renderer::weapon(), never a weapon/radar pixel.
    const auto& panel=resources_.casque[1];
    const int x=right ? panel.width-1 : 0;
    const int y=std::clamp(row,0,panel.height-1);
    const auto index=panel.indices[std::size_t(y)*panel.width+x];
    return colors_[index==216 ? 0 : index];
}

void Renderer::image(std::vector<std::uint32_t>& pixels, const spr_format::Image& sprite,
                     int x, int y, bool transparent) const
{
    vortex::IndexedOverlay(pixels.data(),width,height,width).draw(material(sprite,colors_,transparent),x,y);
}

void Renderer::slime(std::vector<std::uint32_t>& pixels, unsigned phase) const
{
    if (resources_.slime.empty()) return;
    // EXE file 0x13bb4 holds 43 splats. 0x13b94 reads word offsets with stride 4.
    // Each alternating eight-frame group starts at bank offset 8 or 0.
    constexpr vortex::OverlayCue splats[]{
        {7,77,0,8},{13,106,1,0},{22,16,2,8},{23,64,3,0},{42,38,4,8},
        {40,74,5,0},{38,120,6,8},{51,97,7,0},{57,6,0,8},{62,50,1,0},
        {72,118,2,8},{75,17,3,0},{88,63,4,8},{90,100,5,0},{94,25,6,8},
        {109,1,7,0},{110,52,0,8},{116,90,1,0},{119,25,2,8},{133,57,3,0},
        {139,117,4,8},{139,8,5,0},{157,40,6,8},{158,86,7,0},{174,12,0,8},
        {181,59,1,0},{188,107,2,8},{191,27,3,0},{204,1,4,8},{212,64,5,0},
        {221,124,6,8},{222,40,7,0},{225,8,0,8},{229,86,1,0},{250,26,2,8},
        {251,72,3,0},{265,41,4,8},{266,117,5,0},{282,9,6,8},{283,63,7,0},
        {287,100,0,8},{306,23,1,0},{312,66,2,8},
    };
    constexpr std::array<vortex::OverlayOffset,8> drift{{{0},{0},{0},{1},{2},{2},{2},{2}}};
    vortex::IndexedOverlay(pixels.data(),width,viewHeight,width).animate(phase,2,drift,splats,
        [&](unsigned i){return material(resources_.slime[i],colors_,true);});
}

void Renderer::corners(std::vector<std::uint32_t>& pixels) const
{
    // 0x13cb8..0x13d87: copy row prefixes, mirror to right, bottom table reversed.
    const vortex::IndexedOverlay overlay(pixels.data(),width,viewHeight,width);
    overlay.mirrorRows(material(resources_.casque[2], colors_), 0, cornerWidths);
    const int lower = viewHeight - int(cornerWidths.size());
    overlay.mirrorRows(material(resources_.casque[3], colors_), lower, cornerWidths, true);
}

void Renderer::bar(std::vector<std::uint32_t>& pixels, int value, int maximum, int y) const
{
    // 0x13fac..0x14014 / 0x140e8: overwrite the LEFT with the empty graphic.
    vortex::IndexedOverlay(pixels.data(),width,height,width).prefix(
        material(resources_.casque[18],colors_),68,y,maximum-std::clamp(value,0,maximum),maximum);
}

void Renderer::weaponView(std::vector<std::uint32_t>& pixels, const State& state) const
{
    if (!state.weapon || *state.weapon>=resources_.weaponViews.size() || state.health<=0 || state.oxygen<=0) return;
    const unsigned id=*state.weapon;
    const auto& d=player::weaponDefinitions[id];
    if (!state.firing) image(pixels,resources_.weaponViews[id],d.gunX,d.gunY,true);
    else {
        // EXE firing composition, including reversed order for weapon 2.
        const unsigned phase=(state.barrelPhase&3)==3?1:(state.barrelPhase&3);
        const auto offset=d.muzzle[d.alternating?phase:0];
        if (!d.alternating) image(pixels,resources_.weaponViews[id],d.gunX,d.gunY+5,true);
        image(pixels,resources_.weaponEffects[id][0],d.gunX+offset[0],d.gunY+5+offset[1],true);
        if (d.alternating) image(pixels,resources_.weaponViews[id],d.gunX,d.gunY+5,true);
    }
    // DOS draws ARME[3] only in the firing branch, centered at (160,58).
    // Stable port reticle follows the current optical axis (160,75).
    const auto& reticle=resources_.weaponEffects[id][1];
    image(pixels,reticle,width/2-reticle.width/2,viewHeight/2-reticle.height/2,true);
}
void Renderer::weapon(std::vector<std::uint32_t>& pixels, const State& state) const
{
    // Clear the unconnected display explicitly; this is an empty preview slot.
    vortex::fillRect(pixels.data(),width,height,width,{263,170,57,height-170},colors_[0]);
    if (!state.weapon || *state.weapon >= resources_.weaponIcons.size()) return;
    const unsigned id = *state.weapon;
    image(pixels,resources_.weaponIcons[id],263,170);
    constexpr std::array<std::array<int,2>,6> positions{{
        {265,188},{265,191},{271,191},{287,193},{268,191},{269,192}}};
    vortex::visitDigits(std::clamp(state.ammunition,0,999),3,[&](unsigned column,unsigned digit) {
        image(pixels,resources_.casque[26+digit],positions[id][0]+int(column)*4,positions[id][1]);
    },vortex::DigitOrder::rightFirst);
}

int Renderer::message(std::vector<std::uint32_t>& pixels, std::string_view text, int y) const
{
    const auto localized=localization::translate(text);
    const vortex::GlyphRun run{localized,[&](std::string_view input,std::size_t offset) {
        const auto g=localization::glyph(input,offset);
        if (g.base=='\n') return vortex::BitmapGlyph{{0,g.bytes,vortex::GlyphKind::skip}};
        if (g.base=='\r') return vortex::BitmapGlyph{{0,g.bytes,vortex::GlyphKind::line}};
        if (g.base==' ') return vortex::BitmapGlyph{{9,g.bytes,vortex::GlyphKind::gap}};
        const int index = localization::casqueGlyph(g.base);
        if (index < 0) return vortex::BitmapGlyph{{0,g.bytes}};
        const auto& s = resources_.casque[std::size_t(index)];
        return vortex::BitmapGlyph{{s.width+1,g.bytes},
            {s.indices.data(),s.width,s.height,0,0,0,g.mark=='i'}, {},
            localization::accents(g.mark,s.width,s.height)};
    }};
    const vortex::TextCanvas<std::uint32_t> target{
        pixels.data(),width,height,width,colors_.data(),0,nullptr,colors_[255]};
    return target.draw(run,{8,y,11,312,viewHeight,vortex::TextWrap::afterGlyph,10}).y+14;
}

void Renderer::radar(std::vector<std::uint32_t>& pixels, const detector::Reading& reading) const
{
    const auto background = reading.phase ? 5 + std::min(*reading.phase, 7u) : 4;
    image(pixels, resources_.casque[background], 0, 171);
    if (!reading.phase) return;

    const vortex::IndexedOverlay dial(pixels.data(), width, height, width, vortex::IndexedRect{0,171,46,29});
    const auto count = std::min<std::size_t>(reading.count, reading.contacts.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto& contact = reading.contacts[i];
        const auto& dot = resources_.casque[13 + std::min(contact.intensity, 2u)];
        // DOS blitter 0x233f–0x2346 applies the SPR anchor before clipping.
        dial.draw(material(dot, colors_, true), contact.x, contact.y, dot.anchorX, dot.anchorY);
    }
}

bool Renderer::draw(std::vector<std::uint32_t>& pixels, const State& state) const
{
    if (pixels.size() != std::size_t(width)*height) return false;
    weaponView(pixels,state);
    if (state.slimePhase) slime(pixels,*state.slimePhase);
    vortex::blitNearest(panel_.data(), width, height - viewHeight, width,
                        pixels.data() + width * viewHeight, width, width, height - viewHeight, 0, 0, 1, 1);
    if (state.suitFlashes) {
        // EXE 0x13f4a..0x13faa, records at file 0x5693. Later pieces paint last.
        constexpr std::array<vortex::OverlayCue,6> pieces{{
            {129,175,0,22}, {141,175,0,23}, {125,161,0,20},
            {147,161,0,21}, {135,164,0,24}, {134,155,0,25}}};
        for (unsigned i = 0; i < pieces.size(); ++i) {
            if (!(state.suitFlashes & (1u << i))) continue;
            const auto& piece = pieces[i];
            image(pixels, resources_.casque[piece.first], piece.x, piece.y, true);
        }
    }
    radar(pixels, state.detector);
    // Original inventory renderer 0x141d3..0x14200 clears inclusive rectangle.
    vortex::fillRect(pixels.data(),width,height,width,{183,155,59,42},colors_[0]);
    equipment(pixels,state);
    bar(pixels,state.oxygen,288000,162);
    bar(pixels,state.health,1000,178);
    weapon(pixels,state);
    corners(pixels);
    message(pixels,state.message);
    int messageY = 16;
    for (const auto text : state.messages)
        if (!text.empty()) messageY = message(pixels,text,messageY);
    return true;
}

void Renderer::drawLevel(std::vector<std::uint32_t>& pixels, unsigned zone,
                         const std::vector<std::uint8_t>& font) const
{
    // Use the narrow strip above the radar, outside the message and play areas.
    const auto text = campaign_names::level(zone);
    interface_font::draw(pixels, font, colors_[102], text, 24 - 2 * int(text.size()), 154);
}

void Renderer::equipment(std::vector<std::uint32_t>& pixels, const State& state) const
{
    // EXE 0x141b8 sets opaque copies. Draw order 0x14205..0x14376,
    // with the card and injector Y tables at 0x14379 and 0x14391.
    if (state.oxygenBottle) image(pixels, resources_.casque[36], 184, 157);
    const unsigned cards = std::min(state.cards,3u), injectors = std::min(state.injectors,2u);
    constexpr int cardY[3][3] = {{171,0,0},{161,181,0},{157,171,185}};
    constexpr int injectorY[2][2] = {{168,0},{157,178}};
    for (unsigned i = 0; i < cards; ++i)
        image(pixels, resources_.casque[37], 205, cardY[cards-1][i]);
    for (unsigned i = 0; i < injectors; ++i)
        image(pixels, resources_.casque[38], 215, injectorY[injectors-1][i]);
    if (state.hasBomb) image(pixels, resources_.casque[39], 224, 177);
    if (state.batteryCharge >= 0) image(pixels, resources_.casque[state.batteryInUse ? 41 : 40], 222, 156);
}
} // namespace hud
