#include "extremis/ui/campaign_names.h"

#include "extremis/ui/localization.h"
#include "extremis/world/original_travel.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace campaign_names {
namespace {

std::string label(std::string_view id)
{
    return std::string(localization::byId(id, localization::current()));
}

// Stock GAME.LAB reader locations, indexed by C card minus one. These are
// display facts only. Readers use their own panel words to decide admission.
// Numbers here are one-based levels and original connection IDs. Zero ends a list.
using Levels = std::array<unsigned, 8>;
struct Readers {
    unsigned doorLevel;
    unsigned connection;
    Levels terminals;
};
constexpr std::array<Readers, 14> readers{{
    {1, 7, {1}}, {2, 3, {2,3,4,5}}, {5, 1, {6,7,8,9,10,11,12,13}},
    {13, 30, {14,15}}, {16, 12, {16,17}}, {19, 11, {18,19,21}},
    {21, 19, {}}, {21, 6, {}}, {22, 17, {}}, {22, 10, {}},
    {22, 43, {23}}, {25, 11, {24}}, {23, 18, {25,26}}, {28, 21, {27,28}}
}};

std::string ranges(const Levels& levels)
{
    std::string text;
    for (std::size_t i = 0; i < levels.size() && levels[i]; ++i) {
        if (i) text += ',';
        const auto first = levels[i];
        text += std::to_string(first);
        while (i + 1 < levels.size() && levels[i + 1] == levels[i] + 1) ++i;
        if (levels[i] != first) text += "-" + std::to_string(levels[i]);
    }
    return text;
}

CardLabel lift(unsigned id)
{
    const auto& permissions = interaction::original::permissions;
    if (id == permissions.size() + 1) return {label("names.master"), {}};
    if (!id || id > permissions.size()) return {};

    // Permission pairs are sorted by zone. Collapse separate cabins in the
    // same zone without counting the always-selectable current cabin.
    const auto& permission = permissions[id - 1];
    Levels levels{};
    std::size_t count = 0;
    for (unsigned i = 0; i < permission.count; ++i) {
        const unsigned destination = permission.destinations[i].zone + 1;
        if (!count || levels[count - 1] != destination) levels[count++] = destination;
    }
    return {label("names.lift"), label("names.levels") + " " + ranges(levels)};
}

} // namespace

std::string level(unsigned zone)
{
    if (zone >= interaction::original::codes.size()) return {};
    return label("names.level") + " " + std::to_string(zone + 1);
}

std::string CardLabel::row() const
{
    return secondary.empty() ? primary : primary + " / " + secondary;
}

CardLabel card(int packed)
{
    if (packed < 0) return {};
    const unsigned id = unsigned(packed) & 0xfff;
    const unsigned family = unsigned(packed) >> 12;
    if (family == 0) return lift(id);
    const auto prefix = label("names.short_level");
    if (family == 1 && id && id <= readers.size()) {
        const auto& access = readers[id - 1];
        CardLabel result{label("names.door") + " " + std::to_string(access.connection) +
                         " " + prefix + std::to_string(access.doorLevel), {}};
        if (access.terminals[0]) {
            result.secondary = label(access.terminals[1] ? "names.terminals" : "names.terminal") +
                               " " + prefix + ranges(access.terminals);
        }
        return result;
    }
    // Only the first four N cards operate the four groups of securities.
    if (packed == 0x2005) return {label("names.shuttle") + " " + prefix + "22-23", {}};
    if (family == 2 && id >= 1 && id <= 4) {
        const unsigned last = id * 4;
        return {label("names.security") + " " + std::to_string(last - 3) + "-" +
                std::to_string(last) + " " + prefix + "22", {}};
    }
    return {};
}

} // namespace campaign_names
