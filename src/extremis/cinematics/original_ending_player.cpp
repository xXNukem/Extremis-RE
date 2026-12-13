#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>
#include <cstdint>
#include <filesystem>
#include "extremis/cinematics/original_ending_player.h"
#include "platform/sdl/audio/cinematic_voice_stream.h"
#include "platform/sdl/video/render_state.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {
audio::Bank loadVoices(const std::filesystem::path& directory)
{
    audio::Bank bank(1); // Index zero is the stop sentinel.
    using namespace original_ending;
    for (unsigned i = 1; i < static_cast<unsigned>(Sound::Count); ++i)
        bank.push_back({audio::loadSample(directory / soundFile(static_cast<Sound>(i))), 64, 0, 0});
    return bank;
}
} // namespace

StartupCreditsResult showOriginalEnding(SDL_Window* window,SDL_Renderer* renderer,
    const std::filesystem::path& directory,original_ending::EntryImage entry,float gain,std::function<bool(unsigned)> drawEntry) {
    try {
        original_ending::Presentation ending(original_ending::loadResources(directory),std::move(entry));
        platform::sdl::RenderState restore(renderer);
        vortex::presentation::FrameTarget output;
        if(!output.prepareLogical(renderer,320,200)) throw std::runtime_error(SDL_GetError());
        platform::sdl::CinematicVoiceStream audio;
        audio.open(loadVoices(directory), "Original ending", gain);
        SDL_Log("Original ending: nominal PIT/70 Hz retrace timing; Escape disabled (see ending.md)");
        vortex::input::WindowClock clock(SDL_GetWindowID(window),(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0,SDL_GetTicksNS());
        audio.pause(!clock.active());
        const auto status=clock.play({},
            [&] {return ending.scene()==original_ending::Scene::Done;},
            [](const SDL_Event&) {return true;}, // No key can skip FSEQ.
            [&](double elapsed) {ending.advance(elapsed);},
            [&] {
                audio.cues(ending.takeCues());
                const bool resident=drawEntry && (ending.scene()==original_ending::Scene::Gold ||
                    (ending.scene()==original_ending::Scene::Fseq1 && ending.phase()==original_ending::Phase::Frame &&
                     ending.pass()==1 && ending.frame()==0));
                return vortex::presentation::presentFrame(renderer,[&] {
                    return resident ? drawEntry(ending.displayedEntryTint()) : output.queue(&ending.pixels());
                });
            },
            [&](bool focused) {audio.pause(!focused);});
        if (status==vortex::input::PumpStatus::quit) return StartupCreditsResult::Quit;
        if (status==vortex::input::PumpStatus::failed) throw std::runtime_error(SDL_GetError());
        vortex::input::resetKeyboard(); // Explicit host boundary; no pending keys leak to a future caller.
        return StartupCreditsResult::Continue;
    } catch(const std::exception& e) {
        SDL_Log("Original ending failed: %s",e.what());
        return StartupCreditsResult::Error;
    }
}
