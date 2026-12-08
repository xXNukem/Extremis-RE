#include <array>
#include <cstdint>
#include "platform/sdl/audio/cinematic_voice_stream.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <utility>

namespace platform::sdl {

CinematicVoiceStream::CinematicVoiceStream()
    : mixers_{vortex::audio::Mixer(audio::mixerConfig), vortex::audio::Mixer(audio::mixerConfig)}
{
}

CinematicVoiceStream::~CinematicVoiceStream() = default;

void CinematicVoiceStream::open(audio::Bank bank, const char* title, float gain)
{
    auto samples = audio::mixerSamples(std::move(bank));
    mixers_[0].setSamples(samples);
    mixers_[1].setSamples(std::move(samples));
    std::string error;
    if (!stream_.open(audio::sampleRate, gain, feed, this, error))
        SDL_Log("%s audio: %s", title, error.c_str());
}

bool CinematicVoiceStream::lock()
{
    return stream_.lock();
}

void CinematicVoiceStream::unlock()
{
    stream_.unlock();
}

void CinematicVoiceStream::setCue(unsigned voice, unsigned sound, unsigned volume)
{
    auto& mixer = mixers_[voice];
    mixer.clear();
    if (sound) {
        auto options = audio::playbackOptions(false, audio::Playback::Native);
        options.gain = static_cast<std::uint8_t>(volume) / 64.0f;
        mixer.play(sound, options);
    }
}

bool CinematicVoiceStream::voice0Active()
{
    if (!lock()) return false;
    const bool active = mixers_[0].active() != 0;
    unlock();
    return active;
}

void CinematicVoiceStream::pause(bool paused)
{
    stream_.pause(paused);
}

void CinematicVoiceStream::feed(void* user, float* buffer, int frames)
{
    auto& self = *static_cast<CinematicVoiceStream*>(user);
    std::array<float, 512> second{};
    while (frames > 0) {
        const int count = std::min(frames, int(second.size()));
        self.mixers_[0].render(buffer, count);
        self.mixers_[1].render(second.data(), count);
        vortex::audio::addSaturated(buffer,second.data(),count);
        frames -= count;
        buffer += count;
    }
}
} // namespace platform::sdl
