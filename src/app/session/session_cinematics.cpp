#include "extremis/render/first_person/camera/camera_start.h"
#include "app_session.h"
#include "extremis/world/door_control.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/audio/game_audio.h"
#include "extremis/gameplay/player/survival_session.h"
#include "extremis/cinematics/level22_communication.h"
#include "extremis/cinematics/original_shuttle_player.h"
#include "extremis/cinematics/original_ending_player.h"
#include "platform/sdl/input/player_input.h"
#include "app/session/shuttle_session.h"

#include <vortex/platform/sdl_presentation.h>
#include <vortex/input/sdl_input.h>
#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace app {
namespace {
void beginDoorSequence(GameAudio& audio, ItemSession& items, PlayerInput& input, DoorControl& doorControl)
{
    audio.stopEffects();
    items.clearInput();
    input.invalidateContext();
    doorControl.beginFrame(false);
    doorControl.rebuildWorld();
}

void endDoorSequence(enemies::System* enemies, SurvivalSession& survival, ItemSession& items, PlayerInput& input)
{
    if (enemies) enemies->clearPlayerImpact();
    survival.vitals().clearSuitFlashes();
    vortex::input::resetKeyboard();
    items.clearInput();
    input.invalidateContext();
}
} // namespace

StartupCreditsResult AppSession::playCommunication(SDL_Window* window, SDL_Renderer* renderer,
    const char* labPath, FirstPersonRenderer& firstPerson, GameAudio& gameAudio,
    PlayerInput& playerInput, DoorControl& doorControl, vortex::ActiveClock& sessionTime)
{
    beginDoorSequence(gameAudio, items, playerInput, doorControl);
    const auto result=communication::show(window,std::filesystem::u8path(labPath).parent_path()/"DATA",
        [&](const std::vector<std::uint32_t>& pixels) {
            return vortex::presentation::presentFrame(renderer,[&]{return firstPerson.drawFrame(pixels);});
        });
    // Communication changes the position and heading, preserving the player's posture.
    const auto position = cameraAtStart(data->level, communication::returnPosition);
    camera->x=position.x;camera->y=position.y;camera->angle=position.angle;
    camera->sector=position.sector;
    survival.clearMessages();
    endDoorSequence(enemySystem ? &*enemySystem : nullptr, survival, items, playerInput);
    doorControl.resetLevel();sessionTime.sample(SDL_GetTicks());
    return result;
}

StartupCreditsResult AppSession::playShuttle(SDL_Window* window, SDL_Renderer* renderer,
    const char* labPath, GameAudio& gameAudio, PlayerInput& playerInput,
    DoorControl& doorControl, std::optional<ItemSession::Travel>& shuttleTravel)
{
    beginDoorSequence(gameAudio, items, playerInput, doorControl);
    const auto directory = std::filesystem::u8path(labPath).parent_path() / "DATA";
    shuttle::Session boarding;
    auto result = shuttle::prompt(window, renderer, directory, boarding, survival.inventory(), items);
    if(result==StartupCreditsResult::Continue && boarding.step()==shuttle::Step::Flight) {
        result = showOriginalShuttle(window, renderer, directory, false, gameAudio.outputGain());
        if(result==StartupCreditsResult::Continue) {
            shuttleTravel=boarding.complete(result,items);
            survival.clearMessages();
            SDL_Log("Shuttle complete: destination level 23, sector 1, local (320,300), angle 0, floor %u",shuttle::arrivalFloor);
        }
    }
    if (!shuttleTravel) camera = cameraAtStart(data->level, shuttle::refusal);
    endDoorSequence(enemySystem ? &*enemySystem : nullptr, survival, items, playerInput);
    return result;
}

StartupCreditsResult AppSession::playVictory(SDL_Window* window, SDL_Renderer* renderer,
    const char* labPath, FirstPersonRenderer& firstPerson, GameAudio& gameAudio,
    PlayerInput& playerInput, DoorControl& doorControl, enemies::System& activeEnemies)
{
    gameAudio.stopEffects(); activeEnemies.takeSounds();
    items.clearInput(); playerInput.invalidateContext();
    doorControl.beginFrame(false);
    mapSession=original_map::Session{};
    original_ending::EntryImage entry;
    std::function<bool(unsigned)> drawEntry;
    if(firstPerson.hasResidentFrame()) drawEntry=[&](unsigned amount) { return firstPerson.drawResidentEntry({amount,{63,48,0}},0,true); };
    else entry.rgba=firstPerson.frame();
    return showOriginalEnding(window,renderer,
        std::filesystem::u8path(labPath).parent_path()/"DATA",std::move(entry),gameAudio.outputGain(),std::move(drawEntry));
}
}
