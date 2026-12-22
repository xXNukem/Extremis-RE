#include "app/session/item_session.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>

#include <cstdint>

bool ItemSession::requestContextualAction(const Camera& camera, const collision::World& obstacles)
{
    if (busy() || !available_ || !world_ || !world_->target(camera,obstacles)) return false;
    take_ = true;
    return true;
}

bool ItemSession::handleEvent(const SDL_Event& event, std::uint32_t windowId, interaction::Point pointer)
{
    using vortex::input::ModalEvent;
    const auto transition=keysDown_.handle(event,windowId);
    if (transition==ModalEvent::focusLost) {
        discardRequests();
        resumeAnimation_=true;
        return false;
    }
    // Let ModalKeyboard track releases, but never queue actions or skip a use movie.
    if (interface_ && interface_->consumable) return true;
    if (transition == ModalEvent::pointer) {
        if (!modal()) return inventoryRequested_;
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT) {
            action_ = Action::Cancel;
        } else if (interface_->phase == interaction::Phase::Ready && action_ == Action::None) {
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
                event.button.clicks <= 1) {
                if (const auto choice = interaction::hitTest(*interface_, pointer)) {
                    if (interface_->inventoryUse) interface_->useSelection = *choice;
                    else interface_->selection = *choice;
                    action_ = Action::Confirm;
                }
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.y != 0) {
                const bool up = (event.wheel.y > 0) != (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
                action_ = up ? Action::Previous : Action::Next;
            }
        }
        return true;
    }
    if (transition==ModalEvent::ignored || transition==ModalEvent::focusGained) return false;
    if (transition==ModalEvent::invalidKey) return modal();
    const auto key=event.key.scancode;
    const bool gameplayAction=key==SDL_SCANCODE_E || key==SDL_SCANCODE_I ||
                              key==SDL_SCANCODE_Z || key==SDL_SCANCODE_X;
    if (transition==ModalEvent::release) return modal() || inventoryRequested_ || gameplayAction;
    if (transition==ModalEvent::repeat) return modal() || gameplayAction;
    if (!modal() && inventoryRequested_) {
        // I and Escape may arrive in one SDL pump before the opening update.
        if (key==SDL_SCANCODE_I || key==SDL_SCANCODE_ESCAPE)
            inventoryRequested_=take_=injector_=oxygen_=false;
        return true;
    }
    if (!modal() && take_ && key==SDL_SCANCODE_ESCAPE) { take_=false; return true; }
    if (modal()) {
        // Closing takes precedence over other keys queued in the same event pump.
        if (key==SDL_SCANCODE_ESCAPE || key==SDL_SCANCODE_BACKSPACE ||
            (key==SDL_SCANCODE_I && interface_->screen==interaction::Screen::Inventory))
            action_=Action::Cancel;
        else if (action_!=Action::Cancel) switch(key) {
        case SDL_SCANCODE_A: case SDL_SCANCODE_LEFT: action_=Action::Left; break;
        case SDL_SCANCODE_D: case SDL_SCANCODE_RIGHT: action_=Action::Right; break;
        case SDL_SCANCODE_W: case SDL_SCANCODE_UP: action_=Action::Up; break;
        case SDL_SCANCODE_S: case SDL_SCANCODE_DOWN: action_=Action::Down; break;
        case SDL_SCANCODE_E: case SDL_SCANCODE_SPACE:
            if (action_ == Action::None) action_ = Action::Confirm;
            break;
        default: break;
        }
        return true;
    }
    switch(key) {
    case SDL_SCANCODE_I: if (available_) inventoryRequested_=true; break;
    case SDL_SCANCODE_E: take_=true; break;
    case SDL_SCANCODE_Z: injector_=true; break;
    case SDL_SCANCODE_X: oxygen_=true; break;
    default: break;
    }
    return gameplayAction;
}
