#include "test_sdl.h"
#include "app/diagnostics/debug_menu.h"
#include "extremis/world/original_travel.h"

#include <vortex/platform/sdl_presentation.h>

#include <cstdint>
#include <exception>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

struct DebugMenuChecks {
    static void require(bool value) { if(!value) throw std::runtime_error("Debug menu check failed"); }
    static void run(const char* path) {
        DebugMenu menu; menu.load(path);
        require(menu.levels_.size()==30);
        const auto arrivals = menu.entries_[0].size();
        menu.load(path);
        require(menu.levels_.size() == 30 && menu.entries_[0].size() == arrivals);
        std::set<unsigned> zones,weapons;
        for(const auto& entry:menu.entries_[0]) zones.insert(entry.travel->zone);
        for(const auto& entry:menu.entries_[1]) weapons.insert(entry.contents>>12);
        require(zones.size()==30 && weapons.size()==6);
        player::Inventory inventory;
        const auto key = [&](SDL_Scancode code) {
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.scancode = code;
            menu.event(event, inventory, menu.zone_ == 999 ? 0 : menu.zone_);
        };
        key(SDL_SCANCODE_TAB); require(!menu.open()); // Tab belongs to the map.
        key(SDL_SCANCODE_F8); require(menu.open());
        key(SDL_SCANCODE_TAB); require(menu.open()); // Tab does not close Debug.
        for(unsigned i=0;i<menu.entries_[0].size();++i) {
            menu.row_=i; key(SDL_SCANCODE_RETURN);
            auto travel=menu.takeTravel(); require(travel.has_value() && !travel->elevator);
            const auto& expected=*menu.entries_[0][i].travel;
            require(travel->zone==expected.zone && travel->arrival.sector==expected.arrival.sector);
        }
        unsigned codes=0, pending=0;
        for(unsigned z=0;z<30;++z) {
            menu.refresh(z);
            for(const auto& e:menu.entries_[5]) { ++codes; pending+=e.label.find("PENDIENTE")!=std::string::npos; }
            require(interaction::codeChecksum(interaction::original::codes[z].letters)==menu.levels_[z].accessCode);
        }
        menu.refresh(0); require(!menu.entries_[4].empty());
        for(std::uint16_t c: {0x3001,0x4001,0x5001}) inventory.takeSupply(c);
        const auto before=inventory.cards();
        menu.category_=4; menu.row_=0; key(SDL_SCANCODE_RETURN); require(menu.replacement_.has_value());
        key(SDL_SCANCODE_DOWN); key(SDL_SCANCODE_RETURN);
        require(!menu.replacement_ && inventory.cards()[0]==before[0] && inventory.cards()[2]==before[2]);
        require(inventory.cards()[1]==menu.entries_[4][0].contents-0x3000);
        menu.category_=2; menu.row_=0; key(SDL_SCANCODE_RETURN); require(!menu.enemiesEnabled());
        key(SDL_SCANCODE_RETURN); require(menu.enemiesEnabled());
        {
            const extremis_test::SdlSession video(SDL_INIT_VIDEO, "Debug menu check failed");
            vortex::presentation::Display display;
            require(display.openSurface(960, 600, SDL_PIXELFORMAT_RGBA8888));
            for (unsigned category = 0; category < 6; ++category) {
                menu.category_ = category;
                menu.row_ = 0;
                require(menu.draw(display.renderer(), 0));
                require(menu.draw(display.renderer(), 0, true));
            }
        }
        key(SDL_SCANCODE_F8); require(!menu.open());
        std::cout<<"30 levels, "<<menu.entries_[0].size()<<" arrivals, 6 weapons, "<<codes<<" code rows, "<<pending<<" pending; replacement and six category rendering OK\n";
    }
};
int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    try {
        DebugMenuChecks::run(argv[1]);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
