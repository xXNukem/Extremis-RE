#pragma once
#include <vortex/core/frame_sequence.h>
#include <vortex/input/sdl_input.h>
#include <cstddef>
#include <optional>
#include <vector>
#include "extremis/gameplay/items/level_items.h"
#include "extremis/gameplay/player/self_destruction.h"
#include "extremis/ui/original_interactions.h"
#include <cstdint>
#include <array>
#include <SDL3/SDL_scancode.h>

union SDL_Event;
class SurvivalSession;
class GameAudio;
class DoorControl;

class ItemSession {
public:
    struct ElevatorTravel { unsigned lift,sourceFloor,destinationFloor; };
    struct Travel {
        unsigned zone;
        game_lab::PlayerStart arrival;
        // Absent for Debug/restart; captured only after route permission succeeds.
        std::optional<ElevatorTravel> elevator{};
    };
    std::optional<Travel> takeTravel();
    bool takeBombPlacement();
    void load(const game_lab::Level& level);
    void storePanelContents(game_lab::Level& level) const;
    // Returns true when the modal interface owns this event.
    bool handleEvent(const SDL_Event& event, std::uint32_t windowId, interaction::Point pointer = {});
    bool requestContextualAction(const Camera& camera, const collision::World& obstacles);
    void update(const Camera* camera, bool active, const collision::World& obstacles,
                SurvivalSession& player, GameAudio& audio, DoorControl* security = nullptr, double seconds = 1.0/70.0,
                bool enemyInConnectedSet = false, bool ignoreLockerCodes = false);
    bool modal() const;
    bool securitiesComplete() const;
    unsigned completedSecurities() const;
    void finishEvacuation();
    const SelfDestruction& selfDestruction() const;
    bool updateSelfDestruction(std::uint16_t ticks,bool simulationActive);
#ifdef EXTREMIS_DEBUG_MENU
    void debugCompleteSecurities(); // Explicit diagnostic, never called by travel.
    void debugShortenDestruction();
#endif
    bool planTransferred() const;
    bool planTransferred(unsigned zone) const;
    void resetPlans(); // New game, not level switching.
    bool busy() const;
    bool inventoryRequested() const { return inventoryRequested_; }
    void clearInput();
    const interaction::State* interfaceState() const;
    void finishUseMovie();
    void setAvailable(bool available);
private:
    enum class Action { None, Left, Right, Up, Down, Previous, Next, Confirm, Cancel };
    std::optional<items::World> world_;
    std::optional<std::size_t> panel_;
    std::optional<interaction::State> interface_;
    std::optional<std::uint16_t> accessCode_;
    std::vector<std::uint16_t> codeTargets_;
    bool available_ = true;
    std::array<bool,30> authorizedZones_{};
    std::array<bool,30> plans_{};
    std::array<bool,16> securities_{};
    SelfDestruction selfDestruction_;
    unsigned completedSecurities_=0;
    unsigned zone_ = 0;
    std::size_t sectorCount_ = 0;
    std::optional<Travel> travel_;
    bool take_ = false, injector_ = false, oxygen_ = false;
    bool bombPlacement_ = false;
    bool inventoryRequested_ = false;
    Action action_ = Action::None;
    unsigned blink_ = 0;
    vortex::FramePlayback animation_;
    bool quickUse_ = false;
    vortex::FixedFrameClock planClock_;
    bool resumeAnimation_ = false;
    std::optional<std::uint16_t> pendingCard_;
    void startPhase(interaction::Phase phase);
    bool useConsumable(SurvivalSession& player, interaction::Consumable item, std::optional<unsigned> slot = {});
    void closePanel(GameAudio& audio);
    bool animate(double seconds, SurvivalSession& player, GameAudio& audio, DoorControl* security);
    void finishPhase(SurvivalSession& player, GameAudio& audio, DoorControl* security);
    void usePendingCard(SurvivalSession& player, GameAudio& audio, DoorControl* security);
    vortex::input::ModalKeyboard keysDown_{true,vortex::input::ModalKeyboard::Focus::external};
    void discardRequests();
    void open(std::size_t index, SurvivalSession& player, GameAudio& audio, DoorControl* security,
              bool ignoreLockerCodes);
    void showContents(const SurvivalSession& player);
    void navigate(Action action);
    void scroll(bool previous);
    void confirm(SurvivalSession& player, GameAudio& audio, const Camera& camera);
    void confirmCode();
    void confirmCard(SurvivalSession& player, GameAudio& audio);
    void confirmElevator(GameAudio& audio);
    void confirmContents(SurvivalSession& player, GameAudio& audio);
    void showCode();
    void refreshInventory(const SurvivalSession& player);
    void confirmInventory(SurvivalSession& player, const Camera& camera);
};
