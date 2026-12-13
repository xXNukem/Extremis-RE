#include "test_check.h"
#include "app/session/shuttle_session.h"
#include "app/session/item_session.h"
#include "extremis/cinematics/playback_result.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/resources/game_lab.h"
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/world/door_control.h"
#include "extremis/world/door.h"
#include "extremis/world/player_collision.h"
#include "test_sdl.h"
#include "extremis/world/original_travel.h"

#include <vortex/platform/sdl_presentation.h>
#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <thread>

namespace {
using shuttle::Step;
using extremis_test::check;

game_lab::Level doorPhases()
{
    game_lab::Level level{};
    level.zoneIndex = 21;
    level.connectionStates.resize(46);
    auto& phase = level.connectionStates[45];
    for (unsigned word : {0u,0x100u,0x13cu,0x3du,0x180u,0x1ffu}) {
        phase = static_cast<std::uint16_t>(word);
        check(!shuttle::trigger(level,38),"premature trigger");
    }
    phase=0x13d;
    check(!shuttle::trigger(level,37),"wrong sector");
    level.zoneIndex=20;
    check(!shuttle::trigger(level,38),"wrong zone");
    level.zoneIndex=21;
    check(shuttle::trigger(level,38) && phase==0,"door must close unlocked");
    check(!shuttle::trigger(level,38),"duplicate trigger");
    phase=0x13d;
    check(shuttle::trigger(level,38),"retry");
    phase=0x13c;
    check(shuttle::doorFade(level,38)==100,"door fade");
    phase = 0x8002;
    check(shuttle::doorFade(level, 38) == 3 && !shuttle::trigger(level, 38), "high byte and truncation");
    phase = 0x807f;
    check(shuttle::trigger(level, 38) && phase == 0, "last positive phase");
    phase = 0x8080;
    check(!shuttle::doorFade(level, 38) && !shuttle::trigger(level, 38) &&
          phase == 0x8080, "negative phase");
    phase = 0x13c;
    return level;
}

void boardingDecisions(game_lab::Level& level)
{
    ItemSession items;
    items.load(level);
    player::Inventory inventory;
    const auto requestFlight = [&] {
        shuttle::Session session;
        session.answer(true, inventory, items);
        session.answer(true, inventory, items);
        return session;
    };

    shuttle::Session no;
    no.answer(false,inventory,items);
    check(no.step()==Step::Refused,"boarding NO");
    shuttle::Session second;
    second.answer(true,inventory,items);
    check(second.step()==Step::Start,"boarding YES");
    second.answer(false,inventory,items);
    check(second.step()==Step::Refused,"start NO");
    auto missing = requestFlight();
    check(missing.step()==Step::MissingCard,"card priority");
    missing.answer(true,inventory,items);
    check(missing.step()==Step::Refused,"error acknowledgement");
    std::uint16_t card=0x5008;
    inventory.takeSupply(card);
    auto wrong = requestFlight();
    check(wrong.step()==Step::MissingCard,"exact card");
    card=0x5005;
    inventory.takeSupply(card);
    auto off = requestFlight();
    check(off.step()==Step::Securities,"security requirement");
#ifdef EXTREMIS_DEBUG_MENU
    items.debugCompleteSecurities();
    items.updateSelfDestruction(100,true);
    const auto remainder=items.selfDestruction().remaining();
    const auto cards=inventory.cards();
    auto success = requestFlight();
    check(success.step()==Step::Flight,"successful departure");
    check(items.completedSecurities()==16 && items.selfDestruction().active(),"disabled before movie completion");
    items.updateSelfDestruction(50000,false);
    check(items.selfDestruction().remaining()==remainder,"modal timer");
    check(!success.complete(StartupCreditsResult::Error,items) && items.completedSecurities()==16,"failed movie arrival");
    check(!success.complete(StartupCreditsResult::Quit,items) && items.selfDestruction().active(),"quit movie arrival");
    const auto completed=success.complete(StartupCreditsResult::Continue,items);
    check(bool(completed),"completed arrival");
    const auto& destination = *completed;
    check(!success.complete(StartupCreditsResult::Continue,items),"duplicate arrival");
    check(destination.zone==22 && destination.arrival.sector==1 && destination.arrival.x==320 &&
          destination.arrival.y==300 && destination.arrival.angle==0 && shuttle::arrivalFloor==8 && !destination.elevator,"arrival");
    level.zoneIndex=22;
    items.load(level);
    check(items.completedSecurities()==0 && items.securitiesComplete() && !items.selfDestruction().active(),"arrival state");
    items.updateSelfDestruction(50000,true);
    check(items.selfDestruction().remaining()==remainder && inventory.cards()==cards,"retained state");
#endif
}

void routes()
{
    check(shuttle::refusal.sector==38 && shuttle::refusal.x==300 && shuttle::refusal.y==900 && shuttle::refusal.angle==0,"refusal location");
    const auto& base=interaction::original::lifts[19].routes[0];
    check(base.zone==22 && base.sector==1 && base.floor==shuttle::arrivalFloor,"existing floor route");
}

void sendAnswers(SDL_WindowID id, unsigned scenario, const std::atomic<bool>& done, bool& queued)
{
    const auto key = [&](SDL_Scancode code) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = id;
        event.key.scancode = code;
        if (!SDL_PushEvent(&event)) queued = false;
        event.type = SDL_EVENT_KEY_UP;
        if (!SDL_PushEvent(&event)) queued = false;
    };
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = id;
    if (!SDL_PushEvent(&focus)) queued = false;
    for (unsigned tick = 0; tick < 100 && !done; ++tick) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (tick == 5) {
            key(SDL_SCANCODE_ESCAPE);
            key(SDL_SCANCODE_I);
            key(SDL_SCANCODE_Z);
        }
        if (tick == 10 || tick == 30) {
            if ((tick == 10 && scenario == 0) || (tick == 30 && scenario == 1))
                key(SDL_SCANCODE_DOWN);
            key(SDL_SCANCODE_E);
        }
        if (tick == 35) key(SDL_SCANCODE_E);
    }
    if (!done && !extremis_test::pushQuit()) queued = false;
}

// The prompt can exit early. Join before checking the result or retiring the SDL window.
class PromptInput {
public:
    PromptInput(SDL_WindowID id, unsigned scenario, bool& queued)
        : worker_([this, id, scenario, &queued] { sendAnswers(id, scenario, done_, queued); }) {}
    ~PromptInput()
    {
        done_ = true;
        worker_.join();
    }

private:
    std::atomic<bool> done_{false};
    std::thread worker_;
};

void originalPrompts(const std::filesystem::path& directory)
{
    const auto lab = directory.parent_path() / "GAME.LAB";
    auto actual = game_lab::loadLevel(lab, 21).level;
    const auto walls=collision::staticWorld(actual);
    const auto closed = doors::closedDoors(actual);
    DoorControl control(walls,closed,actual);
    const auto& sector=actual.sectors.at(38);
    Camera before;
    before.x = sector.gx + 300;
    before.y = sector.gy + 900;
    before.angle = 3.14159265358979323846 / 2;
    before.sector = 38;
    const auto approach = [&](const char* description) {
        auto after = before;
        after.y += 30;
        control.constrainPlayer(before, after);
        check((actual.connectionStates.at(45) & 0x100) != 0, description);
    };
    approach("real door approach");
    for(unsigned i=0;i<61;++i) doors::dos::updateTable(actual.connectionStates,2);
    check(shuttle::trigger(actual,38),"real door phases");
    approach("real retry approach");
    const auto dest=game_lab::loadLevel(lab,22).level;
    check(dest.sectors.size()>1,"destination sector");

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    const extremis_test::SdlSession video(SDL_INIT_VIDEO, "SDL init");
    vortex::presentation::Display display;
    extremis_test::checkSdl(display.open({"boarding test", 320, 200}, extremis_test::defaultRenderer));
    auto* window = display.window();
    auto* renderer = display.renderer();
    const auto id = SDL_GetWindowID(window);
    // NO, YES/NO, missing-card acknowledgement, then eligibility in diagnostic builds.
#ifdef EXTREMIS_DEBUG_MENU
    constexpr unsigned scenarios = 4;
#else
    constexpr unsigned scenarios = 3;
#endif
    for (unsigned scenario = 0; scenario < scenarios; ++scenario) {
        ItemSession state;
        state.load(actual);
        player::Inventory inventory;
#ifdef EXTREMIS_DEBUG_MENU
        if (scenario == 3) {
            state.debugCompleteSecurities();
            std::uint16_t card = 0x5005;
            inventory.takeSupply(card);
        }
#endif
        shuttle::Session dialog;
        bool queued = true;
        StartupCreditsResult result;
        {
            const PromptInput input(id, scenario, queued);
            result = shuttle::prompt(window, renderer, directory, dialog, inventory, state);
        }
        check(queued, "Could not queue shuttle input");
        check(result == StartupCreditsResult::Continue, "resource prompt completion");
        check(dialog.step() == (scenario == 3 ? Step::Flight : Step::Refused), "SDL prompt route");
    }
}
} // namespace

int main(int argc, char** argv)
{
    try {
        auto level = doorPhases();
        boardingDecisions(level);
        routes();
        if (argc == 2) originalPrompts(argv[1]);
        std::cout << "Shuttle session tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
