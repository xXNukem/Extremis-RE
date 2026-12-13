#include <vortex/core/rational_time.h>
#include <functional>
#include <cstdint>
#include <filesystem>
#include <vector>
#include "extremis/cinematics/level22_communication.h"
#include <SDL3/SDL.h>
#include <vortex/input/sdl_input.h>
#include <exception>

namespace communication {
StartupCreditsResult show(SDL_Window* window,const std::filesystem::path& directory,
    const std::function<bool(const std::vector<std::uint32_t>&)>& present) {
    struct ClearInput {
        ~ClearInput() {vortex::input::resetKeyboard(vortex::input::Discard::keys);}
    } clear;
    try {
        Presentation presentation(loadResources(directory));
        vortex::input::ModalKeyboard held(SDL_GetKeyboardFocus()==window);
        using vortex::input::ReleaseGate;
        ReleaseGate action({SDL_SCANCODE_E,SDL_SCANCODE_SPACE},ReleaseGate::Mode::onEntry);
        const auto id=SDL_GetWindowID(window);
        vortex::input::WindowClock clock(SDL_GetWindowID(window),held.focused(),SDL_GetTicksNS());
        SDL_Log("Level22 communication: nominal PIT/70 Hz presentation; DOS timing comparison pending");
        bool pressed=false;
        int choice=0;
        const auto status=clock.play({},
            [&] {return presentation.phase()==Phase::Done;},
            [&](const SDL_Event& event) {
                const bool accepted=action.handle(event,id);
                if ((event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_KEY_UP) && event.key.windowID==id) {
                    const auto k=event.key.scancode;
                    if (held.update(k,event.type==SDL_EVENT_KEY_DOWN,event.key.repeat)) {
                        if (k==SDL_SCANCODE_UP || k==SDL_SCANCODE_W) choice=1;
                        if (k==SDL_SCANCODE_DOWN || k==SDL_SCANCODE_S) choice=-1;
                        if (accepted && (presentation.phase()==Phase::Choice || presentation.phase()==Phase::Acknowledge))
                            pressed=true;
                    }
                }
                return true;
            },
            [&](double elapsed) {
                Input input;
                input.choice=choice?choice:held.any({SDL_SCANCODE_UP,SDL_SCANCODE_W})?1:
                             held.any({SDL_SCANCODE_DOWN,SDL_SCANCODE_S})?-1:0;
                input.action=pressed || action.held(held);
                input.escape=held[SDL_SCANCODE_ESCAPE];
                presentation.advance(elapsed,input);
            },
            [&] {
                choice=0;
                pressed=false;
                return present(presentation.pixels());
            },
            [&](bool focused) {held.focus(focused);});
        if (status==vortex::input::PumpStatus::quit) return StartupCreditsResult::Quit;
        if (status==vortex::input::PumpStatus::failed) return StartupCreditsResult::Error;
        return StartupCreditsResult::Continue;
    } catch(const std::exception& error) {
        SDL_Log("Level22 communication failed: %s",error.what());return StartupCreditsResult::Error;
    }
}
}
