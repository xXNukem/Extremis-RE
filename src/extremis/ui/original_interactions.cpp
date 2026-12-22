#include "extremis/ui/original_interactions.h"
#include "extremis/ui/campaign_names.h"
#include "extremis/gameplay/player/player_vitals.h"

#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/world/original_travel.h"
#include "extremis/ui/interface_font.h"

#include <vortex/core/graphics/indexed_palette.h>
#include <vortex/core/graphics/indexed_overlay.h>
#include <vortex/core/graphics/indexed_text.h>
#include <vortex/core/graphics/frame_tween.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace interaction {
namespace {
anm_format::Animation loadClip(const std::filesystem::path& path, unsigned frames)
{
    try {
        auto movie = anm_format::load(path);
        if (movie.frames.size() != frames || !movie.hasCompleteFrames())
            throw std::runtime_error("Unexpected consumable animation dimensions");
        return movie;
    } catch (const std::runtime_error& error) {
        // A missing film must not disable the visor, inventory or level travel.
        std::cerr << "Skipping " << path.filename() << " (" << error.what() << ")\n";
        return {};
    }
}

void requireImage(const std::vector<spr_format::Image>& bank, std::size_t index, int w, int h)
{
    if (index >= bank.size() || bank[index].width != w || bank[index].height != h)
        throw std::runtime_error("Unsupported original interaction graphics");
}
void validatePixels(const std::vector<spr_format::Image>& bank, const char* error)
{
    for (const auto& sprite : bank) {
        if (!sprite.fits(320, 200) || !sprite.anchorWithin(sprite.width, sprite.height))
            throw std::runtime_error(error);
    }
}

void validate(const Resources& r)
{
    if (r.pickupMovie.frames.size() != pickupClip.length || !r.pickupMovie.hasCompleteFrames())
        throw std::runtime_error("Invalid pickup ANM");
    if (r.keyboard.size()!=10 || r.supplies.size()!=31 || r.weapons.size()!=26 ||
        r.inventory.size()!=27 || r.letters.size()!=76 || r.reader.size()!=5 || r.plan.size()!=5 || r.codes.size()!=10 || r.elevator.size()!=10)
        throw std::runtime_error("Invalid original interaction bank count");
    requireImage(r.keyboard,0,196,100); requireImage(r.supplies,12,196,100);
    requireImage(r.weapons,12,196,100); requireImage(r.inventory,0,184,180);
    requireImage(r.reader,0,196,100); requireImage(r.plan,0,196,100);
    requireImage(r.codes,0,196,100); requireImage(r.elevator,0,196,100);
    for (const auto* bank : {&r.keyboard,&r.supplies,&r.weapons,&r.inventory,&r.letters,&r.reader,&r.plan,&r.codes,&r.elevator})
        validatePixels(*bank, "Invalid original interaction sprite pixels");
    for (const auto* bank:{&r.supplyDoor,&r.weaponDoor,&r.planDoor}) {
        if (bank->size()!=1) throw std::runtime_error("Invalid terminal door bank");
        requireImage(*bank,0,196,128);
    }
    if (r.supplyOpening.size()!=12 || r.weaponOpening.size()!=11)
        throw std::runtime_error("Invalid cabinet opening bank");
    requireImage(r.supplyOpening,0,196,100); requireImage(r.weaponOpening,0,196,100);
    for (const auto* bank:{&r.supplyDoor,&r.weaponDoor,&r.planDoor,&r.supplyOpening,&r.weaponOpening})
        validatePixels(*bank, "Invalid terminal animation pixels");
    interface_font::validate(r.smallFont,8);
    interface_font::validate(r.tinyFont,5);
}
// INVENT_T.SPR has a three-pixel gap for missing letters. The baked title
// strips scale accent positions with the glyphs. The menu keeps native marks.
auto inventoryRun(const std::vector<spr_format::Image>& alphabet,std::string_view text,
                  bool baked,float scale=1.f)
{
    return vortex::GlyphRun{text,[&alphabet,baked,scale](std::string_view input,std::size_t offset) {
        const auto g=localization::glyph(input,offset);
        if (g.base == '%') {
            // INVENT_T lacks a percent sign. Use the same ink as the accent marks.
            static constexpr vortex::GlyphPoint percent[]{
                {0,0},{1,0},{0,1},{1,1}, {5,0},{4,1},{3,2},{2,3},{1,4},{0,5},
                {4,4},{5,4},{4,5},{5,5}};
            return vortex::BitmapGlyph{{7,g.bytes}, {}, {}, {percent, std::size(percent), 0, 1}};
        }
        if (g.base == '<') {
            static constexpr vortex::GlyphPoint less[]{{3,0},{2,1},{1,2},{0,3},{1,4},{2,5},{3,6}};
            return vortex::BitmapGlyph{{5,g.bytes}, {}, {}, {less, std::size(less), 0, 0}};
        }
        if (g.base == '+') {
            static constexpr vortex::GlyphPoint plus[]{
                {2,1},{2,2},{0,3},{1,3},{2,3},{3,3},{4,3},{2,4},{2,5}};
            return vortex::BitmapGlyph{{6,g.bytes}, {}, {}, {plus, std::size(plus), 0, 0}};
        }
        const int id = localization::basicGlyph(g.base);
        if (id < 0) return vortex::BitmapGlyph{{4,g.bytes}};
        const auto& s = alphabet[std::size_t(id)];
        const char mark=baked && (g.mark=='i' || g.mark=='l') ? 'e' : g.mark;
        return vortex::BitmapGlyph{{s.width+1,g.bytes},
            {s.indices.data(),s.width,s.height,0,0,0,mark=='i'}, {},
            localization::accents(mark,int(s.width*scale),s.height)};
    }};
}
void inventoryLine(spr_format::Image& target, const std::vector<spr_format::Image>& alphabet,
                   std::string_view value, int left, int top, int available, bool orange=false)
{
    const auto scale=inventoryRun(alphabet,value,true).fit(available,1);
    static const auto colors=[] {
        std::array<std::uint8_t,256> result{};
        for (unsigned i=0;i<256;++i) result[i]=std::clamp(int(i)-217,0,5)+67;
        return result;
    }();
    const vortex::TextCanvas<std::uint8_t> canvas{target.indices.data(),target.width,target.height,
        target.width,nullptr,254,orange?colors.data():nullptr,std::uint8_t(orange?67:216)};
    vortex::TextLayout box{left,top};
    box.columnScale=scale;
    canvas.draw(inventoryRun(alphabet,value,true,scale),box);
}
void localizedInventory(std::vector<spr_format::Image>& bank,
                        const std::vector<spr_format::Image>& alphabet,
                        localization::Language language)
{
    // Synthetic test resources intentionally contain one-pixel placeholders.
    if(bank[6].width!=71 || bank[6].height!=25 ||
       alphabet[0].width!=5 || alphabet[0].height!=9) return;
    const bool spanish=language==localization::Language::Spanish;
    // Base text occupies x=70..109 in the 184x180 sprite. The connector ends
    // at x=69 and the separate section panel begins at screen x=180.
    constexpr int bands[][2]={{2,22},{29,39},{48,68},{74,94},{98,118},{122,133}};
    for(const auto& band:bands)
        vortex::fillIndexed(bank[0].indices.data(),bank[0].width,bank[0].height,bank[0].width,
                            {70,band[0],40,band[1]-band[0]},254);
    // Both the label baked into the background and the selected sprite
    // use the same lines. The exit label lives in slot 26.
    const auto label = [&](int slot, int y, std::string_view first, std::string_view second = {}) {
        auto& selected = bank[slot];
        selected.width = 40;
        selected.height = second.empty() ? 9 : 18;
        selected.indices.assign(std::size_t(selected.width) * selected.height, 254);
        const auto line = [&](std::string_view text, int offset) {
            inventoryLine(bank[0], alphabet, text, 70, y + offset, 40);
            inventoryLine(selected, alphabet, text, 0, offset, 40, true);
        };
        line(first, 0);
        if (!second.empty()) line(second, 9);
    };
    const auto pocket = spanish ? "Bolsillo:" : "Poche:";
    label(1, 4, spanish ? "Batería" : "Batterie", spanish ? "Cargador" : "Chargeur");
    label(2, 31, spanish ? "Oxígeno" : "Oxygène");
    label(3, 50, pocket, spanish ? "Inyectores" : "Injecteurs");
    label(4, 76, pocket, spanish ? "Tarjetas" : "Cartes");
    label(5, 100, pocket, spanish ? "Bomba" : "Bombe");
    label(26, 124, spanish ? "Salir" : "Quitter");

    constexpr int titleTop[]={8,3,3,5,9};
    const std::string_view titles[5][2]={
        {spanish?"Batería SE":"Batterie SE",""},
        {spanish?"Reserva":"Réserve",spanish?"Oxígeno":"Oxygène"},
        {spanish?"Inyector":"Injecteur",spanish?"Tónico":"Tonique"},
        {spanish?"Tarjeta":"Carte",spanish?"Electrónica":"Électronique"},
        {spanish?"Bomba DAM10":"Bombe DAM10",""}};
    for(int n=0;n<5;++n) {
        auto& sprite=bank[6+n];
        // The title interior is uniformly palette 223 under the original
        // glyphs. Restore only that interior; the four border edges remain.
        vortex::fillIndexed(sprite.indices.data(),sprite.width,sprite.height,sprite.width,{2,2,67,20},223);
        const auto centered=[&](std::string_view line,int y) {
            const int width=std::max(0,inventoryRun(alphabet,line,true).width()-1);
            inventoryLine(sprite,alphabet,line,2+(67-std::min(width,61))/2,y,61);
        };
        centered(titles[n][0],titleTop[n]);
        if(!titles[n][1].empty()) centered(titles[n][1],titleTop[n]+10);
    }
}

constexpr std::array inventoryRows{14, 41, 60, 86, 110, 134}; // EXE file 0x1aafa.
constexpr std::array inventoryHeights{18, 9, 18, 18, 18, 9};
constexpr std::array yesNoCenters{92, 122};
constexpr int choiceHalfWidth = 12;
constexpr int choiceTop = 98;
constexpr int firstActionY = 157; // Status at 146 followed by 11-pixel rows.
constexpr int choiceHeight = 11;

// Inventory stores nominal PIT units, the supply panel stores whole seconds.
constexpr int batteryTicksPerPercent = 1440;
constexpr int oxygenTicksPerPercent = player::Vitals::maximumOxygen / 100;

std::string percentage(int ticks, int ticksPerPercent)
{
    if (ticks > 0 && ticks < ticksPerPercent) return "<1%";
    return std::to_string(ticks / ticksPerPercent) + "%";
}

// Show the direction and exact magnitude when the two truncated gauges tie.
std::string chargeDifference(int received, int returned, int ticksPerPercent)
{
    if (received == returned || received <= 0 || returned <= 0 ||
        received / ticksPerPercent != returned / ticksPerPercent) return {};
    const int delta = received - returned;
    return (delta > 0 ? "+" : "") + std::to_string(delta) + (delta == 1 || delta == -1 ? " tick" : " ticks");
}

int lockerTicks(std::uint16_t word, unsigned remainder)
{
    const int wholeTicks = (word & 0xfff) * player::Vitals::ticksPerSecond;
    return wholeTicks + int(remainder % player::Vitals::ticksPerSecond);
}

std::string label(std::string_view id)
{
    return std::string(localization::byId(id, localization::current()));
}

char cardPrefix(unsigned family)
{
    return family == 0 ? 'E' : family == 1 ? 'C' : 'N';
}

std::string batteryLevel(int charge)
{
    return "Battery level " + percentage(charge, batteryTicksPerPercent);
}

std::string oxygenLevel(int reserve)
{
    // EXE 0x1c4c4..0x1c4d7 truncates to a whole percentage.
    const int ticks = std::clamp(reserve, 0, player::Vitals::maximumOxygen);
    return "Reserve " + percentage(ticks, oxygenTicksPerPercent);
}

std::string_view batteryStatus(const State& state)
{
    if (state.batteryCharge < 0) return "No battery";
    if (state.batteryCharge == 0) return "Empty battery";
    if (state.batteryMode == player::BatteryMode::Radar) return "Battery utilized for the radar";
    if (state.batteryMode == player::BatteryMode::Optics) return "Battery utilized for optics system";
    return "Battery available";
}
} // namespace

std::optional<unsigned> hitTest(const State& s, Point point)
{
    if (s.phase != Phase::Ready) return {};
    const auto [x, y] = point;
    switch (s.screen) {
    case Screen::Supply: case Screen::Weapon: {
        const auto result = s.offerIndex < s.offers.size() ? s.offers[s.offerIndex].result :
                            player::Transfer::Taken;
        if (result == player::Transfer::Capacity || result == player::Transfer::Unsupported ||
            result == player::Transfer::Empty || result == player::Transfer::LiftCardRequired) return {};
        // The English pickup uses the original option masks, two rows higher.
        const int top = result == player::Transfer::Taken && localization::current() ==
                        localization::Language::English ? choiceTop - 2 : choiceTop;
        if (y < top || y >= top + choiceHeight) return {};
        for (unsigned i = 0; i < yesNoCenters.size(); ++i)
            if (x >= yesNoCenters[i] - choiceHalfWidth && x < yesNoCenters[i] + choiceHalfWidth) return i;
        break;
    }
    case Screen::Inventory:
        if (!s.inventoryUse) {
            if (x < 135 || x >= 181) return {};
            for (unsigned i = 0; i < inventoryRows.size(); ++i)
                if (y >= inventoryRows[i] && y < inventoryRows[i] + inventoryHeights[i])
                    return i;
            return {};
        }
        if (x >= 70 && x < 250 && y >= firstActionY && y < 187) {
            const auto choice = unsigned(y - firstActionY) / 11;
            if (choice <= s.lastInventoryAction()) return choice;
        }
        break;
    case Screen::Cards:
        if (x >= 70 && x < 250 && y >= 146 && y < 187) {
            const unsigned row = unsigned(y - 146) / 11;
            const auto count = std::count_if(s.cards.begin(), s.cards.end(), [](int card) { return card >= 0; });
            if (!count && row == 1) return 0;
            if (count && s.notice.empty() && row <= unsigned(count)) return row;
        }
        break;
    case Screen::Code:
        if (x >= 88 && x < 88 + 15 * int(keypadColumns) && y >= 58 && y < 92)
            return unsigned((x - 88) / 15) + unsigned((y - 58) / 17) * keypadColumns;
        if (x >= 88 && x < 126 && y >= 92 && y < 104) return keypadExit;
        break;
    case Screen::Elevator:
        if (x >= 136 && x < 232 && y >= 31 && y < 95) return unsigned(94 - y) / 16;
        break;
    case Screen::Codes:
        if (x >= 134 && x < 240 && y >= 64 && y < 100) return unsigned(y - 64) / 18;
        break;
    case Screen::Reader: case Screen::Plan: break;
    }
    return {};
}

Resources load(const std::filesystem::path& directory)
{
    Resources r;
    r.pickupMovie=anm_format::load(directory/"A_ARME.ANM");
    r.injectorMovie = loadClip(directory / "INJECT.ANM", useClip(Consumable::Injector).length);
    r.oxygenMovie = loadClip(directory / "OXYGEN.ANM", useClip(Consumable::Oxygen).length);
    r.supplyDoor=spr_format::load(directory/"CH_OBJ2.SPR");
    r.supplyOpening=spr_format::load(directory/"CH_OBJ3.SPR");
    r.weaponDoor=spr_format::load(directory/"CHARME2.SPR");
    r.weaponOpening=spr_format::load(directory/"CHARME3.SPR");
    r.planDoor=spr_format::load(directory/"B_PLAN2.SPR");
    r.keyboard=spr_format::load(directory/"CHARME.SPR");
    r.supplies=spr_format::load(directory/"CH_OBJ4A.SPR");
    r.weapons=spr_format::load(directory/"CHARME4A.SPR");
    r.inventory=spr_format::load(directory/"INVENT_A.SPR");
    r.letters=spr_format::load(directory/"INVENT_T.SPR");
    r.reader=spr_format::load(directory/"B_PORTE.SPR");
    r.plan=spr_format::load(directory/"B_PLAN3.SPR");
    r.elevator=spr_format::load(directory/"CH_LEVEL.SPR");
    // Validate the two fonts together after checking all sprite banks.
    const auto readFont = [&](const char* name) {
        std::ifstream file(directory / name, std::ios::binary);
        return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    };
    r.tinyFont = readFont("TYPO_3X5.BIN");
    r.codes=spr_format::load(directory/"B_CODE.SPR");
    r.palette=wall_textures::loadPalette(directory/"PAL_DI.PAL");
    r.smallFont = readFont("TYPO_3X8.BIN");
    validate(r);
    return r;
}
Renderer::Renderer(Resources resources): resources_(std::move(resources))
{
    validate(resources_);
    colors_=vortex::palette::pack(resources_.palette);
    for(unsigned i=0;i<2;++i) {
        localizedInventory_[i]=resources_.inventory;
        localizedInventory(localizedInventory_[i],resources_.letters,
                           i?localization::Language::French:localization::Language::Spanish);
    }
}
void Renderer::image(std::vector<std::uint32_t>& pixels, const spr_format::Image& s,
                     int x, int y, bool transparent, int clipTop, int clipBottom,
                     int clipLeft, int clipRight) const
{
    // EXE 0x233f/0x2346 subtracts the per-image pivot before clipping.
    const vortex::IndexedRect clip{clipLeft,clipTop,clipRight-clipLeft,clipBottom-clipTop};
    vortex::IndexedOverlay(pixels.data(),320,200,320,clip).draw(
        {s.indices.data(),s.width,s.height,colors_.data(),nullptr,transparent?0:-1},x,y,s.anchorX,s.anchorY);
}
void Renderer::smallText(std::vector<std::uint32_t>& pixels, std::string_view text, int x, int y, bool tiny) const
{
    const auto localized=localization::translate(text);
    interface_font::draw(pixels,tiny?resources_.tinyFont:resources_.smallFont,
                         colors_[tiny?24:102],localized,x,y);
}
void Renderer::markRow(std::vector<std::uint32_t>& pixels, int y) const
{
    // Keep the original text visible. Mark the active row in the two free margins.
    for (int x : {70, 248}) vortex::fillRect(pixels.data(),320,200,320,{x,y+1,2,6},colors_[67]);
}
void Renderer::menuText(std::vector<std::uint32_t>& pixels, std::string_view text, int y) const
{
    const auto localized=localization::translate(text);
    const auto run=inventoryRun(resources_.letters,localized,false);
    const float factor=localization::current()!=localization::Language::English ? run.fit(176) : 1.f;
    vortex::TextLayout box{72+int((176-run.width()*factor)/2),y};
    box.columnScale=factor;
    box.roundEach=true;
    const vortex::TextCanvas<std::uint32_t> canvas{pixels.data(),320,200,320,colors_.data(),
        -1,nullptr,colors_[102],vortex::IndexedRect{72,146,176,41}};
    canvas.draw(run,box);
}
void Renderer::code(std::vector<std::uint32_t>& pixels, const State& s, bool interactive) const
{
    image(pixels,resources_.keyboard[0],62,25,false);
    // Selected key positions, EXE 0x1967c..0x196af. Rightmost keys are erase/enter.
    const bool showExit = interactive && s.phase==Phase::Ready && !s.codeAccepted;
    const unsigned key = std::min(s.selection, showExit ? keypadExit : keypadEnter);
    if (s.pressedKey && *s.pressedKey < keypadExit && s.fingerPhase == 2) {
        const auto pressed=*s.pressedKey;
        image(pixels, resources_.keyboard[1], 88 + 15 * int(pressed % keypadColumns),
              pressed < keypadColumns ? 58 : 75);
    }
    // Recovered resting glove/finger pose, EXE 0x196b4..0x19707.
    const int handX = 70 + 15 * int(key % keypadColumns);
    const int press = s.fingerPhase == 2 ? 8 : s.fingerPhase ? 4 : 0;
    int handY = 70 + 17 * int(key / keypadColumns) - press;
    if (s.phase == Phase::HandOut) handY += 4 * travelFrame(s.frame);
    if (s.phase == Phase::HandIn) handY += 64 - 4 * travelFrame(s.frame);
    image(pixels,resources_.keyboard[6],handX,handY,true,25,125,62,258);
    image(pixels,resources_.keyboard[s.fingerPhase==2?9:s.fingerPhase?8:7],handX+42,handY+9,true,25,125,62,258);
    if (showExit) {
        const auto label=localization::byId("menu.exit",localization::current());
        const int left=88, top=92, width=4*int(label.size())+6;
        vortex::fillRect(pixels.data(),320,200,320,{left,top,width,12},colors_[key==keypadExit ? 102 : 220]);
        vortex::fillRect(pixels.data(),320,200,320,{left+1,top+1,width-2,10},colors_[0]);
        smallText(pixels,label,left+3,top+2);
    }
    if (!s.notice.empty()) {
        if (simplified() && s.codeAccepted && s.entered.empty()) {
            const auto text = localization::byId("names.seized", localization::current());
            smallText(pixels, campaign_names::level(s.elevatorZone) + " - " + std::string(text), 77, 36);
        } else smallText(pixels,s.notice,77,36);
        return;
    }
    const std::string prompt = simplified() ?
        campaign_names::level(s.elevatorZone) + " - " +
            std::string(localization::byId("names.enter", localization::current())) + "  " :
        "TYPE IN CODE ZONE "+s.zoneName+"    ";
    const bool secondLine = !simplified() && localization::current() != localization::Language::English;
    smallText(pixels, secondLine ? std::string_view(prompt).substr(0, prompt.size() - 4) : prompt, 77, 36);
    const int codeX = secondLine ? 77 : 77 + localization::letters(prompt, 4).width();
    const int codeY = secondLine ? 46 : 36;
    smallText(pixels,s.entered,codeX,codeY);
    for (std::size_t i=s.entered.size();i<6;++i)
        smallText(pixels,".",codeX+4*int(i),codeY);
}
void Renderer::supply(std::vector<std::uint32_t>& pixels, const State& s, bool weapon) const
{
    const auto& bank = weapon ? resources_.weapons : resources_.supplies;
    image(pixels, bank[12], 62, 25, false);
    const auto* offer = s.offerIndex < s.offers.size() ? &s.offers[s.offerIndex] : nullptr;
    const bool deposit = offer && offer->incoming == player::emptyPanel;
    const auto contents = deposit ? offer->outgoing : s.contents;
    const unsigned kind = contents >> 12, amount = contents & 0xfff;
    const auto* pos = contentPosition(weapon, kind);
    if (!pos) {
        if (offer) transferChoices(pixels, s, *offer);
        return;
    }
    image(pixels, bank[kind], pos->displayX, pos->displayY);
    const bool card = !weapon && kind >= 3 && kind <= 5;
    const auto language = localization::current();
    constexpr unsigned supplyTitles[] = {7, 8, 9, 10, 10, 10, 11};
    const auto title = weapon ? kind + 6 : supplyTitles[kind];
    image(pixels, bank[title], 75, 32);
    if (!weapon && language != localization::Language::English) {
        vortex::fillRect(pixels.data(),320,200,320,{77,34,67,22},colors_[220]);
        constexpr const char* ids[]={"modal.supply_battery","modal.supply_oxygen","modal.supply_energy",
            "modal.supply_card","modal.supply_card","modal.supply_card","modal.supply_bomb"};
        const auto text=localization::byId(ids[kind], language);
        const auto line=text.find('\n');
        smallText(pixels,text.substr(0,line),79,line==std::string_view::npos?41:37,true);
        if(line!=std::string_view::npos) smallText(pixels,text.substr(line+1),79,44,true);
    }
    const bool timed = !weapon && kind < 2;
    const unsigned number = timed ? amount / (kind == 0 ? 9 : 18) : amount;
    const bool fraction = offer && (deposit ? offer->outgoingRemainder : offer->incomingRemainder);
    const bool traceCharge = timed && !number && (amount || fraction);
    const auto alias = card && simplified() ? campaign_names::card(contents - 0x3000) :
                                             campaign_names::CardLabel{};
    if (!alias.primary.empty()) {
        vortex::fillRect(pixels.data(), 320, 200, 320, {145,32,106,15}, colors_[223]);
        interface_font::draw(pixels, resources_.tinyFont, colors_[102], alias.primary,
                             148, alias.secondary.empty() ? 37 : 33);
        interface_font::draw(pixels, resources_.tinyFont, colors_[102], alias.secondary, 148, 40);
    } else if (language != localization::Language::English || number > 999 || traceCharge) {
        vortex::fillRect(pixels.data(), 320, 200, 320, {145,32,106,15}, colors_[223]);
        const auto id = weapon ? "modal.ammo" : card ? "modal.number" : "modal.condition";
        auto text = label(id) + ": ";
        if (card) text += cardName(contents - 0x3000);
        else if (traceCharge) text += "<1%";
        else text += std::to_string(number) + (weapon ? "" : "%");
        const int x = 198 - localization::letters(text, 4).width() / 2;
        interface_font::draw(pixels, resources_.tinyFont, colors_[102], text, x, 36);
    } else {
        if (card) {
            image(pixels,bank[27],145,32);
            image(pixels,bank[28+kind-3],214,36);
        } else if (!weapon) image(pixels,bank[26],145,32);
        vortex::visitDigits(number,3,[&](unsigned i,unsigned digit) {
            image(pixels,bank[16+digit],(weapon?220:221)+6*int(i),36);
        });
    }

    if (offer && offer->result != player::Transfer::Taken) transferChoices(pixels, s, *offer);
    else takeQuestion(pixels, s, bank);
}

void Renderer::transferChoices(std::vector<std::uint32_t>& pixels, const State& s,
                               const player::Offer& offer) const
{
    // Match the question sprite's footprint. Each row fits fifteen TYPO glyphs.
    vortex::fillRect(pixels.data(), 320, 200, 320, {75,60,64,52}, colors_[220]);
    vortex::fillRect(pixels.data(), 320, 200, 320, {76,61,62,50}, colors_[223]);
    const auto line = [&](int row, std::string_view text) {
        const int x = 107 - localization::letters(text, 4).width() / 2;
        interface_font::draw(pixels, resources_.tinyFont, colors_[102], text, x, 65 + row * 8);
    };
    using player::Transfer;
    const bool deposit = offer.incoming == player::emptyPanel;
    const unsigned kind = (deposit ? offer.outgoing : offer.incoming) >> 12;
    const auto slot = [&] { return label("locker.slot") + " " + std::to_string(offer.slot + 1); };
    if (deposit) {
        line(0, label("locker.empty"));
        if (s.offers.size() > 1)
            line(1, "W/S " + std::to_string(s.offerIndex + 1) + "/" + std::to_string(s.offers.size()));
        if (offer.weapon || (kind >= 2 && kind <= 5)) line(2, slot());
        if (offer.result == Transfer::LiftCardRequired) {
            line(3, label("locker.keep"));
            line(4, label("locker.lift"));
            return;
        }
        line(3, label("locker.deposit"));
    } else if (offer.result == Transfer::Exchanged) {
        if (offer.weapon) {
            // CHARME4A title sprites 6..11, indexed by the outgoing family.
            constexpr std::array names{"LG 200 M","Bolter 200M","Multi Bolter RC",
                                       "SML 1F","Plasma Gun PI","Las-cannon"};
            const unsigned outgoing = offer.outgoing >> 12;
            line(0, label("locker.give"));
            if (outgoing < names.size()) line(1, names[outgoing]);
            line(2, label("modal.ammo") + " " + std::to_string(offer.outgoing & 0xfff));
        } else if (kind >= 3 && kind <= 5) {
            line(0, label("locker.pocket_full"));
            line(2, label("locker.choose_card"));
        } else {
            const int divisor = kind == 0 ? batteryTicksPerPercent : kind == 1 ? oxygenTicksPerPercent : 1;
            const int received = kind == 2 ? offer.incoming & 0xfff :
                                 lockerTicks(offer.incoming, offer.incomingRemainder);
            const int returned = kind == 2 ? offer.outgoing & 0xfff :
                                 lockerTicks(offer.outgoing, offer.outgoingRemainder);
            line(0, label("locker.take") + " " + percentage(received, divisor));
            line(1, label("locker.give") + " " + percentage(returned, divisor));
            line(2, kind == 2 ? slot() : chargeDifference(received, returned, divisor));
        }
        line(3, label(s.replacing ? "locker.confirm" : "locker.swap"));
    } else {
        if (offer.result == Transfer::Capacity && offer.weapon) {
            line(0, label("locker.have_gun"));
            const auto hint = localization::byId("locker.multi", localization::current());
            const auto split = hint.find('\n');
            line(1, hint.substr(0, split));
            line(2, hint.substr(split + 1));
        } else if (offer.result == Transfer::Capacity) {
            line(1, label(kind == 6 ? "locker.have_bomb" : "locker.pocket_full"));
        } else {
            line(1, label("locker.unavailable"));
        }
        line(4, label("locker.close"));
        return;
    }
    yesNo(pixels, s);
}

void Renderer::yesNo(std::vector<std::uint32_t>& pixels, const State& s) const
{
    for (unsigned index = 0; index < yesNoCenters.size(); ++index) {
        const auto option = localization::byId(index ? "modal.no" : "modal.yes", localization::current());
        const int x = yesNoCenters[index];
        const bool selected = s.selection == index;
        const auto highlight = colors_[s.blinkVisible ? 102 : 216];
        const vortex::IndexedRect box{x - choiceHalfWidth, choiceTop, 2 * choiceHalfWidth, choiceHeight};
        vortex::fillRect(pixels.data(), 320, 200, 320, box, selected ? highlight : colors_[223]);
        interface_font::draw(pixels, resources_.tinyFont, colors_[selected ? 223 : 102], option,
                             x - localization::letters(option, 4).width() / 2, choiceTop + 4);
    }
}

void Renderer::takeQuestion(std::vector<std::uint32_t>& pixels, const State& s,
                            const std::vector<spr_format::Image>& bank) const
{
    image(pixels,bank[13],75,60);
    if(localization::current()==localization::Language::English) {
        // Original question and choice sprites retain their DOS presentation.
        image(pixels,bank[s.selection==0?15:14],s.selection==0?117:90,96);
    } else {
        vortex::fillRect(pixels.data(),320,200,320,{77,64,60,45},colors_[220]);
        const auto language=localization::current();
        const auto question=localization::byId("modal.take_question",language);
        const auto split=language==localization::Language::Spanish?std::size_t(7):std::size_t(11);
        smallText(pixels,question.substr(0,split),77,72,true);
        smallText(pixels,question.substr(split+1),77,80,true);
        yesNo(pixels, s);
    }
    if (!s.notice.empty()) smallText(pixels,s.notice,77,110);
}

const std::vector<spr_format::Image>& Renderer::inventoryBackdrop(std::vector<std::uint32_t>& pixels) const
{
    const auto language = localization::current();
    const auto& bank = language == localization::Language::English ? resources_.inventory :
                       localizedInventory_[language == localization::Language::French ? 1 : 0];
    image(pixels, bank[0], 68, 10, false);
    return bank;
}

void Renderer::cardIcon(std::vector<std::uint32_t>& pixels, const std::vector<spr_format::Image>& bank,
                        int card, unsigned row) const
{
    const auto family = unsigned(card) >> 12;
    if (family < 3) image(pixels, bank[19 + family], 203, 50 + 31 * int(row));
}

void Renderer::cardRow(std::vector<std::uint32_t>& pixels, const State& state, int card, unsigned row) const
{
    const bool choice = state.screen == Screen::Cards;
    const int y = 146 + 11 * int(row);
    if (simplified()) {
        auto text = campaign_names::card(card).row();
        if (!text.empty()) {
            if (choice) {
                const auto action = state.replacing ? "names.swap" : "names.use";
                text = std::string(localization::byId(action, localization::current())) + " " + text;
            }
            const int x = 160 - localization::letters(text, 4).width() / 2;
            interface_font::draw(pixels, resources_.smallFont, colors_[102], text, x, y);
            return;
        }
    }
    const char* prefix = !choice ? "Card " : state.replacing ? "Exchange with card " : "Use card ";
    menuText(pixels, prefix + cardName(card), y);
}

void Renderer::cards(std::vector<std::uint32_t>& pixels, const State& s) const
{
    const auto& bank = inventoryBackdrop(pixels);
    if (s.replacing && s.contents >= 0x3000 && s.contents < 0x6000) {
        const auto incoming = s.contents - 0x3000;
        const auto alias = simplified() ? campaign_names::card(incoming).row() : std::string{};
        const auto title = label("locker.take") + " " + (alias.empty() ? cardName(incoming) : alias);
        if (alias.empty()) {
            smallText(pixels, title, 215 - localization::letters(title, 4).width() / 2, 20);
        } else {
            // The stock names fit up to three lines in the 69 x 23 title cell.
            vortex::wrapCentered(title, 64, 215, 14, 7,
                [](std::string_view text) { return float(localization::letters(text, 4).width()); },
                [&](std::string_view text, float x, float y) {
                    if (y > 28) return false;
                    interface_font::draw(pixels, resources_.tinyFont, colors_[102], text, int(x), int(y));
                    return true;
                });
        }
    }
    unsigned count = 0;
    for (int card : s.cards) {
        if (card < 0) continue;
        cardIcon(pixels, bank, card, count);
        ++count;
    }
    vortex::fillRect(pixels.data(),320,200,320,{72,146,176,41},colors_[254]);
    if (!s.notice.empty()) {
        menuText(pixels,s.notice,146);
        if (count) return; // Reader rejection owns the menu until navigation.
    } else if (!count) {
        menuText(pixels,s.elevator?"No elevator card":"No security card",146);
    } else {
        unsigned entry=0;
        for (int card:s.cards) if (card>=0) cardRow(pixels, s, card, entry++);
    }
    menuText(pixels, "Exit", 146 + 11 * int(count ? count : 1));
    if (s.selection <= count) markRow(pixels, 146 + 11 * int(count ? s.selection : 1));
}

void Renderer::inventoryActions(std::vector<std::uint32_t>& pixels, const State& s, unsigned section) const
{
    const auto action = [&](std::string_view text, unsigned index) {
        const int y = firstActionY + 11 * int(index);
        menuText(pixels, text, y);
        if (s.useSelection == index) markRow(pixels, y);
    };
    if (section == 0) {
        using Mode = player::BatteryMode;
        menuText(pixels, batteryLevel(s.batteryCharge), 146);
        action(s.batteryMode == Mode::Off ? "Turn on radar" :
               s.batteryMode == Mode::Radar ? "Turn off radar" : "Turn off optics", 0);
        action(s.batteryMode == Mode::Optics ? "Turn on radar" : "Turn on optics", 1);
        action("No change", 2);
    } else if (section == 1) {
        menuText(pixels, oxygenLevel(s.oxygenReserve), 146);
        action("Use oxygen bottle", 0);
        action("Do not use", 1);
    } else if (section == 2) {
        unsigned option = 0;
        if (s.injectors[0] > 0) action("Use injector-1", option++);
        if (s.injectors[1] > 0) action("Use injector-2", option++);
        action("Do not use", option);
    } else {
        action("Use bomb", 0);
        action("Do not use", 1);
    }
}

void Renderer::injectorStatus(std::vector<std::uint32_t>& pixels, const State& s,
                              const std::vector<spr_format::Image>& bank) const
{
    unsigned doses = 0;
    for (unsigned i = 0; i < s.injectors.size(); ++i) {
        const int charge = s.injectors[i];
        if (charge > 0) ++doses;
        image(pixels, bank[charge < 0 ? 13 : 18], i ? 224 : 195, i ? 85 : 44);
        smallText(pixels, std::to_string(i + 1), i ? 216 : 187, i ? 107 : 66);
        if (s.inventoryUse) continue;
        const auto status = charge < 0 ? label("inventory.absent") :
                            charge == 0 ? label("inventory.empty") : std::to_string(charge) + "%";
        const auto text = label("inventory.injector") + " " + std::to_string(i + 1) + "  " + status;
        menuText(pixels, text, 157 + 11 * int(i));
    }
    menuText(pixels, "Doses " + std::to_string(doses), 146);
    if (!s.inventoryUse && s.fullHealth && doses) menuText(pixels, "Full health", 179);
}

void Renderer::inventory(std::vector<std::uint32_t>& pixels, const State& s) const
{
    const auto& bank = inventoryBackdrop(pixels);
    const unsigned section=std::min(s.selection,5u);
    if (section<5) image(pixels,bank[6+section],180,11);
    image(pixels,bank[section==5?26:1+section],139,inventoryRows[section]);
    vortex::fillRect(pixels.data(),320,200,320,{72,146,176,41},colors_[254]);
    if (section == 2) injectorStatus(pixels, s, bank);
    if (section == 4) {
        // EXE 0x1c849..0x1c8b6. The choice at 0x1bfcd keeps the object in view.
        image(pixels, bank[s.mine < 0 ? 15 : 22], 198, 60, false);
        menuText(pixels, s.mine < 0 ? "No bomb" : "Bomb operational", 146);
    }
    if (s.inventoryUse) {
        inventoryActions(pixels, s, section);
        return;
    }
    switch(section) {
    case 0:
        image(pixels,bank[s.batteryCharge<0?11:16],199,66);
        menuText(pixels, batteryStatus(s), 146);
        if (s.batteryCharge > 0) menuText(pixels, batteryLevel(s.batteryCharge), 157);
        break;
    case 1:
        image(pixels,bank[s.oxygenReserve<0?12:17],197,40);
        if (s.oxygenReserve > 0) menuText(pixels, oxygenLevel(s.oxygenReserve), 146);
        else menuText(pixels, s.oxygenReserve < 0 ? "No oxygen bottle" : "Empty oxygen bottle", 146);
        menuText(pixels, "Active tank " + percentage(s.activeOxygen, oxygenTicksPerPercent), 157);
        if (s.oxygenReserve > 0 && !s.oxygenUsable) menuText(pixels, "Need a fuller reserve", 168);
        menuText(pixels, chargeDifference(s.oxygenReserve, s.activeOxygen, oxygenTicksPerPercent), 179);
        break;
    case 3: {
        unsigned row=0;
        for (int card:s.cards) if (card>=0) {
            cardIcon(pixels, bank, card, row);
            cardRow(pixels, s, card, row++);
        }
        if (!row) menuText(pixels,"No cards",146);
        break;
    }
    case 5: menuText(pixels,"Exit",146); break;
    }
}
bool Renderer::draw(std::vector<std::uint32_t>& pixels, const State& state) const
{
    if (pixels.size()!=320*200) return false;
    if (state.consumable) {
        const auto& pages = resources_.movie(*state.consumable).frames;
        if (state.phase != Phase::Movie || state.frame >= pages.size() || pages[state.frame].size() != pixels.size())
            return false;
    }
    if (sequence(pixels,state)) return true;
    switch(state.screen) {
    case Screen::Elevator: {
        const auto& bank=resources_.elevator;
        image(pixels,bank[0],62,25,false);
        for (unsigned row=0;row<4;++row) {
            const auto* route=original::route(state.elevatorIndex,row);
            if (!route || !route->exists) continue;
            const int y=82-16*int(row);
            if (simplified()) {
                const auto name = campaign_names::level(route->zone);
                smallText(pixels, name, 208 - 2 * int(name.size()), y + 3, true);
            } else {
                smallText(pixels,route->label.substr(0,4),200,y,true);
                smallText(pixels,route->label.substr(4,4),200,y+6,true);
            }
            if (original::admitted(*route,state.useSelection,state.elevatorZone,state.elevatorSector))
                image(pixels,bank[route->zone==state.elevatorZone?3:1],142,y-3);
        }
        if(state.phase!=Phase::Opening) {
            const int percent=state.phase==Phase::CardInsert?5*int(std::min(state.frame,20u)):100;
            const vortex::FrameTween card{percent,100};
            image(pixels,bank[5],card.between(62,78),percent==100?41:card.between(125,40),true,54,125,62,258);
        }
        if(state.phase==Phase::Opening || state.phase==Phase::CardInsert) break;
        const int handY = state.phase == Phase::HandIn ? 123 - 2 * travelFrame(state.frame) :
                          87 - 16 * int(std::min(state.selection, 3u));
        image(pixels,bank[6],136,handY+4,true,25,125,62,258);
        image(pixels,bank[7],178,handY+13,true,25,125,62,258);
        if (!state.notice.empty()) smallText(pixels,state.notice,77,110);
        break;
    }
    case Screen::Inventory: inventory(pixels,state); break;
    case Screen::Code: code(pixels,state); break;
    case Screen::Supply: supply(pixels,state,false); break;
    case Screen::Weapon: supply(pixels,state,true); break;
    case Screen::Cards: cards(pixels,state); break;
    case Screen::Reader: reader(pixels,state); break;
    case Screen::Codes:
        image(pixels,resources_.codes[0],62,25,false);
        image(pixels,resources_.codes[1],85,52,true,65,125);
        {
            const int handY=state.phase==Phase::HandIn?168-5*int(std::min(state.frame,20u)):state.selection?86:68;
            image(pixels,resources_.codes[5],134,handY,true,25,125,62,258);
            image(pixels,resources_.codes[6],173,handY+8,true,25,125,62,258);
        }
        if (simplified() && state.codeZone && *state.codeZone < original::codes.size()) {
            const auto code = original::codes[*state.codeZone].letters;
            const auto title = localization::byId("names.code", localization::current());
            smallText(pixels, campaign_names::level(*state.codeZone) + " - " +
                      std::string(title) + "  " + std::string(code), 76, 37);
        } else smallText(pixels,state.notice,76,37);
        break;
    case Screen::Plan: shutters(pixels,state); break;
    }
    return true;
}
std::optional<std::uint8_t> codeChecksum(std::string_view code)
{
    if (code.size()!=6) return {};
    unsigned sum=0;
    for (unsigned i=0;i<6;++i) {
        if (code[i]<'A' || code[i]>'L') return {};
        sum+=unsigned(code[i]-'A')<<i;
    }
    return std::uint8_t(sum);
}
std::string cardName(int packed)
{
    if (packed<0) return {};
    const unsigned kind=unsigned(packed)>>12, value=unsigned(packed)&0xfff;
    std::string result(1, cardPrefix(kind));
    if (value > 999) return result + std::to_string(value);
    vortex::visitDigits(value,3,[&](unsigned,unsigned digit){result+=char('0'+digit);});
    return result;
}
}
