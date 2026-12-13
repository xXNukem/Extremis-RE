#include "extremis/cinematics/original_intro_player.h"
#include "extremis/cinematics/original_intro.h"
#include "extremis/cinematics/original_presentation.h"
#include "movie_player.h"
#include "platform/sdl/audio/cinematic_voice_stream.h"
#include "platform/sdl/input/startup_skip.h"
#include "platform/sdl/video/render_state.h"

#include <SDL3/SDL.h>
#include <vortex/core/frame_sequence.h>
#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>

#include <exception>
#include <filesystem>
#include <stdexcept>
#include <utility>

StartupCreditsResult showOriginalIntro(SDL_Window* window,SDL_Renderer* renderer,
                                      const std::filesystem::path& directory, float gain) {
    try {
        bool skipAtEntry=false;
        const auto id=SDL_GetWindowID(window);
        const auto handle=[&](const SDL_Event& event,bool& escape) {
            if (startupSkipRequested(event,id)) return false;
            if (event.type==SDL_EVENT_KEY_DOWN && event.key.windowID==id &&
                !event.key.repeat && event.key.scancode==SDL_SCANCODE_ESCAPE) escape=true;
            return true;
        };
        const auto entry=vortex::input::pollWindow(id,[&](const SDL_Event& e) {return handle(e,skipAtEntry);});
        if (entry!=vortex::input::PumpStatus::ready) return extremis::cinematics::finishMovie(entry);
        original_intro::Presentation intro(original_intro::loadResources(directory),skipAtEntry);
        SDL_Log("Original intro: PSEQ12 invalid-buffer sprite draw suppressed; host loop/RNG timing adapted (see introduction.md)");
        platform::sdl::RenderState restore(renderer);
        vortex::presentation::FrameTarget output;
        if(!output.prepareLogical(renderer,320,200)) throw std::runtime_error(SDL_GetError());
        platform::sdl::CinematicVoiceStream audio;
        try {
            using original_intro::Sound;
            audio.open(extremis::cinematics::loadVoices(directory, Sound::Barge, Sound::Count,
                                                        64, original_intro::soundFile),
                       "Original intro", gain);
        } catch (const std::exception& error) {
            SDL_Log("Original intro audio unavailable: %s", error.what());
        }
        audio.cues(intro.takeCues());
        if(skipAtEntry) { vortex::input::resetKeyboard(); return StartupCreditsResult::Continue; }
        vortex::input::WindowClock clock(id,(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0,SDL_GetTicksNS());
        audio.pause(!clock.active());
        vortex::FixedFrameClock host;
        bool escape=false;
        return extremis::cinematics::finishMovie(clock.play({},
            [&] {return intro.scene()==original_intro::Scene::Done;},
            [&](const SDL_Event& event) {return handle(event,escape);},
            [&](double elapsed) {
                // Unpaced compositions use adapted 60 Hz host pulses.
                if (const double pulse = host.takePulse(elapsed, 1.0 / (intro.unpaced() ? 60 : 70)); pulse > 0) {
                    intro.advance(pulse,std::exchange(escape,false),audio.voice0Active());
                    audio.cues(intro.takeCues());
                }
            },
            [&] {return output.present(&intro.pixels());},
            [&](bool focused) {audio.pause(!focused);}));
    } catch(const std::exception& e) {
        SDL_Log("Original intro failed: %s",e.what());
        return StartupCreditsResult::Error;
    }
}

// The pre-PSEQ block uses the same SDL texture/renderer-state infrastructure,
// but owns no audio and never changes the PSEQ controller.
StartupCreditsResult showOriginalPresentation(SDL_Window* window,SDL_Renderer* renderer,
                                             const std::filesystem::path& directory) {
    try {
        original_presentation::Presentation presentation(original_presentation::loadResources(directory));
        platform::sdl::RenderState restore(renderer);
        vortex::presentation::FrameTarget output;
        if(!output.prepareLogical(renderer,320,200)) throw std::runtime_error(SDL_GetError());
        const auto id = SDL_GetWindowID(window);
        vortex::input::WindowClock clock(id, (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0, SDL_GetTicksNS());
        bool key=false;
        vortex::input::ModalTiming timing;
        timing.advancePaused=true;
        return extremis::cinematics::finishMovie(clock.play(timing,
            [&] {return presentation.screen()==original_presentation::Screen::Done;},
            [&](const SDL_Event& event) {
                if (startupSkipRequested(event,id)) return false;
                // Escape advances a still card, never the whole block.
                if (event.type==SDL_EVENT_KEY_DOWN && event.key.windowID==id && !event.key.repeat) key=true;
                return true;
            },
            [&](double elapsed) {presentation.advance(elapsed,std::exchange(key,false));},
            [&] {return output.present(&presentation.pixels());},[](bool){}));
    } catch(const std::exception& e) {
        SDL_Log("Original startup presentation failed: %s",e.what());
        return StartupCreditsResult::Error;
    }
}
