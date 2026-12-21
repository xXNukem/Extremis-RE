#pragma once
#ifdef EXTREMIS_DEBUG_MENU
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>
#include "app/session/item_session.h"
#include <SDL3/SDL.h>
#include <array>
#include <string>
class DebugMenu {
public:
    void load(const std::filesystem::path& lab);
    bool event(const SDL_Event& event, player::Inventory& inventory, unsigned zone);
    bool draw(SDL_Renderer* renderer, unsigned zone, bool simplifiedNames = false);
    bool open() const;
    bool enemiesEnabled() const;
    std::optional<ItemSession::Travel> takeTravel();
private:
    friend struct DebugMenuChecks;
    enum Category : unsigned { Levels, Weapons, Enemies, Supplies, Cards, Codes, CategoryCount };
    struct Entry {
        std::string label;
        std::uint16_t contents = 0;
        std::optional<ItemSession::Travel> travel;
        std::optional<unsigned> codeZone = {};
    };
    std::array<std::vector<Entry>, CategoryCount> entries_;
    std::vector<game_lab::Level> levels_;
    void refresh(unsigned zone);
    bool open_=false, enemies_=true;
    unsigned category_=Levels, zone_=999, slot_=0;
    std::size_t row_=0;
    std::optional<std::uint16_t> replacement_;
    std::optional<ItemSession::Travel> travel_;
    std::string notice_;
    std::array<int,3> cards_{};
};
#endif
