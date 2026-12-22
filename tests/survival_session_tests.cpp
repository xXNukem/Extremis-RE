#include "panel_fixture.h"
#include "test_check.h"
#include "keypad_fixture.h"
#include "test_sdl.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/gameplay/player/continuation.h"
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/gameplay/player/player_vitals.h"
#include "extremis/resources/game_lab.h"
#include "extremis/ui/game_messages.h"
#include "extremis/ui/original_hud.h"
#include "extremis/ui/original_interactions.h"
#include "extremis/world/door.h"
#include "extremis/world/door_control.h"
#include "extremis/world/player_collision.h"
#include "extremis/gameplay/player/survival_session.h"
#include "platform/sdl/input/survival_input.h"
#include "extremis/audio/game_audio.h"
#include "platform/sdl/input/player_input.h"
#include "app/session/item_session.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
using extremis_test::check;
constexpr SDL_WindowID playerWindow = 17;

SDL_Event key(SDL_Scancode scancode)
{
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = playerWindow;
    event.key.scancode = scancode;
    return event;
}

void pressDiagnostic(SurvivalSession& session, SDL_Scancode code)
{
    session.handleInput(platform::sdl::survivalInput(key(code), playerWindow));
}

void bank(const std::filesystem::path& directory)
{
    std::filesystem::create_directories(directory);
    std::ofstream file(directory/"BANK.DSS",std::ios::binary);
    const auto put = [&](unsigned value, int count) {
        for (int i = 0; i < count; ++i) file.put(char(value>>(8*i)));
    };
    put(30,2);
    for (int id = 0; id < 30; ++id) {
        put(64,1); put(0,1); put(1,1);
        file.write("DSS1",4);
        for (int i = 0; i < 24; ++i) file.put(' ');
        put(5000,2); put(128,4); put(id == 26 ? 65535 : 0,2);
        put(0,4); put(id == 26 ? 127 : 0,4);
        for (int i = 0; i < 128; ++i) file.put(char(200));
    }
    file.close();
    check(bool(file),"Cannot write dummy bank");
}

void normalSession(GameAudio& audio)
{
    SurvivalSession session;
    for (auto scancode : {SDL_SCANCODE_F5,SDL_SCANCODE_F6,SDL_SCANCODE_F7,
                          SDL_SCANCODE_F8,SDL_SCANCODE_F9,SDL_SCANCODE_F10,SDL_SCANCODE_F11})
        pressDiagnostic(session, scancode);
    check(session.hudState().health == 1000 && session.hudState().oxygen == 288000,
          "Diagnostics enabled in normal game");
    check(session.inventory().batteryCharge()==-1 && !session.inventory().detectorEnabled(),"Diagnostic battery leaked into normal gameplay");
    session.update(100,false,audio);
    session.update(100,true,audio); // Entry interval includes inactive time: discard.
    session.update(1,true,audio);
    check(session.hudState().oxygen == 287840,"HUD not connected to active vitals");
    session.update(100,false,audio);
    session.update(100,true,audio);
    check(session.hudState().oxygen == 287840,"Inactive/resume time caught up");
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    focus.window.windowID = playerWindow;
    session.handleInput(platform::sdl::survivalInput(focus, playerWindow));
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    session.handleInput(platform::sdl::survivalInput(focus, playerWindow));
    session.update(100,true,audio);
    check(session.hudState().oxygen == 287840,"Focus cycle within one pump consumed suspended time");
    auto tab = key(SDL_SCANCODE_TAB);
    session.handleInput(platform::sdl::survivalInput(tab, playerWindow));
    session.update(1,true,audio);
    check(session.hudState().oxygen == 287680,"Physical Tab without its logical key suspended time");
    tab.key.scancode = SDL_SCANCODE_UNKNOWN; tab.key.key = SDLK_TAB;
    session.handleInput(platform::sdl::survivalInput(tab, playerWindow));
    session.update(100,true,audio);
    check(session.hudState().oxygen == 287680,"Logical Tab did not discard the suspended interval");
}

void deathSession(GameAudio& audio)
{
    SurvivalSession session(true);
    auto wrongWindow = key(SDL_SCANCODE_F8);
    wrongWindow.key.windowID = playerWindow + 1;
    session.handleInput(platform::sdl::survivalInput(wrongWindow, playerWindow));
    auto repeat = key(SDL_SCANCODE_F8);
    repeat.key.repeat = true;
    session.handleInput(platform::sdl::survivalInput(repeat, playerWindow));
    check(session.alive(),"Foreign/repeated diagnostic event accepted");
    pressDiagnostic(session, SDL_SCANCODE_F11);
    check(session.inventory().batteryCharge()==144000 && session.inventory().detectorEnabled(),
          "Explicit diagnostic battery/radar did not activate");

    pressDiagnostic(session, SDL_SCANCODE_F5);
    check(session.hudState().health == 750,"Diagnostic damage not reflected in HUD");
    pressDiagnostic(session, SDL_SCANCODE_F6);
    check(session.hudState().health == 1000,"Verified health recovery not reflected in HUD");
    pressDiagnostic(session, SDL_SCANCODE_F8);
    check(!session.alive() && session.hudState().oxygen == 0,"Oxygen death failed");
    check(session.update(1,true,audio),"Death transition not reported");
    for (int i = 0; i < 100; ++i) session.update(1,true,audio);
    extremis_test::waitForMixer([&] { return audio.effectStatistics(26).value().wraps > 0; });
    const auto loop = audio.effectStatistics(26).value();
    check(loop.requests == 1 && loop.started == 1,
          "Oxygen death loop restarted every frame");
    check(loop.wraps > 0,"Native oxygen death loop was not preserved");
    pressDiagnostic(session, SDL_SCANCODE_F9);
    check(!session.alive(),"Bottle revived dead player");
    pressDiagnostic(session, SDL_SCANCODE_F10);
    session.update(1,true,audio);
    extremis_test::waitForMixer([&] { return audio.effectStatistics(26).value().stopped > 0; });
    check(session.alive() && audio.effectStatistics(26).value().stopped == 1,
          "Reset failed to stop original oxygen loop");
    for (int i = 0; i < 4; ++i) pressDiagnostic(session, SDL_SCANCODE_F5);
    session.update(1,true,audio);
    check(!session.alive() && audio.effectStatistics(25).value().requests == 1,
          "Health death did not select original BANK[25]");
    extremis_test::waitForMixer([&] { return audio.effectStatistics(25).value().completed > 0; });
    const auto health = audio.effectStatistics(25).value();
    check(health.completed == 1 && health.wraps == 0,
          "Health death effect repeated or failed to finish");
    check(session.windowTitle("Port").find("DEAD") != std::string::npos,
          "Death status missing");
}

void presentedDeath(GameAudio& audio)
{
    const auto requests = audio.effectStatistics(26).value().requests;
    SurvivalSession presented(true);
    pressDiagnostic(presented, SDL_SCANCODE_F8);
    check(presented.update(0,true,audio,false,true),"Presented death transition missing");
    check(!presented.update(0,true,audio,false,true) && audio.effectStatistics(26).value().requests==requests,
          "Presentation must own delayed sound and death must be announced once");
    audio.stopEffects();
    audio.beginDeath(GameAudio::DeathSound::Oxygen);
    audio.beginDeath(GameAudio::DeathSound::Oxygen);
    check(audio.effectStatistics(26).value().requests==requests+1,"Presented audio duplicated");
    audio.stopEffects();

    audio.pause(true);
    audio.beginDeath(GameAudio::DeathSound::SelfDestruction);
    audio.beginDeath(GameAudio::DeathSound::Health);
    check(audio.effectStatistics(29).value().requests == 1 && audio.effectStatistics(25).value().requests == 1,
          "A subsequent cause replaced the ship explosion");
    audio.endDeath();
    // The mixer records the stop when its next samples finish the release.
    audio.pause(false);
    extremis_test::waitForMixer([&] { return audio.effectStatistics(29).value().stopped > 0; });
    check(audio.effectStatistics(29).value().stopped == 1, "The ship explosion did not stop");
}

void silentResourceLoss(GameAudio& audio)
{
    SurvivalSession session(true);
    pressDiagnostic(session, SDL_SCANCODE_F5);
    // 29 nominal minutes: low oxygen, but still alive. No invented breathing cue.
    for (int i = 0; i < 29; ++i) pressDiagnostic(session, SDL_SCANCODE_F7);
    session.update(0,false,audio);
    check(session.alive() && session.hudState().health == 750 && session.hudState().oxygen == 9600,
          "Nonfatal resource-loss fixture failed");
    for (std::size_t id : {14,25,26})
        check(audio.effectStatistics(id).value().requests == 0,"Resource loss invented a survival/death sound");
}

void deadInput()
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    const extremis_test::SdlSubsystem video(SDL_INIT_VIDEO, "Cannot initialize dummy video");
    const extremis_test::Window window(
        SDL_CreateWindow("test", 320, 200, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    check(window != nullptr, "Cannot create dummy window");
    std::vector<doors::Door> doors;
    const collision::World world;
    game_lab::Level level;
    DoorControl control(world,doors,level);
    PlayerInput input(window.get(), control);
    Camera camera{3500,900,1.0};
    const Camera before = camera;
    auto event = key(SDL_SCANCODE_E);
    event.key.windowID = SDL_GetWindowID(window.get());
    input.handleEvent(event);
    check(input.update(&camera,false,1),"Disabled player input failed");
    check(camera.x == before.x && camera.y == before.y &&
          camera.angle == before.angle && input.movementDistance() == 0,
          "Disabled player moved or produced displacement");
}

// A world interaction queues both events for the next update. Modal input
// processes a frame between key down and release.
void tapUse(ItemSession& items)
{
    auto event = key(SDL_SCANCODE_E);
    items.handleEvent(event, playerWindow);
    event.type = SDL_EVENT_KEY_UP;
    items.handleEvent(event, playerWindow);
}

void finishTransition(ItemSession& items, const Camera& camera, SurvivalSession& player,
                      GameAudio& audio, DoorControl* control)
{
    unsigned steps = 0;
    while (const auto* state = items.interfaceState()) {
        if (state->phase == interaction::Phase::Ready) return;
        check(steps < 600, "Panel transition did not finish");
        items.update(&camera, true, {}, player, audio, control, 1.0);
        ++steps;
    }
}

void modalPress(ItemSession& items, SDL_Scancode code, const Camera& camera,
                SurvivalSession& player, GameAudio& audio, DoorControl* control = nullptr)
{
    finishTransition(items, camera, player, audio, control);
    auto event = key(code);
    items.handleEvent(event, playerWindow);
    items.update(&camera, true, {}, player, audio, control);
    event.type = SDL_EVENT_KEY_UP;
    items.handleEvent(event, playerWindow);
}

void enterZoneCode(ItemSession& items, const Camera& camera, SurvivalSession& player, GameAudio& audio)
{
    const auto press = [&](SDL_Scancode code) { modalPress(items, code, camera, player, audio); };
    extremis_test::enterLetters(items, "ABABBC", SDL_SCANCODE_SPACE, press);
    press(SDL_SCANCODE_SPACE);
    finishTransition(items, camera, player, audio, nullptr);
}

void itemSession(GameAudio& audio)
{
    game_lab::Level level{};
    level.accessCode=90;
    level.sectors.push_back(extremis_test::panelSector(0x3205, 0x2064));
    ItemSession items;
    items.load(level);
    SurvivalSession player(true);
    const Camera camera{50,100,0};
    const collision::World obstacles;
    const auto requests = audio.effectStatistics(12).value().requests;
    auto repeat = key(SDL_SCANCODE_E); repeat.key.repeat = true;
    items.handleEvent(repeat, playerWindow);
    items.update(&camera,true,obstacles,player,audio);
    check(player.hudState().injectors == 0,"Repeated key collected a panel");
    tapUse(items);
    items.update(&camera,false,obstacles,player,audio);
    items.update(&camera,true,obstacles,player,audio);
    check(player.hudState().injectors == 0,"Inactive pickup request leaked into resumed game");
    tapUse(items);
    items.update(&camera,true,obstacles,player,audio);
    check(items.modal() && player.hudState().injectors==0 && audio.effectStatistics(12).value().requests==requests,
          "Opening original interface transferred content");
    enterZoneCode(items,camera,player,audio);
    check(audio.effectStatistics(28).value().requests>=7,"Verified code-key audio missing");
    const auto* panel = items.interfaceState();
    check(panel && panel->screen == interaction::Screen::Supply, "Zone code did not open supply interface");
    modalPress(items,SDL_SCANCODE_ESCAPE,camera,player,audio);
    check(!items.modal() && player.hudState().injectors==0,"Cancel consumed injector");
    modalPress(items,SDL_SCANCODE_E,camera,player,audio);
    modalPress(items,SDL_SCANCODE_SPACE,camera,player,audio);
    check(player.hudState().injectors == 1 && audio.effectStatistics(12).value().requests == requests+1,
          "Accepted item did not reach HUD or original confirmation audio");
    for (unsigned step = 0; step < 600 && items.modal(); ++step)
        items.update(&camera, true, obstacles, player, audio, nullptr, 1.0);
    check(!items.modal(), "Supply panel did not close");
    tapUse(items);
    items.update(&camera,true,obstacles,player,audio);
    check(items.modal() && audio.effectStatistics(12).value().requests == requests+1,
          "Opening a deposit repeated confirmation sound");
    modalPress(items, SDL_SCANCODE_BACKSPACE, camera, player, audio);
    check(!items.modal() && player.inventory().injectors()[0] == 100, "Deposit cancellation lost the dose");
    pressDiagnostic(player, SDL_SCANCODE_F5);
    items.handleEvent(key(SDL_SCANCODE_Z), playerWindow);
    items.update(&camera,true,obstacles,player,audio);
    check(player.hudState().health == 1000 && player.inventory().injectors()[0] == 0 &&
          player.hudState().injectors == 1,"Real healing or empty-container HUD occupancy failed");
    items.handleEvent(key(SDL_SCANCODE_X), playerWindow);
    items.update(&camera,true,obstacles,player,audio);
    check(player.alive() && !player.hudState().oxygenBottle,"Absent bottle invented oxygen or caused death");
    items.load(level);
    pressDiagnostic(player, SDL_SCANCODE_F8);
    tapUse(items);
    items.update(&camera,true,obstacles,player,audio);
    check(player.inventory().injectors()[0] == 0,"Dead player transferred a new injector");
}

void usesAfterPlayback(GameAudio& audio, bool fromInventory, interaction::Consumable item)
{
    const auto* checkpoint = continuation::find("CARTOON0");
    check(checkpoint && checkpoint->health == 900 && checkpoint->oxygen == 72000, "Invalid checkpoint");
    const Camera camera{1280,3700,0};
    SurvivalSession player;
    player.vitals().startWith(checkpoint->health, checkpoint->oxygen);
    player.inventory().startWith(checkpoint->inventory);
    ItemSession items;
    const bool heal = item == interaction::Consumable::Injector;
    const auto press = [&](SDL_Scancode code) { modalPress(items, code, camera, player, audio); };
    if (fromInventory) {
        press(SDL_SCANCODE_I);
        press(SDL_SCANCODE_DOWN);
        if (heal) press(SDL_SCANCODE_DOWN);
    }

    for (int attempt = 1; attempt <= 10; ++attempt) {
        const bool accepted = attempt == 1;
        if (fromInventory) {
            press(SDL_SCANCODE_E);
            check(items.interfaceState() && items.interfaceState()->inventoryUse == accepted,
                  "Inventory offered an unavailable use or blocked a valid one");
            if (items.interfaceState()->inventoryUse) press(SDL_SCANCODE_E);
        } else {
            press(heal ? SDL_SCANCODE_Z : SDL_SCANCODE_X);
        }
        const auto* state = items.interfaceState();
        const bool playing = state && state->phase == interaction::Phase::Movie && state->consumable == item;
        check(playing == accepted, "Unexpected movie after the previous movie had finished");
        finishTransition(items, camera, player, audio, nullptr);
        state = items.interfaceState();
        check(items.modal() == fromInventory && (!state || (!state->consumable && !state->inventoryUse)),
              "Movie did not return to the correct input context");
        const auto& inventory = player.inventory();
        const auto hud = player.hudState();
        const std::array<int,2> charges{heal ? 0 : 100, 100};
        check(player.vitals().health() == (heal ? player::Vitals::maximumHealth : checkpoint->health) &&
              hud.health == player.vitals().health() &&
              inventory.injectors() == charges && hud.injectors == 2, "Health or injector state drifted");
        check(player.vitals().oxygen() == (heal ? 72000 : 288000) && hud.oxygen == player.vitals().oxygen() &&
              inventory.oxygenReserve() == (heal ? 288000 : 72000) && hud.oxygenBottle &&
              hud.oxygen + inventory.oxygenReserve() == 360000, "Oxygen alternated or the total changed");
        if (state)
            check(state->oxygenReserve == inventory.oxygenReserve() && state->injectors == charges,
                  "Inventory display did not reflect the last completed transaction");
    }
}

void repeatedUse(GameAudio& audio, SDL_Scancode code)
{
    const auto* checkpoint = continuation::find("CARTOON0");
    check(checkpoint && checkpoint->health == 900 && checkpoint->oxygen == 72000, "Invalid checkpoint");
    const bool heal = code == SDL_SCANCODE_Z;
    const Camera camera{1280,3700,0};
    SurvivalSession player;
    player.vitals().startWith(checkpoint->health, checkpoint->oxygen);
    player.inventory().startWith(checkpoint->inventory);
    ItemSession items;
    const auto& inventory = player.inventory();
    const auto tap = [&](SDL_Scancode scancode) {
        auto event = key(scancode);
        items.handleEvent(event, playerWindow);
        event.type = SDL_EVENT_KEY_UP;
        items.handleEvent(event, playerWindow);
    };
    const auto update = [&](double seconds) {
        const bool wasModal = items.modal();
        items.update(&camera, true, {}, player, audio, nullptr, seconds);
        player.update(seconds, !wasModal && !items.modal(), audio);
    };
    tap(code);
    update(0);
    tap(code); // A second physical press before the next animation tick.
    update(0);
    for (int i = 1; i <= 60; ++i) {
        if (i % 12 == 0) tap(code);
        update(1.0 / 60);
        check(inventory.injectors()[0] == (heal ? 0 : 100) && inventory.injectors()[1] == 100,
              "Another Z consumed the second injector during the first movie");
        check(inventory.oxygenReserve() == (heal ? 288000 : 72000),
              "Another X reversed the exchange during the first movie");
        check(items.modal() && items.interfaceState()->phase == interaction::Phase::Movie,
              "Shortcut bypassed the full-screen movie phase");
        const auto hud = player.hudState();
        check(hud.health == (heal ? 1000 : 900) && hud.health == player.vitals().health() &&
              hud.oxygen == (heal ? 72000 : 288000) && hud.oxygen == player.vitals().oxygen(),
              "CARTOON0 vitals changed or diverged from the HUD during playback");
    }
    update((heal ? 10.0 : 8.0) / 160);
    check(!items.busy(), "Repeated presses prolonged the movie");
    update(0);
    update(1);
    check(player.hudState().health == (heal ? 1000 : 900) &&
          player.hudState().oxygen == (heal ? 72000 : 288000) - 160,
          "Movie exit reverted the effect or replayed suspended time");
    tap(code);
    update(0);
    if (heal) {
        check(!items.busy() && inventory.injectors()[1] == 100 &&
              player.vitals().health() == player::Vitals::maximumHealth,
              "A fresh Z at full health spent the second dose or started playback");
        player.vitals().applyDamage(1);
    } else {
        check(!items.busy() && inventory.oxygenReserve() == 72000 && player.vitals().oxygen() == 287840,
              "A fresh X replaced a fuller active bottle");
        update(1350); // Active oxygen falls below the retained 72000.
    }
    tap(code);
    update(0);
    check(items.busy() && (heal ? inventory.injectors()[1] == 0 :
          inventory.oxygenReserve() == 71840 && player.vitals().oxygen() == 72000),
          "A fresh press with a usable item did not apply exactly once");
    update(2);
    check(!items.modal() && player.vitals().health() == (heal ? 1000 : 900),
          "Second movie did not finish cleanly");
    if (heal) {
        tap(code);
        update(0);
        check(!items.busy() && inventory.injectors()[0] == 0 && inventory.injectors()[1] == 0 &&
              player.hudState().health == 1000, "Exhausted Z restarted playback or rolled back healing");
    }
}

void consumableAnimations(GameAudio& audio)
{
    using interaction::Consumable;
    const Camera camera{50,100,0};
    ItemSession items;
    SurvivalSession player;
    const auto press = [&](SDL_Scancode code) { modalPress(items, code, camera, player, audio); };
    const auto update = [&](double seconds, bool active = true) {
        items.update(&camera, active, {}, player, audio, nullptr, seconds);
    };
    const auto frame = [&](Consumable item, unsigned expected) {
        const auto* state = items.interfaceState();
        check(state && state->phase == interaction::Phase::Movie && state->consumable == item &&
              state->frame == expected, "Wrong consumable or playback frame");
    };
    player.vitals().applyDamage(1);
    press(SDL_SCANCODE_Z);
    press(SDL_SCANCODE_X);
    check(!items.modal() && player.vitals().health() == player::Vitals::maximumHealth - 1,
          "Missing items played a clip or restored health");
    player.inventory().startWith({{-1,-1,-1}, {0,0}, -1, 0, -1, 1, 20});
    press(SDL_SCANCODE_Z);
    press(SDL_SCANCODE_X);
    check(!items.modal(), "Empty items played a clip");

    for (const int fps : {30,60,144}) {
        const auto& checkpoint = *continuation::find("CARTOON0");
        player.inventory().startWith(checkpoint.inventory);
        player.vitals().startWith(checkpoint.health, checkpoint.oxygen);
        player.vitals().applyDamage(2);
        player.vitals().update(4.0 / 18, true);
        check(player.hudState().suitFlashes == 63, "Live damage did not reach the HUD");
        auto held = key(SDL_SCANCODE_Z);
        items.handleEvent(held, playerWindow);
        update(0);
        frame(Consumable::Injector, 0);
        check(items.busy() && player.vitals().health() == 1000 && !player.hudState().suitFlashes,
              "Injection did not suspend play or retained damage");
        held.key.repeat = true;
        for (int i = 1; i <= fps; ++i) {
            items.handleEvent(held, playerWindow);
            update(1.0 / fps);
            frame(Consumable::Injector, unsigned(i * 160 / (17 * fps)));
        }
        update(10, false);
        update(10);
        frame(Consumable::Injector, 9);
        update(10.0 / 160);
        check(!items.modal(), "Injector clip outlived its final interval");

        items.handleEvent(held, playerWindow);
        update(0.1);
        held.type = SDL_EVENT_KEY_UP;
        held.key.repeat = false;
        items.handleEvent(held, playerWindow);
        check(!items.busy() && player.inventory().injectors()[1] == 100 &&
              player.hudState().health == 1000, "Held Z retriggered or restored old health");

        player.vitals().reset();
        press(SDL_SCANCODE_X);
        check(!items.modal(), "Equal oxygen levels started a movie");
        player.vitals().startWith(1000, 72000);
        press(SDL_SCANCODE_X);
        frame(Consumable::Oxygen, 0);
        for (int i = 1; i <= fps; ++i) {
            update(1.0 / fps);
            player.update(1.0 / fps, !items.modal(), audio);
            frame(Consumable::Oxygen, unsigned(i * 160 / (21 * fps)));
        }
        check(items.busy() && player.vitals().oxygen() == 288000, "Movie leaked oxygen time");
        update(8.0 / 160);
        check(!items.modal(), "Oxygen clip outlived its final interval");
    }

    player.vitals().startWith(1000, 36000);
    press(SDL_SCANCODE_X);
    update(0.3);
    for (auto code : {SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE,
                      SDL_SCANCODE_E, SDL_SCANCODE_I}) {
        auto event = key(code);
        check(items.handleEvent(event, playerWindow), "Movie leaked a key press");
        event.type = SDL_EVENT_KEY_UP;
        items.handleEvent(event, playerWindow);
        update(0);
        frame(Consumable::Oxygen, 2);
    }
    items.load({});
    check(!items.modal(), "Level load retained a clip");

    player.inventory().startWith({{-1,-1,-1}, {100,-1}, -1, 20000, -1, 1, 20});
    player.vitals().applyDamage(150);
    items.handleEvent(key(SDL_SCANCODE_X), playerWindow);
    items.handleEvent(key(SDL_SCANCODE_Z), playerWindow);
    update(3);
    frame(Consumable::Injector, 0);
    check(player.vitals().health() == 1000 && player.inventory().oxygenReserve() == 20000,
          "Simultaneous shortcuts consumed two items or charged time before use");
    items.finishUseMovie(); // Missing ANM in the application.
    check(!items.modal() && player.inventory().injectors()[0] == 0 && player.vitals().health() == 1000,
          "Skipping an unavailable clip undid a valid use");
    items.load({});

    const auto& checkpoint = *continuation::find("CARTOON0");
    player.inventory().startWith(checkpoint.inventory);
    player.vitals().startWith(checkpoint.health, checkpoint.oxygen);
    press(SDL_SCANCODE_I);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_E);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_E);
    check(items.modal() && !items.interfaceState()->consumable &&
          player.vitals().oxygen() == 72000, "Declining an inventory action started playback");
    press(SDL_SCANCODE_E);
    press(SDL_SCANCODE_E);
    frame(Consumable::Oxygen, 0);
    update(21.0 / 160);
    frame(Consumable::Oxygen, 1);
    check(player.vitals().oxygen() == 288000 && player.inventory().oxygenReserve() == 72000,
          "Inventory oxygen did not exchange once");
    update(147.0 / 160);
    check(items.modal() && !items.interfaceState()->consumable && items.interfaceState()->selection == 1 &&
          items.interfaceState()->oxygenReserve == 72000, "Oxygen did not return to updated inventory");
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_E);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_E);
    frame(Consumable::Injector, 0);
    check(items.modal() && player.inventory().injectors()[0] == 100 && player.inventory().injectors()[1] == 0 &&
          player.hudState().health == 1000, "Selected injector or inventory ownership changed");
    update(170.0 / 160);
    check(items.modal() && !items.interfaceState()->consumable && items.interfaceState()->selection == 2 &&
          items.interfaceState()->injectors == player.inventory().injectors() && player.hudState().health == 1000,
          "Injection restored stale inventory or health");
    press(SDL_SCANCODE_E);
    check(!items.interfaceState()->inventoryUse && player.inventory().injectors()[0] == 100,
          "Inventory offered the remaining dose at full health");
    player.vitals().applyDamage(1);
    press(SDL_SCANCODE_E);
    press(SDL_SCANCODE_E);
    frame(Consumable::Injector, 0);
    check(player.inventory().injectors()[0] == 0, "Single remaining injector was not consumed");
    update(17.0 / 160);
    frame(Consumable::Injector, 1);
    player.vitals().applyDamage(1000);
    update(0);
    check(!items.modal(), "Death retained consumable playback");
}

void bombHud()
{
    SurvivalSession session;
    check(!session.hudState().hasBomb, "New game shows a bomb");
    const auto* zendor = continuation::find("ZENDOR56");
    const auto* cartoon = continuation::find("CARTOON0");
    check(zendor && cartoon && zendor->zone == 4 && zendor->inventory.mine == 100, "Missing bomb template");
    auto& inventory = session.inventory();
    inventory.startWith(zendor->inventory);
    check(session.hudState().hasBomb, "ZENDOR56 did not supply the DAM10 indicator");
    inventory.startWith(cartoon->inventory);
    check(!session.hudState().hasBomb, "New checkpoint retained a previous bomb");
    std::uint16_t word = 0x6064;
    check(inventory.takeSupply(word) == player::Transfer::Taken && session.hudState().hasBomb,
          "Pickup did not reach the next HUD state");
    check(inventory.useMine() && !session.hudState().hasBomb, "Placement did not clear the HUD");
}

void batteryClock(GameAudio& audio)
{
    using player::BatteryMode;
    for (const auto mode : {BatteryMode::Radar, BatteryMode::Optics}) {
        SurvivalSession session;
        std::uint16_t cell = 31;
        auto& inventory = session.inventory();
        inventory.takeSupply(cell);
        check(inventory.setBatteryMode(mode), "Failed to activate charged battery");
        session.update(5, false, audio, false, false, 500);
        check(inventory.batteryCharge() == 4960, "Inactive simulation discharged the battery");
        session.update(5, true, audio, false, false, 160);
        check(inventory.batteryCharge() == 4800 && session.hudState().messages[0].empty(),
              "Resume ticks or exact low-battery threshold changed");
        session.update(0, true, audio, false, false, 1);
        check(session.hudState().messages[0] == messages::text(messages::Id::BatteryLow),
              "Missing low-battery message");
        session.clearMessages();
        session.update(0, true, audio, false, false, 4799);
        const auto expiry = mode == BatteryMode::Radar ? messages::Id::RadarExpired : messages::Id::OpticsExpired;
        const auto hud = session.hudState();
        check(!hud.batteryInUse && hud.batteryCharge == 0 && hud.messages[0] == messages::text(expiry) &&
              hud.messages[1] == messages::text(messages::Id::BatteryLow), "Battery expiry or message order");
    }
}

void runningOxygen(GameAudio& audio)
{
    SurvivalSession walking, running;
    walking.update(0,true,audio);
    running.update(0,true,audio);
    walking.update(1,true,audio);
    running.update(1,true,audio,true);
    check(walking.vitals().oxygen()==player::Vitals::maximumOxygen-160 &&
          running.vitals().oxygen()==player::Vitals::maximumOxygen-320,"Run oxygen modifier not applied");
    const auto before = running.vitals().oxygen();
    running.update(30, false, audio, true);
    check(running.vitals().oxygen()==before,"Running consumed oxygen in modal/inactive state");
}
void messageQueue()
{
    messages::Queue queue;
    queue.post(messages::Id::PortalLocked);
    queue.update(2,true);
    queue.post(messages::Id::PortalLocked);
    check(queue.visible()[1].empty(),"Duplicate original message was queued");
    queue.update(100,false);
    check(!queue.visible()[0].empty(),"Paused message expired");
    queue.update(3,true);
    check(queue.visible()[0].empty(),"Duplicate refreshed original 800-tick expiry");
    for (const int fps : {30,60,144}) {
        messages::Queue timed;
        timed.post(messages::Id::DoorUnlocked);
        for (int i = 0; i < fps*5; ++i) timed.update(1.0/fps,true);
        check(timed.visible()[0].empty(),"Message expiry depends on render FPS");
    }
    for (auto id : {messages::Id::PortalLocked,messages::Id::DoorUnlocked,
                    messages::Id::CardRejected,messages::Id::AlreadyDisabled,messages::Id::EmptyPanel})
        queue.post(id);
    check(queue.visible()[4] == messages::text(messages::Id::EmptyPanel),"Original five-message queue capacity differs");
    queue.update(1, true);
    queue.postDestruction(48000);
    check(queue.visible()[0] == messages::text(messages::Id::DoorUnlocked) &&
          queue.visible()[4] == "ATTENTION:\r\n5M 00S UNTIL EXPLOSION!",
          "A full queue must replace only the oldest message");
    queue.update(4, true);
    queue.postDestruction(4800);
    check(queue.visible()[0] == "ATTENTION:\r\n0M 30S UNTIL EXPLOSION!" && queue.visible()[1].empty(),
          "Expiry removed a newer message or a countdown update appended a duplicate");
    queue.update(1, true);
    check(queue.visible()[0].empty(), "Updating the countdown restarted its lifetime");
}

void readerSession(GameAudio& audio)
{
    game_lab::Level level{};
    level.sectors.push_back(extremis_test::panelSector(0x3308, 0x0107));
    ItemSession items;
    items.load(level);
    SurvivalSession player;
    const collision::World obstacles;
    std::vector<doors::Door> doors{{7,{}}};
    level.connectionStates.resize(8);
    level.connectionStates[7] = 0x400;
    DoorControl control(obstacles,doors,level);
    Camera camera{50,100,0};
    const auto press = [&] {
        tapUse(items);
        items.update(&camera,true,obstacles,player,audio,&control);
    };
    std::uint16_t card = 0x3001;
    player.inventory().takeSupply(card);
    press();
    check(level.connectionStates[7] == 0x0400 && items.modal() &&
          items.interfaceState()->cards[0]==1 && items.interfaceState()->notice.empty(),
          "E-only inventory granted security or failed to announce block");
    modalPress(items,SDL_SCANCODE_ESCAPE,camera,player,audio,&control);
    card = 0x4001;
    player.inventory().takeSupply(card);
    player.vitals().applyDamage(1000);
    press();
    check(level.connectionStates[7] == 0x0400,"Dead player used a security reader");
    player.vitals().reset();
    camera.angle = 3.141592653589793;
    press();
    check(level.connectionStates[7] == 0x0400,"Reader accepted card from behind facing direction");
    camera.angle = 0;
    tapUse(items);
    const collision::World occluder{{{75,0},{75,200}}};
    items.update(&camera,true,occluder,player,audio,&control);
    check(level.connectionStates[7] == 0x0400,"Reader used through obstacle");
    press();
    check(items.modal() && level.connectionStates[7]==0x0400,"Opening selector auto-used a card");
    modalPress(items,SDL_SCANCODE_SPACE,camera,player,audio,&control);
    check(level.connectionStates[7]==0x0400,"Selector accepted E card as C");
    modalPress(items,SDL_SCANCODE_DOWN,camera,player,audio,&control);
    modalPress(items,SDL_SCANCODE_SPACE,camera,player,audio,&control);
    finishTransition(items, camera, player, audio, &control);
    check(level.connectionStates[7] == 0 && player.inventory().cards()[1] == 0x1001 &&
          player.hudState().messages[0] == messages::text(messages::Id::DoorUnlocked),
          "Valid C card not retained or unlock message missing from HUD");
    modalPress(items,SDL_SCANCODE_SPACE,camera,player,audio,&control);
    press();
    check(level.connectionStates[7] == 0,"Repeated runtime reader use toggled security back on");
}
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2) return 1;
    try {
        bank(argv[1]);
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
        GameAudio audio; audio.load(argv[1]);
        check(audio.effectStatistics(26).has_value(),"Cannot open dummy death audio");
        normalSession(audio);
        silentResourceLoss(audio);
        deathSession(audio);
        presentedDeath(audio);
        deadInput();
        itemSession(audio);
        for (bool fromInventory : {false, true}) {
            usesAfterPlayback(audio, fromInventory, interaction::Consumable::Oxygen);
            usesAfterPlayback(audio, fromInventory, interaction::Consumable::Injector);
        }
        repeatedUse(audio, SDL_SCANCODE_Z);
        repeatedUse(audio, SDL_SCANCODE_X);
        consumableAnimations(audio);
        messageQueue();
        bombHud();
        batteryClock(audio);
        runningOxygen(audio);
        readerSession(audio);
        GameAudio unavailable;
        check(!unavailable.effectStatistics(26), "Unloaded audio supplied effect statistics");
        SurvivalSession withoutAudio(true);
        pressDiagnostic(withoutAudio, SDL_SCANCODE_F8);
        withoutAudio.update(1,true,unavailable);
        check(!withoutAudio.alive(),"Absent audio prevented logical death");
        std::cout << "Survival/HUD, diagnostic isolation, input gating and death audio passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
