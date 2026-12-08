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
// One explicitly owned cinematic voice, using the existing DSS reader and mixer.
class ShuttleAudio {
public:
    ShuttleAudio(const std::filesystem::path& directory, float gain)
        : mixer_(audio::mixerConfig) {
        {
            audio::Bank bank(1); // index zero is the stop sentinel, never played
            for(unsigned i=0;i<10;++i)
                bank.push_back({audio::loadSample(directory/original_shuttle::stage(static_cast<original_shuttle::Scene>(i)).sound),48,0,0});
            mixer_.setSamples(audio::mixerSamples(std::move(bank)));
        }
        std::string error;
        if (!output_.open(audio::sampleRate, gain, [](void* context, float* buffer, int frames) {
            static_cast<vortex::audio::Mixer*>(context)->render(buffer, frames);
        }, &mixer_, error)) SDL_Log("Original shuttle audio: %s", error.c_str());
    }
    void cues(const std::vector<int>& cues) {
        if(!output_.lock()) return;
        for(const auto& c:cues) {
            auto& m=mixer_;m.clear();
            if(c>=0) m.play(unsigned(c)+1);
        }
        output_.unlock();
    }
    void pause(bool paused) {
        output_.pause(paused);
    }
private:
    vortex::audio::Mixer mixer_;
    vortex::audio::OutputStream output_;
};
}
StartupCreditsResult showOriginalShuttle(SDL_Window* window,SDL_Renderer* renderer,
    const std::filesystem::path& directory,bool inheritedAnmEscape,float gain) {
    try {
        original_shuttle::Presentation ending(original_shuttle::loadResources(directory),inheritedAnmEscape);
        platform::sdl::RenderState restore(renderer);
        if(!SDL_SetRenderLogicalPresentation(renderer,320,200,SDL_LOGICAL_PRESENTATION_LETTERBOX) ||
           !SDL_SetRenderScale(renderer,1,1)) throw std::runtime_error(SDL_GetError());
        auto texture=vortex::presentation::createFrameTexture(renderer,320,200,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,SDL_SCALEMODE_NEAREST,std::nullopt);
        if(!texture) throw std::runtime_error(SDL_GetError());
        ShuttleAudio audio(directory,gain);
        SDL_Log("Original shuttle: nominal PIT, 70 Hz retrace and adapted 70 Hz CPU composition (see elevator-cinematics.md)");
        bool focused=(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0;
        audio.pause(!focused);
        const auto id=SDL_GetWindowID(window);
        auto previous=SDL_GetTicksNS();
        while(ending.scene()!=original_shuttle::Scene::Done) {
            SDL_Event event;bool escape=false;
            while(SDL_PollEvent(&event)) {
                if(event.type==SDL_EVENT_QUIT || (event.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID==id))
                    return StartupCreditsResult::Quit;
                if(event.type==SDL_EVENT_KEY_DOWN && event.key.key==SDLK_ESCAPE) escape=true;
                if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST && event.window.windowID==id) {focused=false;audio.pause(true);}
                if(event.type==SDL_EVENT_WINDOW_FOCUS_GAINED && event.window.windowID==id) {focused=true;audio.pause(false);}
            }
            const auto now=SDL_GetTicksNS();
            if(focused) ending.advance(double(now-previous)/1e9,escape);
            previous=now;audio.cues(ending.takeCues());
            if(!SDL_SetRenderDrawColor(renderer,0,0,0,255) || !SDL_RenderClear(renderer) ||
               !vortex::presentation::drawFrame(renderer,texture.get(),ending.pixels().data(),320*sizeof(std::uint32_t)) || !SDL_RenderPresent(renderer))
                throw std::runtime_error(SDL_GetError());
            SDL_Delay(1);
        }
        SDL_ResetKeyboard(); // Explicit host boundary; no pending keys leak to a future caller.
        return StartupCreditsResult::Continue;
    } catch(const std::exception& e) {
        SDL_Log("Original shuttle failed: %s",e.what());
        return StartupCreditsResult::Error;
    }
}
