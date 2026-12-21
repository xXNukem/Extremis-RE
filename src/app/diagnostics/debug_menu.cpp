#include "app/diagnostics/debug_menu.h"
#include "extremis/gameplay/items/level_items.h"
#include "extremis/ui/campaign_names.h"
#include "extremis/world/original_travel.h"
#include "extremis/world/player_collision.h"

#include <vortex/platform/sdl_presentation.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
bool supplyPanel(const items::Panel& panel)
{
    return !panel.weapon && !panel.cardReader && !panel.codePanel && !panel.codeReader && !panel.elevator;
}

std::string verifiedCode(const game_lab::Level& level, unsigned zone)
{
    if (!level.accessCode || zone >= interaction::original::codes.size()) return {};
    const auto letters = interaction::original::codes[zone].letters;
    if (interaction::codeChecksum(letters) != level.accessCode) return {};
    return std::string(letters);
}
} // namespace

void DebugMenu::load(const std::filesystem::path& lab)
{
    DebugMenu next;
    const auto count = game_lab::loadBankTable(lab).size();
    next.levels_.reserve(count);
    for (unsigned zone = 0; zone < count; ++zone)
        next.levels_.push_back(game_lab::loadLevel(lab, zone).level);

    for (unsigned zone = 0; zone < count; ++zone) {
        const auto& level = next.levels_[zone];
        const auto walls = collision::staticWorld(level);
        for (unsigned i = 0; i < interaction::original::lifts.size(); ++i) {
            const auto& lift = interaction::original::lifts[i];
            for (const auto& route : lift.routes) {
                if (!route.exists || route.zone != zone) continue;
                const auto& sector = level.sectors.at(route.sector);
                for (const auto& wall : walls) {
                    if (collision::overlaps(wall, {double(sector.gx) + lift.x, double(sector.gy) + lift.y}, 30))
                        throw std::runtime_error("Invalid original elevator arrival level " +
                                                 std::to_string(zone + 1) + " lift " + std::to_string(i));
                }
                const auto label = "NIVEL " + std::to_string(zone + 1) + " ASC " + std::to_string(i) +
                                   " S" + std::to_string(route.sector);
                next.entries_[Levels].push_back({label, 0,
                    ItemSession::Travel{zone, {route.sector, lift.x, lift.y, lift.angle}}});
            }
        }
    }

    std::set<std::uint16_t> weapons, supplies;
    for (const auto& level : next.levels_) {
        const items::World world(level);
        for (const auto& p : world.panels()) {
            if (p.weapon && p.contents != 0xffff && (p.contents & 0x0fff) > 0) weapons.insert(p.contents);
            if (supplyPanel(p) && (p.contents >> 12) < 3) supplies.insert(p.contents);
        }
    }
    for (auto c : weapons) {
        const auto label = "ARMA " + std::to_string(c >> 12) + " MUNICION " + std::to_string(c & 0x0fff);
        next.entries_[Weapons].push_back({label, c, {}});
    }
    constexpr const char* names[]{"BATERIA ", "OXIGENO ", "INYECTOR "};
    for (auto c : supplies)
        next.entries_[Supplies].push_back({names[c >> 12] + std::to_string(c & 0x0fff), c, {}});
    next.entries_[Enemies].push_back({"ACTIVAR / DESACTIVAR", 0, {}});
    *this = std::move(next);
}

void DebugMenu::refresh(unsigned zone) {
    if (zone_==zone) return;
    zone_ = zone;
    row_ = 0;
    replacement_.reset();
    entries_[Cards].clear();
    entries_[Codes].clear();
    if (zone>=levels_.size()) return;
    const auto& level=levels_[zone];
    std::set<std::uint16_t> cards;
    const items::World world(level);
    const auto code = verifiedCode(level, zone);
    for (const auto& p:world.panels()) {
        const std::string id="S"+std::to_string(p.sector)+"/P"+std::to_string(p.wall);
        if (supplyPanel(p) && (p.contents>>12)>=3 && (p.contents>>12)<=5)
            cards.insert(p.contents);
        if (!p.elevator && !p.cardReader && !p.codeReader) {
            const auto label = id + (p.codePanel ? " TERMINAL " : " TAQUILLA ");
            entries_[Codes].push_back({label + (code.empty() ? "PENDIENTE DE INVESTIGACION" : code), 0, {}});
        }
        if (p.codeReader) for (auto index:level.codeTargets) {
            std::string value="PENDIENTE DE INVESTIGACION";
            if (index<interaction::original::codes.size()) {
                const auto& c=interaction::original::codes[index];
                value=std::string(c.zone)+" "+std::string(c.letters);
            }
            entries_[Codes].push_back({id+" CONSULTA "+value,0,{},index});
        }
    }
    for (auto c:cards) entries_[Cards].push_back({interaction::cardName(c-0x3000),c,{}});
}
bool DebugMenu::event(const SDL_Event& e, player::Inventory& inventory, unsigned zone) {
    refresh(zone);
    cards_=inventory.cards();
    if (e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode==SDL_SCANCODE_F8) {
        open_=!open_; replacement_.reset(); return true;
    }
    if (!open_) return false;
    if (e.type!=SDL_EVENT_KEY_DOWN || e.key.repeat) return true;
    const auto key=e.key.scancode;
    if (key==SDL_SCANCODE_ESCAPE) { if(replacement_) replacement_.reset(); else open_=false; return true; }
    if (replacement_) {
        if (key==SDL_SCANCODE_UP) slot_=(slot_+2)%3;
        if (key==SDL_SCANCODE_DOWN) slot_=(slot_+1)%3;
        if (key==SDL_SCANCODE_RETURN) { inventory.replaceCard(*replacement_,slot_); replacement_.reset(); notice_="TARJETA INTERCAMBIADA"; }
        return true;
    }
    if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) {
        const unsigned step = key == SDL_SCANCODE_RIGHT ? 1 : CategoryCount - 1;
        category_ = (category_ + step) % CategoryCount;
        row_ = 0;
        notice_.clear();
    }
    const auto& list=entries_[category_];
    if(list.empty()) return true;
    if(key==SDL_SCANCODE_UP) row_=(row_+list.size()-1)%list.size();
    if(key==SDL_SCANCODE_DOWN) row_=(row_+1)%list.size();
    if(key==SDL_SCANCODE_RETURN) {
        auto c=list[row_].contents;
        if(category_==Levels) { travel_=list[row_].travel; notice_="DESTINO SOLICITADO"; }
        if(category_==Enemies) enemies_=!enemies_;
        if(category_==Weapons || category_==Supplies || category_==Cards) {
            const auto result=category_==Weapons?inventory.exchangeWeapon(c):inventory.takeSupply(c);
            notice_=result==player::Transfer::Capacity?"INVENTARIO LLENO":"TRANSFERIDO";
            if(category_==Cards && result==player::Transfer::Capacity) { replacement_=c; slot_=0; }
        }
    }
    return true;
}
std::optional<ItemSession::Travel> DebugMenu::takeTravel() { return std::exchange(travel_,{}); }
bool DebugMenu::draw(SDL_Renderer* renderer, unsigned zone, bool simplifiedNames) {
    refresh(zone);
    if(!open_) return true;
    int w,h;
    if (!SDL_GetRenderOutputSize(renderer,&w,&h)) return false;
    return vortex::presentation::drawScaled(renderer,float(w)/800,float(h)/450,[&] {
        if (!SDL_SetRenderDrawColor(renderer, 12, 18, 26, 255) || !SDL_RenderFillRect(renderer, nullptr) ||
            !SDL_SetRenderDrawColor(renderer, 180, 210, 170, 255) ||
            !SDL_RenderDebugTextFormat(renderer, 16, 16, "DEBUG  NIVEL %u  ENEMIGOS %s", zone + 1,
                                       enemies_ ? "SI" : "NO"))
            return false;

        if (zone < levels_.size() && zone < interaction::original::codes.size()) {
            const auto code = verifiedCode(levels_[zone], zone);
            if (!SDL_RenderDebugTextFormat(renderer, 16, 28, "CLAVE TAQUILLA: %s",
                                           code.empty() ? "SIN VERIFICAR" : code.c_str()))
                return false;
        }
        constexpr const char* names[CategoryCount] = {
            "NIVELES", "ARMAS", "ENEMIGOS", "OBJETOS", "TARJETAS", "CLAVES"};
        for (unsigned c = 0; c < CategoryCount; ++c) {
            if (!SDL_RenderDebugTextFormat(renderer, 16 + float(c) * 130, 44, "%c%s",
                                           c == category_ ? '>' : ' ', names[c]))
                return false;
        }

        const auto& list = entries_[category_];
        constexpr std::size_t rowsPerPage = 19;
        const auto start = row_ / rowsPerPage * rowsPerPage;
        for (auto i = start; i < list.size() && i < start + rowsPerPage; ++i) {
            // Keep the raw identifiers available for diagnostics alongside the alias.
            const auto& entry = list[i];
            std::string alias;
            if (simplifiedNames && category_ == Cards) alias = campaign_names::card(entry.contents - 0x3000).row();
            if (simplifiedNames && entry.codeZone) alias = campaign_names::level(*entry.codeZone);
            if (!SDL_RenderDebugTextFormat(renderer, 24, 72 + float(i - start) * 16, "%c %s%s%s",
                                           i == row_ ? '>' : ' ', entry.label.c_str(),
                                           alias.empty() ? "" : "  ", alias.c_str()))
                return false;
        }
        if (list.empty() && !SDL_RenderDebugText(renderer, 24, 72, "SIN ENTRADAS ORIGINALES")) return false;
        if (!SDL_RenderDebugText(renderer, 16, 388, notice_.c_str())) return false;
        if (replacement_) {
            if (simplifiedNames) {
                const auto current = campaign_names::card(cards_[slot_]).row();
                const auto incoming = campaign_names::card(*replacement_ - 0x3000).row();
                if (!SDL_RenderDebugTextFormat(renderer, 16, 406, "CAMBIAR %u: %s POR %s",
                                               slot_ + 1, current.c_str(), incoming.c_str())) return false;
            } else if (!SDL_RenderDebugTextFormat(renderer, 16, 406, "CAMBIAR %u: %s POR %s (ARRIBA/ABAJO, ENTER, ESC)",
                                           slot_ + 1, interaction::cardName(cards_[slot_]).c_str(),
                                           interaction::cardName(*replacement_ - 0x3000).c_str()))
                return false;
        } else if (!SDL_RenderDebugText(renderer, 16, 406,
                                        "FLECHAS: CATEGORIA/FILA  ENTER: APLICAR  F8/ESC: CERRAR")) {
            return false;
        }
        return SDL_RenderDebugTextFormat(renderer, 16, 428, "FILA %zu/%zu - S/P: SECTOR/PARED (BASE 0)",
                                         list.empty() ? 0 : row_ + 1, list.size());
    });
}

#ifdef EXTREMIS_DEBUG_MENU
bool DebugMenu::open() const
{
    return open_;
}

bool DebugMenu::enemiesEnabled() const
{
    return enemies_;
}
#endif
