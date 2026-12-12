#include <array>
#include <cstdint>
#include "platform/sdl/audio/cinematic_voice_stream.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <utility>

namespace platform::sdl {

CinematicVoiceStream::CinematicVoiceStream()
    : channels_(audio::mixerConfig)
{
}

CinematicVoiceStream::~CinematicVoiceStream() = default;

void CinematicVoiceStream::open(audio::Bank bank, const char* title, float gain)
{
    channels_.setSamples(audio::mixerSamples(std::move(bank)));
    std::string error;
    if (!stream_.open(audio::sampleRate, gain, feed, this, error))
        SDL_Log("%s audio: %s", title, error.c_str());
}

void CinematicVoiceStream::setCue(unsigned voice, unsigned sound, unsigned volume)
{
    auto options=audio::playbackOptions(false,audio::Playback::Native);
    options.gain=static_cast<std::uint8_t>(volume)/64.f;
    channels_.replace(voice,sound ? std::optional<std::size_t>(sound) : std::nullopt,options);
}

bool CinematicVoiceStream::voice0Active()
{
    bool active=false;
    stream_.withLock([&]{active=channels_.active(0);});
    return active;
}

void CinematicVoiceStream::pause(bool paused)
{
    stream_.pause(paused);
}

void CinematicVoiceStream::feed(void* user, float* buffer, int frames)
{
    auto& self = *static_cast<CinematicVoiceStream*>(user);
    if (frames>0) self.channels_.render(buffer,static_cast<std::size_t>(frames));
}
} // namespace platform::sdl
