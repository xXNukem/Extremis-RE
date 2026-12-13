#include "platform/sdl/audio/cinematic_voice_stream.h"

#include <SDL3/SDL.h>
#include <string>
#include <utility>

namespace platform::sdl {

void CinematicVoiceStream::open(audio::Bank bank, const char* title, float gain)
{
    std::string error;
    if (!player_.open(audio::sampleRate,gain,audio::mixerSamples(std::move(bank)),error))
        SDL_Log("%s audio: %s",title,error.c_str());
}
} // namespace platform::sdl
