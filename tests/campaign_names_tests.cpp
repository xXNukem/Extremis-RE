#include "test_check.h"
#include "extremis/resources/game_lab.h"
#include "extremis/ui/campaign_names.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/original_interactions.h"
#include "extremis/ui/original_map.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/world/original_travel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using extremis_test::check;
using localization::Language;
using Numbers = std::set<unsigned>;

// Expand the numbers actually displayed. Compare them to the destination or
// reader records, including holes such as the missing level 20 for C006.
Numbers numbers(const std::string& text)
{
    std::istringstream input(text);
    Numbers result;
    unsigned first = 0;
    while (input >> first) {
        unsigned last = first;
        if (input.peek() == '-') {
            input.get();
            input >> last;
        }
        check(first && last >= first && last <= 30, "Invalid level or panel range");
        for (auto i = first; i <= last; ++i) result.insert(i);
        if (input.get() != ',') break;
    }
    return result;
}

void labels()
{
    using namespace interaction::original;
    constexpr std::array<std::string_view,30> originalZones{{
        "C200","B101","A002","B103","C204","D305","E406","C207","B108","A009",
        "C210","B111","A012","B113","C214","D315","E416","D317","F518","H719",
        "G620","H721","I822","G623","H724","H725","F526","I827","F528","G629"}};
    for (auto language : {Language::Spanish, Language::English, Language::French}) {
        const localization::ScopedLanguage locale(language);
        const std::string prefix = language == Language::English ? "LEVEL " :
                                   language == Language::Spanish ? "NIVEL " : "NIVEAU ";
        for (unsigned zone = 0; zone < originalZones.size(); ++zone) {
            check(original_map::zoneCode(zone) == originalZones[zone] &&
                  campaign_names::level(zone) == prefix + std::to_string(zone + 1), "Zone mapping changed");
        }
        check(campaign_names::level(30).empty(), "Unknown level invented");
        std::set<std::string> unique;
        for (int base : {0, 0x1000, 0x2000}) {
            const int count = base == 0 ? 9 : base == 0x1000 ? 14 : 5;
            for (int i = 1; i <= count; ++i) {
                const auto label = campaign_names::card(base + i);
                check(!label.primary.empty() && unique.insert(label.row()).second, "Ambiguous or missing card");
                check(localization::letters(label.primary, 4).width() <= 100 &&
                      localization::letters(label.secondary, 4).width() <= 100, "Card clipped in locker");
                for (auto action : {"names.use", "names.swap"}) {
                    const auto text = std::string(localization::byId(action, language)) + " " + label.row();
                    check(localization::letters(text, 4).width() <= 176, "Action clipped in card pocket");
                }
            }
            check(campaign_names::card(base + count + 1).row().empty(), "Unknown card given a stock role");
        }
        for (unsigned id = 1; id <= 9; ++id) {
            Numbers destinations;
            for (const auto& lift : lifts) for (const auto& from : lift.routes) {
                if (!from.exists) continue;
                for (const auto& to : lift.routes) {
                    if (to.zone != from.zone && admitted(to, id, from.zone, from.sector))
                        destinations.insert(to.zone + 1);
                }
            }
            const auto card = campaign_names::card(int(id));
            if (id == 9) {
                check(destinations.size() == 30 && card.primary == localization::byId("names.master", language),
                      "Master card or return routes missing");
            } else {
                check(numbers(card.secondary.substr(card.secondary.find(' ') + 1)) == destinations,
                      "Lift alias differs from actual permission checks");
            }
        }
    }
    check(campaign_names::card(0x2005).row() == "Shuttle L22-23", "Boarding card confused with security");
    check(campaign_names::card(0x1006).row() == "Door 11 L19 / Terminals L18-19,21", "Wrong C006 readers");
}

void stockReaders(const std::filesystem::path& path)
{
    std::set<int> cards;
    std::map<int, Numbers> terminals, securities;
    unsigned doors = 0;
    for (unsigned zone = 0; zone < 30; ++zone) {
        const auto level = game_lab::loadLevel(path, zone).level;
        for (const auto& sector : level.sectors) for (const auto& wall : sector.walls) {
            const int high = wall.extra >> 8, low = wall.extra & 255;
            if (wall.type == 0x3205 && wall.extra >= 0x3000 && wall.extra < 0x6000)
                cards.insert(wall.extra - 0x3000);
            if (wall.type == 0x3308) {
                const auto card = campaign_names::card(0x1000 + high);
                check(card.primary == "Door " + std::to_string(low) + " L" + std::to_string(zone + 1),
                      "Door alias differs from LAB connection or location");
                ++doors;
            } else if (wall.type == 0x3508) terminals[0x1000 + low].insert(zone + 1);
            else if (wall.type == 0x3422) {
                check(zone == 21, "Security outside level 22");
                securities[0x2000 + high].insert(low);
            }
        }
    }
    check(cards.size() == 28 && doors == 14 && securities.size() == 4, "Stock campaign inventory incomplete");
    for (int packed : cards) {
        const auto label = campaign_names::card(packed);
        check(!label.primary.empty(), "Unidentified card in supply cabinet");
        if (packed >= 0x1000 && packed < 0x2000) {
            const auto& text = label.secondary;
            const auto locations = text.empty() ? Numbers{} : numbers(text.substr(text.find(" L") + 2));
            check(locations == terminals[packed], "Wrong code reader locations");
        } else if (packed >= 0x2000 && packed != 0x2005) {
            check(label.primary.find(" L22") != std::string::npos &&
                  numbers(label.primary.substr(9)) == securities.at(packed), "Wrong security panel group");
        }
    }
}

void panels(const std::filesystem::path& directory)
{
    bool simplified = false;
    interaction::Renderer renderer(interaction::load(directory));
    renderer.setSimplifiedNamesPreference(&simplified);
    using interaction::Screen;
    interaction::State state;
    state.cards = {8, 0x1006, 0x2005};
    state.contents = 0x4006;
    state.elevatorZone = 18;
    state.zoneName = "F518";
    state.elevatorIndex = 17;
    state.useSelection = 8;
    const auto draw = [&](bool enabled) {
        simplified = enabled;
        std::vector<std::uint32_t> frame(64000);
        check(renderer.draw(frame, state), "Panel render failed");
        return frame;
    };
    for (auto language : {Language::English, Language::Spanish, Language::French}) {
        const localization::ScopedLanguage locale(language);
        for (const auto screen : {Screen::Cards, Screen::Inventory, Screen::Supply, Screen::Elevator,
                                  Screen::Plan, Screen::Code, Screen::Codes}) {
            state.screen = screen;
            state.selection = screen == Screen::Inventory ? 3 : 0;
            state.replacing = screen == Screen::Cards;
            state.notice.clear();
            if (screen == Screen::Codes) {
                state.codeZone = 12;
                state.notice = "CODE ZONE A012  ABFEKI";
            }
            const auto original = draw(false);
            check(draw(true) != original && draw(false) == original, "Stale or missing panel alias after toggle");
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    try {
        labels();
        if (argc == 2) {
            const std::filesystem::path directory(argv[1]);
            stockReaders(directory.parent_path() / "GAME.LAB");
            panels(directory);
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
