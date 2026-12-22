#include "panel_fixture.h"
#include "test_check.h"

#include "extremis/gameplay/items/level_items.h"
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/gameplay/player/player_vitals.h"
#include "extremis/gameplay/player/survival_session.h"
#include "extremis/resources/game_lab.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using extremis_test::check;
using player::BatteryMode;
using player::Inventory;
using player::Transfer;
using player::Vitals;
constexpr std::uint16_t empty = 0xffff;
constexpr int ticks = Vitals::ticksPerSecond;
constexpr unsigned firstSeed = 0x45585400;
constexpr unsigned campaignCount = 512;
constexpr unsigned stepsPerCampaign = 640;

void roundTrip(bool battery, int charge)
{
    game_lab::Level level{};
    level.sectors.push_back(extremis_test::panelSector(0x3200, battery ? 900 : 0x1708));
    items::World world(level);
    Inventory inventory;
    const int bottle = battery ? 72001 : charge;
    const int cell = battery ? charge : 71999;
    inventory.startWith({{-1, -1, -1}, {-1, -1}, -1, bottle, cell, 0, 500});
    if (charge > 0) {
        check(world.take(0, inventory) == Transfer::Capacity, "Unconfirmed charged exchange");
    }
    check(world.take(0, inventory, true) == Transfer::Exchanged, "Confirmed exchange refused");
    const auto& panel = world.panels().at(0);
    check(panel.contents == (battery ? 0 : 0x1000) + charge / ticks &&
              panel.remainder == unsigned(charge % ticks),
          "Packed charge or remainder changed");
    world.storePanelContents(level);
    items::World returned(level);
    check(returned.take(0, inventory, true) == Transfer::Exchanged, "Recovery refused");
    check(inventory.oxygenReserve() == bottle && inventory.batteryCharge() == cell, "Lost charge on return");
}

void invalidAmounts()
{
    Inventory inventory;
    inventory.startWith({{-1, -1, -1}, {-1, -1}, -1, Vitals::maximumOxygen + 1, 71999, 0, 500});
    Vitals vitals;
    check(!inventory.useOxygen(vitals) && inventory.oxygenReserve() == Vitals::maximumOxygen + 1,
          "Overfull reserve silently clamped during use");
    std::uint16_t cell = 900;
    check(inventory.takeSupply(cell, true) == Transfer::Unsupported && cell == 900 &&
              inventory.batteryCharge() == 71999,
          "Word-only API lost battery remainder");
    Inventory other;
    check(other.offers(false, 0x1708, 1).at(0).result == Transfer::Unsupported &&
              other.offers(false, 0, ticks).at(0).result == Transfer::Unsupported &&
              other.offers(false, 0x2064, 1).at(0).result == Transfer::Unsupported &&
              other.offers(true, 0x1064, 1).at(0).result == Transfer::Unsupported,
          "Out-of-range or unrelated remainder accepted");
}

void emptyBattery(BatteryMode mode)
{
    Inventory inventory;
    std::uint16_t cell = 900;
    inventory.takeSupply(cell);
    inventory.setBatteryMode(mode);
    game_lab::Level level{};
    level.sectors.push_back(extremis_test::panelSector(0x3200, 0));
    items::World world(level);
    const auto before = world.offers(0, inventory).at(0);
    inventory.updateBattery(1);
    check(world.commit(0, inventory, before) == Transfer::Unsupported && inventory.batteryMode() == mode &&
              inventory.batteryCharge() == 143999 && world.panels()[0].contents == 0,
          "Accepted stale charge");
    check(world.take(0, inventory, true) == Transfer::Exchanged &&
              inventory.batteryMode() == BatteryMode::Off && inventory.batteryCharge() == 0,
          "Equipment still active with empty battery");
    check(world.take(0, inventory) == Transfer::Exchanged && inventory.batteryCharge() == 143999 &&
              inventory.batteryMode() == BatteryMode::Off,
          "Stale mode or lost charge on recovery");
}

void hiddenWeapons()
{
    Inventory inventory;
    inventory.setMultipleWeaponSlots(true);
    std::uint16_t gun = 0x1064;
    inventory.exchangeWeapon(gun);
    inventory.setMultipleWeaponSlots(false);
    gun = 0;
    check(inventory.exchangeWeapon(gun) != Transfer::Exchanged && gun == 0 && inventory.weapon() == 1 &&
              inventory.weaponSlotAmmunition(0) == 500,
          "Classic exchange overwrote the hidden copy of the incoming weapon");
    gun = 0x2000;
    check(inventory.exchangeWeapon(gun) == Transfer::Exchanged && gun == 0x1064, "Classic exchange failed");
    inventory.setMultipleWeaponSlots(true);
    check(inventory.selectWeapon(0) && inventory.ammunition() == 500,
          "Classic exchange destroyed another weapon");
}

void returnInjectors(const Inventory::Loadout& loadout)
{
    Inventory inventory;
    inventory.startWith(loadout);
    game_lab::Level level{};
    level.sectors.push_back(extremis_test::panelSector(0x3200, empty));
    items::World world(level);
    std::array<bool, 2> offered{};
    for (const auto& offer : world.offers(0, inventory)) {
        inventory.startWith(loadout);
        auto remaining = loadout.injectors;
        const auto charge = std::exchange(remaining.at(offer.slot), -1);
        check(charge >= 0 && !offered.at(offer.slot) && offer.outgoing == 0x2000 + charge &&
                  world.commit(0, inventory, offer) == Transfer::Deposited &&
                  inventory.injectors() == remaining,
              "Deposit failed or removed wrong injector");
        offered.at(offer.slot) = true;
        // A charged pickup can return another empty injector. Collect it into the free slot.
        if (world.take(0, inventory) == Transfer::Exchanged) world.take(0, inventory);
        auto before = loadout.injectors;
        auto after = inventory.injectors();
        std::sort(before.begin(), before.end());
        std::sort(after.begin(), after.end());
        check(before == after && world.panels()[0].contents == empty, "Injector lost on recovery");
    }
    for (unsigned i = 0; i < offered.size(); ++i)
        check(offered[i] == (loadout.injectors[i] >= 0), "Physical injector missing from deposit choices");
}

void injectorPair(int first, int second)
{
    const Inventory::Loadout loadout{{-1, -1, -1}, {first, second}, -1, -1, -1, 0, 500};
    returnInjectors(loadout);
    for (const int damage : {0, 1, Vitals::maximumHealth}) {
        for (int action = -1; action <= 2; ++action) {
            Inventory inventory;
            inventory.startWith(loadout);
            Vitals vitals;
            vitals.applyDamage(damage);
            auto after = loadout.injectors;
            const unsigned slot = action < 0 ? unsigned(first <= 0) : unsigned(action);
            const bool allowed = damage == 1 && slot < 2 && after[slot] > 0;
            if (allowed) after[slot] = 0;
            const bool used =
                action < 0 ? inventory.useInjector(vitals) : inventory.useInjector(vitals, unsigned(action));
            check(used == allowed && inventory.injectors() == after &&
                      vitals.health() == Vitals::maximumHealth - (allowed ? 0 : damage),
                  "Wrong dose, wrong slot or invalid heal");
        }
    }

    // The first depleted container precedes a later free slot for a charged pickup.
    // A discarded empty injector may only be recovered into a genuinely free slot.
    for (const int charge : {0, 1, 100, 4095}) {
        auto after = loadout.injectors;
        const auto slot = std::find_if(after.begin(), after.end(),
                                       [charge](int held) { return held < 0 || (held == 0 && charge > 0); });
        auto expected = Transfer::Capacity;
        auto word = std::uint16_t(0x2000 | charge);
        auto returned = word;
        if (slot != after.end()) {
            expected = *slot < 0 ? Transfer::Taken : Transfer::Exchanged;
            returned = *slot < 0 ? 0xffff : 0x2000;
            *slot = charge;
        }
        Inventory inventory;
        inventory.startWith(loadout);
        check(inventory.takeSupply(word) == expected && word == returned && inventory.injectors() == after,
              "Injector transfer changed the wrong slot or returned the wrong container");
    }
}

struct Cabinet {
    bool weapon;
    std::uint16_t word;
    unsigned remainder = 0;
};

// Start with the CARTOON0 loadout. Keep exact amounts in each physical slot.
// Verify both ends of a proposed transfer against this independent state.
struct Model {
    std::array<int, 3> cards{4, 0x1003, -1};
    std::array<int, 2> injectors{100, 100};
    std::array<int, 6> ammo{-1, -1, -1, 350, -1, -1};
    int mine = -1;
    int battery = 50400;
    BatteryMode mode = BatteryMode::Off;
    int reserve = Vitals::maximumOxygen;
    int oxygen = 72000;
    int health = 900;
    unsigned weapon = 3;
    bool multi = false;

    void verify(SurvivalSession& session) const
    {
        const auto& inv = session.inventory();
        check(inv.cards() == cards && inv.injectors() == injectors && inv.mine() == mine &&
                  inv.oxygenReserve() == reserve && inv.batteryCharge() == battery &&
                  inv.batteryMode() == mode,
              "Supply quantity, identity or equipment mode mismatch");
        check(weapon < ammo.size() && ammo[weapon] >= 0 && inv.weapon() == weapon &&
                  inv.ammunition() == ammo[weapon] && inv.multipleWeaponSlots() == multi,
              "Equipped weapon or ammunition mismatch");
        for (unsigned i = 0; i < ammo.size(); ++i)
            check(ammo[i] >= -1 && ammo[i] <= 0xfff && inv.weaponSlotAmmunition(i) == ammo[i],
                  "A weapon slot gained or lost rounds");
        const auto hud = session.hudState();
        const auto occupied = [](const auto& slots) {
            return unsigned(std::count_if(slots.begin(), slots.end(), [](int value) { return value >= 0; }));
        };
        check(session.alive() && session.vitals().oxygen() == oxygen && session.vitals().health() == health &&
                  hud.health == health && hud.oxygen == oxygen && hud.oxygenBottle == (reserve >= 0) &&
                  hud.weapon == weapon && hud.ammunition == ammo[weapon] && hud.batteryCharge == battery &&
                  hud.batteryInUse == (mode != BatteryMode::Off) && hud.injectors == occupied(injectors) &&
                  hud.cards == occupied(cards) && hud.hasBomb == (mine >= 0),
              "Vitals or HUD no longer describe the loadout");
    }

    void transfer(const player::Offer& offer)
    {
        const auto in = offer.incoming, out = offer.outgoing;
        check((in != empty || out != empty) && (in == empty) == (offer.result == Transfer::Deposited) &&
                  (out == empty) == (offer.result == Transfer::Taken),
              "Inconsistent preview");
        const unsigned from = in >> 12, to = out >> 12;
        if (offer.weapon) {
            if (out != empty) {
                if (in == empty) {
                    check(multi && to != weapon, "Deposited equipped weapon");
                } else {
                    check(to == (multi ? from : weapon), "Wrong returned weapon");
                }
                check(offer.slot == to && ammo.at(to) == (out & 0xfff), "Wrong returned ammunition");
                ammo.at(to) = -1;
            }
            if (in != empty) {
                check(ammo.at(from) == -1 && (multi || out != empty), "Lost weapon or free classic pickup");
                weapon = from;
                ammo.at(from) = in & 0xfff;
            }
            return;
        }

        const unsigned kind = in == empty ? to : from;
        if (kind >= 3 && kind <= 5) {
            auto& card = cards.at(offer.slot);
            check((out == empty && card == -1) || (card >= 0 && out == 0x3000 + card), "Wrong outgoing card");
            card = in == empty ? -1 : in - 0x3000;
            return;
        }
        check((in == empty || from == kind) && (out == empty || to == kind), "Cross-family exchange");
        const auto decode = [kind](std::uint16_t word, unsigned remainder) {
            if (word == empty) return -1;
            const int amount = word & 0xfff;
            return kind < 2 ? amount * ticks + int(remainder) : amount;
        };
        const int received = decode(in, offer.incomingRemainder);
        const int returned = decode(out, offer.outgoingRemainder);
        const auto move = [&](int& slot) {
            check(std::exchange(slot, received) == returned,
                  "Returned quantity differs from carried quantity");
        };
        switch (kind) {
        case 0:
            move(battery);
            break;
        case 1:
            move(reserve);
            break;
        case 2:
            move(injectors.at(offer.slot));
            break;
        case 6:
            move(mine);
            break;
        default:
            check(false, "Unsupported supply");
        }
        if (battery <= 0) mode = BatteryMode::Off;
    }
};

struct Coverage {
    std::array<unsigned, 8> moved{}; // Supply families 0..6, then weapons.
    unsigned transfers = 0, deposits = 0, cancelled = 0, rejected = 0, revisits = 0;
};

void visit(items::World& world, Inventory& inventory, Model& model, std::vector<Cabinet>& cabinets,
           std::mt19937& random, Coverage& coverage)
{
    const auto index = random() % cabinets.size();
    auto& cabinet = cabinets[index];
    const auto offers = world.offers(index, inventory);
    if (offers.empty()) {
        const auto result = world.take(index, inventory, true);
        check(result == Transfer::Empty && cabinet.word == empty, "Missing cabinet offer");
        ++coverage.rejected;
        return;
    }
    auto offer = offers[random() % offers.size()];
    check(offer.weapon == cabinet.weapon && offer.incoming == cabinet.word &&
              offer.incomingRemainder == cabinet.remainder,
          "Preview disagrees with cabinet");
    const bool valid = offer.result == Transfer::Taken || offer.result == Transfer::Exchanged ||
                       offer.result == Transfer::Deposited;
    auto expected = model;
    if (valid) expected.transfer(offer);
    const auto decision = random() % 12;
    if (decision == 0) {
        ++coverage.cancelled;
        return;
    }
    if (decision == 1) {
        offer.incomingRemainder += ticks;
        check(world.commit(index, inventory, offer) == Transfer::Unsupported, "Forged offer accepted");
        ++coverage.rejected;
        return;
    }

    const auto result = world.commit(index, inventory, offer);
    if (!valid) {
        check(result == offer.result || result == Transfer::Unsupported, "Rejected offer committed");
        ++coverage.rejected;
        return;
    }
    check(result == offer.result, "Preview and transaction disagree");
    model = expected;
    cabinet.word = offer.outgoing;
    cabinet.remainder = offer.outgoingRemainder;
    const auto word = result == Transfer::Deposited ? offer.outgoing : offer.incoming;
    ++coverage.moved.at(cabinet.weapon ? 7 : word >> 12);
    ++coverage.transfers;
    if (result == Transfer::Deposited) ++coverage.deposits;
}

void gameplay(SurvivalSession& session, Model& model, std::mt19937& random, unsigned action)
{
    auto& inventory = session.inventory();
    auto& vitals = session.vitals();
    switch (action) {
    case 0: {
        const int elapsed = std::min(int(random() % 1000), model.oxygen - 1);
        vitals.update(double(elapsed) / ticks, true);
        model.oxygen -= elapsed;
        const auto drain = std::uint16_t(random());
        inventory.updateBattery(drain);
        if (model.mode != BatteryMode::Off) {
            model.battery = std::max(0, model.battery - drain);
            if (model.battery == 0) model.mode = BatteryMode::Off;
        }
        break;
    }
    case 1: {
        const auto requested = static_cast<BatteryMode>(random() % 3);
        const bool valid = model.battery > 0 || requested == BatteryMode::Off;
        check(inventory.setBatteryMode(requested) == valid, "Invalid battery activation");
        if (valid) model.mode = requested;
        break;
    }
    case 2:
        vitals.applyDamage(1);
        --model.health;
        break;
    case 3: {
        const unsigned choice = random() % 3;
        const unsigned index = choice == 2 ? unsigned(model.injectors[0] <= 0) : choice;
        const bool valid = model.health < Vitals::maximumHealth && model.injectors[index] > 0;
        const bool used = choice == 2 ? inventory.useInjector(vitals) : inventory.useInjector(vitals, choice);
        check(used == valid, "Wrong injector decision");
        if (valid) {
            model.health = Vitals::maximumHealth;
            model.injectors[index] = 0;
        }
        break;
    }
    case 4: {
        const bool valid = model.reserve > model.oxygen;
        check(inventory.useOxygen(vitals) == valid, "Wrong oxygen decision");
        if (valid) std::swap(model.oxygen, model.reserve);
        break;
    }
    case 5:
        check(inventory.useMine() == (model.mine >= 0), "Wrong bomb decision");
        model.mine = -1;
        break;
    case 6: {
        const unsigned slot = random() % 7;
        const bool valid =
            model.multi && slot != model.weapon && slot < model.ammo.size() && model.ammo[slot] >= 0;
        check(inventory.selectWeapon(slot) == valid, "Invalid weapon switch");
        if (valid) model.weapon = slot;
        break;
    }
    case 7:
        model.multi = !model.multi;
        inventory.setMultipleWeaponSlots(model.multi);
        break;
    case 8: {
        auto& rounds = model.ammo[model.weapon];
        check(inventory.consumeShot() == (rounds > 0), "Shot without ammunition");
        if (rounds > 0) --rounds;
        break;
    }
    }
}

void campaign(unsigned seed, Coverage& coverage)
{
    std::mt19937 random(seed);
    Model model;
    SurvivalSession session;
    session.inventory().startWith({model.cards, model.injectors, model.mine, model.reserve, model.battery,
                                   model.weapon, model.ammo[model.weapon]});
    session.vitals().startWith(model.health, model.oxygen);

    game_lab::Level level{};
    auto& sector = level.sectors.emplace_back();
    sector.vertices = {{100, 200}, {100, 0}};
    std::vector<Cabinet> cabinets;
    const auto add = [&](std::uint16_t type, std::initializer_list<std::uint16_t> contents) {
        for (auto word : contents) {
            sector.walls.push_back({0, 1, type, word});
            cabinets.push_back({type == 0x3100, word});
        }
    };
    add(0x3200, {0, 900, 0x1000, 0x1708, 0x1001, 0x2000, 0x2064, 0x2064, 0x3001, 0x3004, 0x4003, 0x5002,
                 0x6064, 0x6064, empty, empty});
    add(0x3100, {0x0fff, 0x1000, 0x2001, 0x3064, 0x4096, 0x51f4, 0x5001, empty});
    items::World world(level);
    model.verify(session);
    for (unsigned step = 0; step < stepsPerCampaign; ++step) {
        try {
            const unsigned action = random() % 32;
            if (action < 9) {
                gameplay(session, model, random, action);
            } else if (action == 9) {
                world.storePanelContents(level);
                world = items::World(level);
                ++coverage.revisits;
            } else {
                visit(world, session.inventory(), model, cabinets, random, coverage);
            }

            model.verify(session);
            check(world.panels().size() == cabinets.size(), "Changed panel count");
            for (std::size_t i = 0; i < cabinets.size(); ++i) {
                const auto& panel = world.panels()[i];
                const bool timed = !panel.weapon && panel.contents < 0x2000;
                check(panel.weapon == cabinets[i].weapon && panel.contents == cabinets[i].word &&
                          panel.remainder == cabinets[i].remainder && panel.remainder < ticks &&
                          (timed || !panel.remainder),
                      "Cabinet changed, overflowed or acquired an invalid remainder");
            }
        } catch (const std::exception&) {
            std::cerr << "Seed " << seed << " step " << step << " ";
            throw;
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--all-injectors") {
            unsigned pairs = 0;
            for (int first = -1; first <= 0xfff; ++first) {
                for (int second = -1; second <= 0xfff; ++second) {
                    injectorPair(first, second);
                    ++pairs;
                }
            }
            std::cout << pairs << " ordered injector pairs passed\n";
            return 0;
        }
        check(argc == 1, "Usage: inventory_properties [--all-injectors]");
        for (const int charge : {0, 1, 159, 160, 161, 71999, 72001, 143999, 144000, 287999, 288000}) {
            roundTrip(false, charge);
            roundTrip(true, charge);
        }
        roundTrip(true, 4096 * ticks - 1);
        invalidAmounts();
        emptyBattery(BatteryMode::Radar);
        emptyBattery(BatteryMode::Optics);
        hiddenWeapons();
        for (int first : {-1, 0, 1, 100, 4095}) {
            for (int second : {-1, 0, 1, 100, 4095})
                injectorPair(first, second);
        }

        Coverage coverage;
        for (unsigned n = 0; n < campaignCount; ++n)
            campaign(firstSeed + n, coverage);
        std::cout << campaignCount * stepsPerCampaign << " actions, " << coverage.transfers
                  << " transfers including " << coverage.deposits << " deposits, " << coverage.cancelled
                  << " cancelled, " << coverage.rejected << " rejected, " << coverage.revisits
                  << " revisits. Transfers by family (0-6, weapons)";
        for (auto count : coverage.moved)
            std::cout << ' ' << count;
        std::cout << '\n';
        check(coverage.transfers >= 100000 &&
                  *std::min_element(coverage.moved.begin(), coverage.moved.end()) > 0,
              "Insufficient transfer coverage");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
