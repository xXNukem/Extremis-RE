#include "panel_fixture.h"
#include "test_check.h"

#include "app/session/item_session.h"
#include "extremis/audio/game_audio.h"
#include "extremis/gameplay/items/level_items.h"
#include "extremis/gameplay/player/continuation.h"
#include "extremis/gameplay/player/survival_session.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstdint>
#include <exception>
#include <iostream>

namespace {
using extremis_test::check;

struct Session {
    SurvivalSession player;
    ItemSession items;
    Camera camera{50,100,0};
    GameAudio audio;
    game_lab::Level level{};

    explicit Session(std::uint16_t contents, std::uint16_t type = 0x3205)
    {
        level.sectors.push_back(extremis_test::panelSector(type, contents));
        level.zoneIndex = 9;
        items.load(level);
    }

    void tick(bool active = true)
    {
        items.update(&camera, active, {}, player, audio, nullptr, 0.1, false, true);
    }

    void settle()
    {
        for (int i = 0; items.modal() && items.interfaceState()->phase != interaction::Phase::Ready; ++i) {
            check(i < 100, "Stalled transition");
            tick();
        }
    }

    void key(SDL_Scancode code)
    {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = 5;
        event.key.scancode = code;
        items.handleEvent(event, 5);
        tick();
        event.type = SDL_EVENT_KEY_UP;
        items.handleEvent(event, 5);
        settle();
    }

    void mouse(unsigned button, float x = 0, float y = 0)
    {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.windowID = 5;
        event.button.button = static_cast<Uint8>(button);
        event.button.x = x;
        event.button.y = y;
        items.handleEvent(event, 5, {int(x), int(y)});
        event.type = SDL_EVENT_MOUSE_BUTTON_UP;
        items.handleEvent(event, 5);
        tick();
        settle();
    }

    std::uint16_t stored()
    {
        items.storePanelContents(level);
        return level.sectors[0].walls[0].extra;
    }

    void returnTrip()
    {
        stored();
        auto other = level;
        ++other.zoneIndex;
        items.load(other);
        items.load(level);
    }
};

void oxygen()
{
    Session s(0x1708);
    const auto& start = *continuation::find("CARTOON0");
    auto& inventory = s.player.inventory();
    auto& vitals = s.player.vitals();
    inventory.startWith(start.inventory);
    vitals.startWith(start.health, start.oxygen);
    check(vitals.oxygen() == 72000 && inventory.oxygenReserve() == 288000, "Wrong template");
    s.key(SDL_SCANCODE_X);
    check(vitals.oxygen() == 288000 && inventory.oxygenReserve() == 72000, "X lost reserve");
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.items.modal() && s.items.interfaceState()->replacing && inventory.oxygenReserve() == 72000,
          "Missing oxygen exchange choice");
    s.key(SDL_SCANCODE_BACKSPACE);
    check(s.stored() == 0x1708 && inventory.oxygenReserve() == 72000, "Cancelled exchange committed");
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.stored() == 0x11c2 && inventory.oxygenReserve() == 288000 && vitals.oxygen() == 288000,
          "Full bottle did not replace quarter bottle");
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.items.modal() && s.items.interfaceState()->selection == 1, "Downgrade defaulted to yes");
    s.key(SDL_SCANCODE_LEFT);
    s.key(SDL_SCANCODE_E);
    s.returnTrip();
    check(s.stored() == 0x1708 && inventory.oxygenReserve() == 72000 && vitals.oxygen() == 288000,
          "Return trip changed oxygen");
}

void injectorInputs()
{
    for (int first : {-1, 0, 100}) for (int second : {-1, 0, 100}) {
        for (bool hurt : {false, true}) for (int action = 0; action < 4; ++action) {
            Session s(0x2064);
            auto& inventory = s.player.inventory();
            const std::array<int, 2> original{first, second};
            inventory.startWith({{-1,-1,-1},original,-1,-1,-1,0,500});
            if (hurt) s.player.vitals().applyDamage(1);
            const bool canUse = hurt && (first > 0 || second > 0);
            if (action == 0) {
                s.key(SDL_SCANCODE_Z);
            } else {
                s.key(SDL_SCANCODE_I);
                s.key(SDL_SCANCODE_DOWN);
                s.key(SDL_SCANCODE_DOWN);
                s.key(SDL_SCANCODE_E);
                check(s.items.interfaceState()->injectors == original &&
                      s.items.interfaceState()->inventoryUse == canUse,
                      "Injector menu and slot availability disagree");
                if (action == 3) {
                    s.mouse(SDL_BUTTON_RIGHT);
                } else if (canUse) {
                    if (action == 2 && first > 0 && second > 0) s.key(SDL_SCANCODE_DOWN);
                    s.key(SDL_SCANCODE_E);
                    check(s.items.interfaceState()->injectors == inventory.injectors(),
                          "Inventory retained stale injector image");
                }
            }
            const bool used = canUse && action != 3;
            auto expected = original;
            if (used) expected[first <= 0 || (action == 2 && second > 0) ? 1 : 0] = 0;
            check(inventory.injectors() == expected && s.player.vitals().health() ==
                  player::Vitals::maximumHealth - (hurt && !used), "Injector input consumed the wrong dose");
        }
    }
}

void emptyContainer()
{
    Session s(0x2000);
    s.player.inventory().startWith({{-1,-1,-1},{0,-1},-1,-1,-1,0,500});
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.stored() == 0xffff && s.player.inventory().injectors() == std::array<int,2>{0,0},
          "Empty injector exchanged with itself instead of filling the free slot");
}

void deposit()
{
    Session s(0xffff);
    s.player.inventory().startWith({{-1,-1,-1},{-1,-1},-1,72001,-1,0,500});
    s.key(SDL_SCANCODE_E);
    check(s.items.modal(), "Empty cabinet cannot accept a deposit");
    s.key(SDL_SCANCODE_LEFT);
    s.key(SDL_SCANCODE_E);
    check(s.stored() == 0x11c2 && s.player.inventory().oxygenReserve() == -1, "Deposit lost");
    s.returnTrip();
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.player.inventory().oxygenReserve() == 72001 && s.stored() == 0xffff, "Lost tick on recovery");
}

void pointer()
{
    Session s(0x2064);
    s.key(SDL_SCANCODE_E);
    s.mouse(SDL_BUTTON_RIGHT);
    check(!s.items.modal() && s.stored() == 0x2064, "Mouse cancel failed");
    s.key(SDL_SCANCODE_E);
    s.mouse(SDL_BUTTON_LEFT);
    check(s.items.modal() && s.stored() == 0x2064, "Click outside the panel confirmed a transfer");
    s.mouse(SDL_BUTTON_LEFT, 122, 102);
    check(!s.items.modal() && s.stored() == 0x2064, "Click on No confirmed a transfer");
    s.key(SDL_SCANCODE_E);
    s.mouse(SDL_BUTTON_LEFT, 92, 102);
    check(!s.items.modal() && s.stored() == 0xffff, "Mouse confirm failed");
    s.player.vitals().applyDamage(1);
    s.key(SDL_SCANCODE_I);
    s.mouse(SDL_BUTTON_LEFT, 155, 65);
    s.mouse(SDL_BUTTON_LEFT, 160, 162);
    check(s.items.modal() && s.player.inventory().injectors()[0] == 0, "Mouse missed dose entry");
}
void queuedNavigation()
{
    Session s(0x2064);
    s.key(SDL_SCANCODE_E);
    for (auto key : {SDL_SCANCODE_RIGHT, SDL_SCANCODE_E}) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = 5;
        event.key.scancode = key;
        s.items.handleEvent(event, 5);
    }
    s.tick();
    check(s.stored() == 0x2064 && s.player.inventory().injectors()[0] == -1, "Queued E ignored No");
}

void staleWeaponPanel()
{
    Session s(0x1064, 0x3104);
    s.player.inventory().setMultipleWeaponSlots(true);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.stored() == 0xffff, "Multi did not empty weapon locker");
    s.key(SDL_SCANCODE_E);
    check(s.items.modal(), "Cannot return a spare gun");
    s.player.inventory().setMultipleWeaponSlots(false);
    s.tick();
    check(!s.items.modal() && s.stored() == 0xffff && s.player.inventory().weaponSlotAmmunition(0) == 500,
          "Pause left stale weapon terms on screen");
}

void cardSlots()
{
    for (unsigned slot = 0; slot < 3; ++slot) {
        Session s(0x5005);
        auto& inventory = s.player.inventory();
        std::array<int, 3> cards{1, 0x1001, 1};
        inventory.startWith({cards,{-1,-1},-1,-1,-1,0,500});
        s.key(SDL_SCANCODE_E);
        s.key(SDL_SCANCODE_E);
        s.mouse(SDL_BUTTON_LEFT, 160, 181); // Exit
        check(!s.items.modal() && inventory.cards() == cards && s.stored() == 0x5005,
              "Card selection exit changed a card");
        s.key(SDL_SCANCODE_E);
        s.key(SDL_SCANCODE_E);
        s.mouse(SDL_BUTTON_LEFT, 160, float(150 + 11 * slot));
        const int returned = 0x3000 + cards[slot];
        cards[slot] = 0x2005;
        check(!s.items.modal() && inventory.cards() == cards && s.stored() == returned,
              "Replacement lost a repeated card or used the wrong physical slot");
        cards[slot] = -1;
        inventory.startWith({cards,{-1,-1},-1,-1,-1,0,500});
        std::uint16_t duplicate = 0x3001;
        cards[slot] = 1;
        check(inventory.takeSupply(duplicate) == player::Transfer::Taken &&
              duplicate == player::emptyPanel && inventory.cards() == cards,
              "Repeated card failed to fill a gap");
    }
}

void keepLiftAccess()
{
    game_lab::Level level{};
    level.zoneIndex = 1;
    level.sectors.resize(3);
    auto& sector = level.sectors[2];
    sector = extremis_test::panelSector(0x3205, 0x4002);
    sector.walls.insert(sector.walls.begin(), 25, {});
    for (int lift : {1, 9}) {
        items::World world(level);
        player::Inventory inventory;
        inventory.startWith({{lift,2,-1},{-1,-1},-1,-1,-1,0,500});
        check(world.take(0, inventory) == player::Transfer::Taken, "Missing C002");
        const auto card = inventory.offers(false, player::emptyPanel, 0).front();
        check(world.commit(0, inventory, card) != player::Transfer::Deposited &&
              inventory.cards()[0] == lift && world.panels()[0].contents == player::emptyPanel,
              "Lost last lift access before B101 connection 13");
        check(world.offers(0, inventory).front().result != player::Transfer::Deposited,
              "Offered last lift card");
        inventory.startWith({{lift,9,-1},{-1,-1},-1,-1,-1,0,500});
        check(world.commit(0, inventory, card) == player::Transfer::Deposited &&
              world.take(0, inventory) == player::Transfer::Taken && inventory.cards()[0] == lift,
              "Blocked a spare lift card");
    }
}

void bombLocker()
{
    Session s(0x6064);
    s.camera.sector = 0;
    const auto expect = [&](bool held, std::uint16_t contents) {
        check(s.player.hudState().hasBomb == held && s.player.inventory().mine() == (held ? 100 : -1) &&
              s.stored() == contents, "DAM10 inventory, locker and HUD disagree");
    };
    expect(false, 0x6064);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    expect(true, player::emptyPanel);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_LEFT);
    s.key(SDL_SCANCODE_BACKSPACE);
    expect(true, player::emptyPanel);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_LEFT);
    s.key(SDL_SCANCODE_E);
    s.returnTrip();
    expect(false, 0x6064);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    s.returnTrip();
    expect(true, player::emptyPanel);
    s.key(SDL_SCANCODE_I);
    for (int i = 0; i < 4; ++i) s.key(SDL_SCANCODE_DOWN);
    s.key(SDL_SCANCODE_E);
    s.mouse(SDL_BUTTON_LEFT, 160, 173);
    check(s.items.modal() && !s.items.interfaceState()->inventoryUse && !s.items.takeBombPlacement(),
          "Declining placement spent the bomb");
    expect(true, player::emptyPanel);
    s.key(SDL_SCANCODE_E);
    s.mouse(SDL_BUTTON_LEFT, 160, 162);
    check(!s.items.modal() && s.items.takeBombPlacement() && !s.items.takeBombPlacement(),
          "Confirmed placement did not create exactly one event");
    expect(false, player::emptyPanel);
}

void invalidBomb()
{
    Session s(0xffff);
    std::uint16_t bomb = 0x6064;
    s.player.inventory().takeSupply(bomb);
    s.key(SDL_SCANCODE_I);
    for (int i = 0; i < 4; ++i) s.key(SDL_SCANCODE_DOWN);
    s.key(SDL_SCANCODE_E);
    s.key(SDL_SCANCODE_E);
    check(s.player.inventory().mine() == 100 && s.player.hudState().hasBomb && !s.items.takeBombPlacement(),
          "Used bomb without a destination sector");
}

void mapCode()
{
    Session s(0, 0x3606);
    s.key(SDL_SCANCODE_E);
    check(s.items.modal() && s.items.interfaceState()->screen == interaction::Screen::Code,
          "Locker option bypassed the map terminal");
}

void batteryMessage()
{
    Session s(0xffff);
    std::uint16_t cell = 1;
    auto& inventory = s.player.inventory();
    inventory.takeSupply(cell);
    inventory.toggleDetector();
    s.player.update(0, true, s.audio, false, false, 160);
    const auto hud = s.player.hudState();
    check(!hud.batteryInUse && hud.messages[0] == "BATTERY EMPTY: RADAR OFF" &&
          hud.messages[1] == "ATTENTION: LOW BATTERY", "Disabled radar announced activation");
}

void blockedInventory()
{
    Session s(0xffff);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = 5;
    event.key.scancode = SDL_SCANCODE_I;
    s.items.handleEvent(event, 5);
    s.items.update(&s.camera, true, {}, s.player, s.audio, nullptr, 0, true);
    check(!s.items.modal() && !s.player.hudState().messages[0].empty(), "Silent inventory veto");
}

}

int main()
{
    int failures = 0;
    for (auto test : {oxygen, injectorInputs, emptyContainer, deposit, pointer, queuedNavigation,
                      staleWeaponPanel, cardSlots, keepLiftAccess, bombLocker, invalidBomb, mapCode, batteryMessage, blockedInventory}) {
        try {
            test();
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            ++failures;
        }
    }
    return failures;
}
