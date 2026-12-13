#pragma once
#include "extremis/ui/original_map.h"

#include <vortex/input/sdl_input.h>
#include <vortex/core/frame_sequence.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>

#include <cstdint>
#include <optional>

class SurvivalSession;
namespace original_map {
constexpr bool toggleKey(SDL_Scancode key)
{
    return key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_SEMICOLON;
}

class Session {
public:
    void beginFrame(unsigned zone);
    bool handleEvent(const SDL_Event& event, std::uint32_t windowId, const Camera* camera,
                     bool gameplay, bool transferred, bool blocked, bool resourcesAvailable,
                     SurvivalSession& player);
    void update(double seconds, bool focused);
    void clearInput();
    bool modal() const;
    bool blocksSimulation() const;
    const State* state() const;
private:
    std::optional<State> state_;
    unsigned zone_=0;
    vortex::LoopClock marker_{2,21,0};
    bool transitioned_=false;
    vortex::input::ModalKeyboard keys_{true,vortex::input::ModalKeyboard::Focus::external};
};
}
