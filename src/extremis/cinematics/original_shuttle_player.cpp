#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>
#include <vortex/audio/sdl_player.h>
#include <cstdint>
#include <filesystem>
#include <vector>
#include "extremis/cinematics/original_shuttle_player.h"
#include "extremis/cinematics/original_shuttle.h"
#include "extremis/audio/audio_mixer.h"
#include "platform/sdl/video/render_state.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {
// Native -1 stops the single voice; scene c uses bank entry c+1.
class ShuttleAudio : private vortex::audio::ChannelPlayer<1> {
public:
    ShuttleAudio(const std::filesystem::path& directory, float gain)
        : ChannelPlayer(audio::mixerConfig) {
        audio::Bank bank(1);
        for(unsigned i=0;i<10;++i)
            bank.push_back({audio::loadSample(directory/original_shuttle::stage(static_cast<original_shuttle::Scene>(i)).sound),48,0,0});
        std::string error;
        if (!open(audio::sampleRate,gain,audio::mixerSamples(std::move(bank)),error))
            SDL_Log("Original shuttle audio: %s",error.c_str());
    }
    void cues(const std::vector<int>& cues) {
        ChannelPlayer::cues(cues,[](int c) {
            return vortex::audio::ChannelCue{0,c>=0 ? std::optional<std::size_t>(unsigned(c)+1) : std::nullopt};
        });
    }
    using ChannelPlayer::pause;
};
}
StartupCreditsResult showOriginalShuttle(SDL_Window* window,SDL_Renderer* renderer,
    const std::filesystem::path& directory,bool inheritedAnmEscape,float gain) {
    try {
        original_shuttle::Presentation ending(original_shuttle::loadResources(directory),inheritedAnmEscape);
        platform::sdl::RenderState restore(renderer);
        vortex::presentation::FrameTarget output;
        if(!output.prepareLogical(renderer,320,200)) throw std::runtime_error(SDL_GetError());
        ShuttleAudio audio(directory,gain);
        SDL_Log("Original shuttle: nominal PIT, 70 Hz retrace and adapted 70 Hz CPU composition (see elevator-cinematics.md)");
        vortex::input::WindowClock clock(SDL_GetWindowID(window),(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0,SDL_GetTicksNS());
        audio.pause(!clock.active());
        bool escape=false;
        const auto status=clock.play({},
            [&] {return ending.scene()==original_shuttle::Scene::Done;},
            [&](const SDL_Event& event) {
                if (event.type==SDL_EVENT_KEY_DOWN && event.key.key==SDLK_ESCAPE) escape=true;
                return true;
            },
            [&](double elapsed) {ending.advance(elapsed,escape);},
            [&] {
                escape=false;
                audio.cues(ending.takeCues());
                return output.present(&ending.pixels());
            },
            [&](bool focused) {audio.pause(!focused);});
        if (status==vortex::input::PumpStatus::quit) return StartupCreditsResult::Quit;
        if (status==vortex::input::PumpStatus::failed) throw std::runtime_error(SDL_GetError());
        vortex::input::resetKeyboard(); // Explicit host boundary; no pending keys leak to a future caller.
        return StartupCreditsResult::Continue;
    } catch(const std::exception& e) {
        SDL_Log("Original shuttle failed: %s",e.what());
        return StartupCreditsResult::Error;
    }
}
