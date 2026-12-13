#include "platform/sdl/input/player_input.h"

#include <SDL3/SDL.h>
#include <cmath>

namespace {
player::Input classicInput(const vortex::input::ModalKeyboard& keys)
{
    // DOS resolves opposite arrows in favour of Down and Right.
    const double forward = keys[SDL_SCANCODE_DOWN] ? -1.0 : static_cast<double>(keys[SDL_SCANCODE_UP]);
    const double turn = keys[SDL_SCANCODE_RIGHT] ? -1.0 : static_cast<double>(keys[SDL_SCANCODE_LEFT]);
    return {forward, 0, turn, 0, keys[SDL_SCANCODE_LALT], keys[SDL_SCANCODE_SPACE]};
}

player::Input modernInput(const vortex::input::SDLInput& devices, double mouseX)
{
    const auto axis = [&](SDL_Scancode positive, SDL_Scancode negative) {
        return static_cast<double>(devices.keyDown(positive)) - static_cast<double>(devices.keyDown(negative));
    };
    return {axis(SDL_SCANCODE_W, SDL_SCANCODE_S),
            axis(SDL_SCANCODE_D, SDL_SCANCODE_A),
            axis(SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT),
            mouseX,
            devices.keyDown(SDL_SCANCODE_LSHIFT) || devices.keyDown(SDL_SCANCODE_RSHIFT),
#ifdef __APPLE__
            vortex::input::secondaryFunctionHeld()};
#else
            devices.keyDown(SDL_SCANCODE_LCTRL)};
#endif
}
} // namespace

PlayerInput::PlayerInput(SDL_Window* window, DoorControl& doors)
    : devices_(window, {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_A,
          SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT,
          SDL_SCANCODE_LALT, SDL_SCANCODE_RALT, SDL_SCANCODE_LCTRL}, SDL_BUTTON_LEFT),
      doors_(doors) {}

bool PlayerInput::handleEvent(const SDL_Event& event, bool gameplay)
{
    if (classicControls_) {
        using vortex::input::ModalEvent;
        if ((event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_KEY_UP) && event.key.repeat) return false;
        const auto transition=classicKeys_.handle(event,devices_.windowId(),gameplay);
        if (transition==ModalEvent::focusLost || transition==ModalEvent::focusGained)
            invalidateContext();
        if (transition!=ModalEvent::press && transition!=ModalEvent::release) return false;
        // macOS can reserve Ctrl+Up for Mission Control.
        return classicFire_.update(classicKeys_[SDL_SCANCODE_RETURN] ||
            (classicKeys_[SDL_SCANCODE_LCTRL] && classicKeys_[SDL_SCANCODE_UP]));
    }

    devices_.handleEvent(event, gameplay);
#ifdef EXTREMIS_DEBUG_MENU
    // Even multiple Debug F8 toggles in one event pump must discard accumulated motion.
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == devices_.windowId() &&
        event.key.scancode == SDL_SCANCODE_F8 && !event.key.repeat)
        devices_.requestCaptureReset();
#endif
    return false;
}

void PlayerInput::setClassicControls(bool classic)
{
    if (classicControls_ == classic) return;
    if (classic) releaseRelativeMouse();
    classicControls_ = classic;
    invalidateContext();
}

void PlayerInput::suppressClassicFire()
{
    classicFire_.suppress();
}

bool PlayerInput::update(Camera* camera, bool view3D, double seconds, bool deferMovement)
{
    footsteps_ = 0;
    movementDistance_ = 0;
    running_ = false;

    if (classicControls_) {
        if (!camera || !view3D || !devices_.focused()) {
            invalidateContext();
            return true;
        }
        classicKeys_.focus(true);
        input_ = classicInput(classicKeys_);
    } else {
        using CaptureStatus = vortex::input::SDLInput::CaptureStatus;
        const auto sample = devices_.updateSampled(camera && view3D);
        if (sample.status == CaptureStatus::Failed) return false;
        if (!camera || sample.status != CaptureStatus::Ready) return true;
        input_ = modernInput(devices_, sample.dx);
    }

    if (!deferMovement) move(*camera, seconds, false);
    return true;
}

void PlayerInput::move(Camera& camera, double seconds, bool blocked, const player::MovementConstraint& constrain)
{
    if (!fireReady()) return;
    input_.blockMovement = blocked;
    const double beforeX = camera.x, beforeY = camera.y;
    footsteps_ += player::update(camera, input_, seconds, settings_, &doors_.staticWorld(),
                                 audioEnabled_, constrain, objectConstraint_);
    input_.mouseX = 0; // Consume relative motion once, even across ticks.
    running_ = !blocked && input_.run && camera.postureHeight >= Camera::runHeight &&
               (input_.forward != 0 || input_.right != 0);
    movementDistance_ += std::hypot(camera.x - beforeX, camera.y - beforeY);
}

void PlayerInput::recoil(Camera& camera, const player::MovementConstraint& constrain)
{
    player::recoil(camera,doors_.staticWorld(),settings_.collision,objectConstraint_,constrain);
    running_=false;
}

double PlayerInput::movementDistance() const { return movementDistance_; }

bool PlayerInput::running() const { return running_; }

player::FireTrigger PlayerInput::takeFireTrigger()
{
    return classicControls_ ? classicFire_.take(classicKeys_.focused()) : devices_.takeButton();
}

void PlayerInput::invalidateContext()
{
    devices_.invalidateContext();
    classicKeys_.focus(false);
    classicFire_.reset();
}

void PlayerInput::rebindWindow(SDL_Window* window)
{
    devices_.rebindWindow(window);
    invalidateContext();
}

void PlayerInput::releaseRelativeMouse()
{
    devices_.releaseRelativeMouse();
}

void PlayerInput::setAudioEnabled(bool enabled)
{
    audioEnabled_ = enabled;
}

void PlayerInput::setObjectConstraint(const player::MovementConstraint& constraint)
{
    objectConstraint_ = constraint;
}

unsigned PlayerInput::footsteps() const
{
    return footsteps_;
}

bool PlayerInput::fireReady() const
{
    return classicControls_ ? classicKeys_.focused() : devices_.ready();
}
