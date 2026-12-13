#include <cstdint>
#include "app/session/map_session.h"
#include "extremis/gameplay/player/survival_session.h"
#include <SDL3/SDL.h>

namespace original_map {
void Session::beginFrame(unsigned zone)
{
    transitioned_=false;
    if (zone_!=zone) { state_.reset(); marker_.reset(); keys_.clear(); transitioned_=true; }
    zone_=zone;
}
bool Session::handleEvent(const SDL_Event& e, std::uint32_t windowId, const Camera* camera,
                         bool gameplay, bool transferred, bool blocked, bool available,
                         SurvivalSession& player)
{
    using vortex::input::ModalEvent;
    const auto transition=keys_.handle(e,windowId);
    if (transition==ModalEvent::focusGained) {
        if (modal()) transitioned_=true; // Discard the unfocused interval of the marker clock.
        return false;
    }
    if (transition==ModalEvent::ignored || transition==ModalEvent::focusLost) return false;
    if (transition==ModalEvent::pointer || transition==ModalEvent::invalidKey) return blocksSimulation();
    const auto key=e.key.scancode;
    const bool opening=key==SDL_SCANCODE_TAB || key==SDL_SCANCODE_SEMICOLON;
    if (transition==ModalEvent::release) return blocksSimulation() || opening;
    if (modal()) {
        if ((opening || key==SDL_SCANCODE_SPACE) && transition==ModalEvent::press) {
            state_.reset(); transitioned_=true;
        }
        return true;
    }
    if (transitioned_) return true;
    if (!opening) return false;
    if (transition!=ModalEvent::press || !gameplay || !camera || !player.alive()) return true;
    if (blocked) player.postMessage(messages::Id::MapBlocked);
    else if (!transferred) player.postMessage(messages::Id::MapUnavailable);
    else if (!available || zone_>=levelCount) SDL_Log("Original map resources unavailable; map remains closed.");
    else if (placement(1,1,*camera)) {
        player.clearMessages();
        state_=State{zone_,*camera,false}; marker_.reset(); transitioned_=true;
    }
    return true;
}
void Session::update(double seconds, bool focused)
{
    if (!state_ || transitioned_ || !focused) return;
    // Original strict >20 at 160 nominal ticks/s: 21 ticks per toggle.
    // Retain remainder for render-rate independence instead of DOS polling overshoot.
    marker_.advanceScaled(seconds,160);
    state_->markerVisible=marker_.reached(1,1e-9);
}
}

namespace original_map {
void Session::clearInput()
{
    keys_.clear();
}

bool Session::modal() const
{
    return state_.has_value();
}

bool Session::blocksSimulation() const
{
    return modal() || transitioned_;
}

const State* Session::state() const
{
    return state_?&*state_:nullptr;
}
} // namespace original_map
