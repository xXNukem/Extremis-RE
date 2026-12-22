#pragma once

// Test-only hooks for AppSession copies built by tools/inventory_playback.py.
#include "app/session/item_session.h"
#include "extremis/gameplay/items/level_items.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/gameplay/player/continuation.h"
#include "extremis/gameplay/player/survival_session.h"
#include "extremis/resources/game_lab.h"
#include "extremis/ui/original_hud.h"
#include "extremis/ui/original_interactions.h"
#include "extremis/world/original_travel.h"

#include <SDL3/SDL.h>

#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace playback {
inline std::optional<ItemSession::Travel> travel;
inline std::string action, capture;
inline unsigned frame = 0;
inline bool simulation = false;

struct Locker {
    std::string_view action;
    unsigned level, sector, wall;
};

inline constexpr std::array<Locker, 7> lockers{{{"oxygen", 9, 16, 10},
                                                {"mine", 10, 9, 11},
                                                {"injector", 10, 29, 6},
                                                {"gun", 10, 18, 12},
                                                {"cell", 11, 7, 3},
                                                {"eCard", 11, 10, 7},
                                                {"cCard", 13, 22, 6}}};

inline ItemSession::Travel arrival(unsigned destination)
{
    for (const auto& lift : interaction::original::lifts) {
        for (const auto& route : lift.routes) {
            if (route.exists && route.zone + 1u == destination)
                return {route.zone, {route.sector, lift.x, lift.y, lift.angle}};
        }
    }
    throw std::runtime_error("No arrival for this level");
}

inline items::Panel panel(const game_lab::Level& level, Locker target)
{
    const items::World world(level);
    for (const auto& candidate : world.panels()) {
        if (level.zoneIndex + 1 == target.level && candidate.sector == target.sector &&
            candidate.wall == target.wall && candidate.storesItems())
            return candidate;
    }
    throw std::runtime_error("Missing native locker");
}

inline void push(SDL_Event& event)
{
    if (!SDL_PushEvent(&event)) throw std::runtime_error(SDL_GetError());
}

inline void press(SDL_WindowID window, SDL_Scancode code)
{
    if (code == SDL_SCANCODE_UNKNOWN) throw std::runtime_error("Unknown scripted key");
    for (bool down : {true, false}) {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = code;
        event.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, true);
        event.key.windowID = window;
        event.key.down = down;
        push(event);
    }
}

// Send physical window coordinates for a point on the centered DOS canvas.
inline void click(SDL_Window* window, int x, int y, Uint8 button = SDL_BUTTON_LEFT)
{
    int width = 0, height = 0;
    if (!SDL_GetWindowSize(window, &width, &height)) throw std::runtime_error(SDL_GetError());
    for (bool down : {true, false}) {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.windowID = SDL_GetWindowID(window);
        event.button.x = width * 0.5f + (x - 160) * height / 240.f;
        event.button.y = height * (y / 200.f);
        event.button.button = button;
        event.button.down = down;
        event.button.clicks = 1;
        push(event);
    }
}

inline void input(SDL_Window* window, const game_lab::Level& level, Camera& camera, const ItemSession& items,
                  SurvivalSession& player, bool& restart, const continuation::Checkpoint*& checkpoint)
{
    action.clear();
    if (const auto* state = items.interfaceState(); state && state->phase != interaction::Phase::Ready) {
        // Shortcut presses during the movie must never queue the next action.
        if (state->consumable && state->frame == 2) {
            action = "movie-keys";
            press(SDL_GetWindowID(window), SDL_SCANCODE_X);
            press(SDL_GetWindowID(window), SDL_SCANCODE_Z);
        }
        return;
    }
    if (!(std::cin >> action >> capture)) {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        push(quit);
        return;
    }
    if (capture == "-") capture.clear();
    const auto id = SDL_GetWindowID(window);
    if (action == "wait") return;
    if (action == "damage") {
        player.vitals().applyDamage(1);
    } else if (action.size() > 1 && action[0] == 'L' && action[1] >= '0' && action[1] <= '9') {
        travel = arrival(static_cast<unsigned>(std::stoul(action.substr(1))));
    } else if (action == "invalid") {
        camera.sector.reset();
        press(id, SDL_SCANCODE_E);
    } else if (action == "zendor") {
        restart = true;
        checkpoint = continuation::find("ZENDOR56");
    } else if (action == "continue" || action == "new") {
        restart = true;
        checkpoint = action == "continue" ? continuation::find("CARTOON0") : nullptr;
    } else if (action == "death") {
        player.vitals().applyDamage(player::Vitals::maximumHealth);
    } else if (action == "cancel") {
        click(window, 92, 102, SDL_BUTTON_RIGHT);
    } else if (action == "click") {
        click(window, 92, 102);
    } else if (action == "outside") {
        click(window, 30, 30);
    } else if (action == "injectors") {
        click(window, 156, 68);
    } else if (action == "row2") {
        click(window, 160, 162);
    } else if (action == "wheel") {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.windowID = id;
        event.wheel.y = -1;
        push(event);
    } else {
        for (const auto& locker : lockers) {
            if (locker.action != action) continue;
            const auto face = panel(level, locker).face;
            const auto dx = face.b.x - face.a.x, dy = face.b.y - face.a.y;
            const auto length = std::hypot(dx, dy);
            camera = Camera{(face.a.x + face.b.x) / 2 + 50 * dy / length,
                            (face.a.y + face.b.y) / 2 - 50 * dx / length, std::atan2(dx, -dy)};
            camera.sector = locker.sector;
            press(id, SDL_SCANCODE_E);
            return;
        }
        press(id, SDL_GetScancodeFromName(action.c_str()));
    }
}

inline void menu(SDL_Window* window, bool paused)
{
    const auto id = SDL_GetWindowID(window);
    SDL_Event gain{};
    gain.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    gain.window.windowID = id;
    push(gain);
    if (!paused) {
        press(id, SDL_SCANCODE_DOWN);
        press(id, SDL_SCANCODE_RETURN);
        SDL_Event code{};
        code.type = SDL_EVENT_TEXT_INPUT;
        code.text.windowID = id;
        code.text.text = "CARTOON0";
        push(code);
    }
    press(id, SDL_SCANCODE_RETURN);
}

inline void save(SDL_Renderer* renderer, const std::string& name)
{
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(SDL_RenderReadPixels(renderer, nullptr),
                                                                      SDL_DestroySurface);
    if (!image || !SDL_SavePNG(image.get(), (name + ".png").c_str()))
        throw std::runtime_error(SDL_GetError());
}

inline void gameOver(SDL_Renderer* renderer)
{
    static bool captured = false;
    if (captured) return;
    save(renderer, "35i-game-over");
    SDL_Log("Playback: reached GAME OVER");
    captured = true;
}

inline void record(SDL_Renderer* renderer, const hud::State& hud, SurvivalSession& player,
                   const ItemSession& items, const game_lab::Level& level)
{
    if (frame > 3000) throw std::runtime_error("Stalled action " + capture);
    const auto* state = items.interfaceState();
    const bool ready = !state || state->phase == interaction::Phase::Ready;
    std::string label;
    if (!capture.empty()) {
        if (ready) {
            label = capture;
            capture.clear();
        } else if (state->consumable && state->frame == 4) {
            label = capture + "-film";
        }
    }
    if (!label.empty()) save(renderer, label);
    static std::ofstream trace("trace.csv");
    if (!frame) {
        trace << "frame,level,input,capture,simulation,screen,phase,selection,replacing,movie,slot1,slot2,"
                 "icons,hp,active,reserve,battery,mine,weapon,ammo,oxygen_locker,mine_locker,injector_locker,"
                 "gun_locker,cell_locker,e_locker,c_locker,card1,card2,card3\n";
    }
    const auto& inv = player.inventory();
    const auto slots = inv.injectors();
#ifndef EXTREMIS_PLAYBACK_LEGACY_HUD
    // Include the actual transfer frame even while a locker animation covers the HUD.
    if (hud.hasBomb != (inv.mine() >= 0)) throw std::runtime_error("Stale DAM10 indicator");
#endif
    if (hud.oxygen != player.vitals().oxygen() || hud.health != player.vitals().health() ||
        hud.oxygenBottle != (inv.oxygenReserve() >= 0) || hud.ammunition != inv.ammunition() ||
        hud.injectors != unsigned((slots[0] >= 0) + (slots[1] >= 0)) ||
        hud.batteryCharge != inv.batteryCharge())
        throw std::runtime_error("HUD mismatch");
    trace << frame++ << ',' << level.zoneIndex + 1 << ',' << action << ',' << label << ',' << simulation
          << ',' << (state ? int(state->screen) : -1) << ',' << (state ? int(state->phase) : -1) << ','
          << (state ? int(state->selection) : -1) << ',' << (state && state->replacing) << ','
          << (state && state->consumable ? int(*state->consumable) : -1) << ',' << slots[0] << ',' << slots[1]
          << ',' << hud.injectors << ',' << hud.health << ',' << hud.oxygen << ',' << inv.oxygenReserve()
          << ',' << inv.batteryCharge() << ',' << inv.mine() << ',' << inv.weapon() << ','
          << inv.ammunition();
    // Observe the same level snapshot as the production travel route.
    auto snapshot = level;
    items.storePanelContents(snapshot);
    for (const auto& locker : lockers) {
        trace << ',';
        if (locker.level == level.zoneIndex + 1)
            trace << snapshot.sectors.at(locker.sector).walls.at(locker.wall).extra;
    }
    for (const int card : inv.cards())
        trace << ',' << card;
    trace << '\n';
}
} // namespace playback
