#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>
#include <cstdint>
#include <filesystem>
#include "extremis/cinematics/original_elevator_player.h"
#include "extremis/cinematics/original_elevator.h"
#include "extremis/audio/game_audio.h"
#include <SDL3/SDL.h>
#include <memory>
#include <stdexcept>

namespace {
struct ElevatorSession {
    vortex::presentation::RenderState presentation;
    GameAudio& audio;
    ~ElevatorSession() { audio.stopEffects(); vortex::input::resetKeyboard(); }

};
}
StartupCreditsResult showOriginalElevator(SDL_Window* window,SDL_Renderer* renderer,
    const std::filesystem::path& directory,int delta,GameAudio& audio) {
    try {
        original_elevator::Presentation presentation(original_elevator::loadResources(directory),delta);
        ElevatorSession restore{vortex::presentation::RenderState(renderer),audio};
        vortex::presentation::FrameTarget output;
        if(!output.prepareLogical(renderer,320,200)) throw std::runtime_error(SDL_GetError());
        audio.stopEffects();
        const auto id=SDL_GetWindowID(window);
        vortex::input::WindowClock clock(id,SDL_GetKeyboardFocus()==window,SDL_GetTicksNS());
        bool motor=false;
        // Nominal 70 Hz. Escape cannot skip or commit travel.
        const auto status=clock.play({1000000000/70},
            [&] {return presentation.phase()==original_elevator::Phase::Done;},
            [](const SDL_Event&) {return true;},
            [&](double) {
                presentation.step();
                if (presentation.motor()!=motor) {
                    motor=presentation.motor();
                    if (motor) audio.elevatorMotor(); else audio.stopEffects();
                }
            },
            [&] {return output.present(&presentation.pixels());},
            [&](bool focused) {if (!focused) { audio.stopEffects(); motor=false; }});
        if (status==vortex::input::PumpStatus::quit) return StartupCreditsResult::Quit;
        if (status==vortex::input::PumpStatus::failed) throw std::runtime_error(SDL_GetError());
        return StartupCreditsResult::Continue;
    } catch(const std::exception& error) {
        SDL_Log("Original elevator failed: %s",error.what());
        return StartupCreditsResult::Error;
    }
}
