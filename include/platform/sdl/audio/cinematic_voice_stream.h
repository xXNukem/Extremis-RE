#pragma once

#include "extremis/audio/audio_mixer.h"

#include <vortex/audio/sdl_player.h>
#include <array>
#include <vector>

namespace platform::sdl {

// Owns two independently cued voices mixed to one mono SDL stream.
class CinematicVoiceStream {
public:
    CinematicVoiceStream();
    ~CinematicVoiceStream();
    CinematicVoiceStream(const CinematicVoiceStream&) = delete;
    CinematicVoiceStream& operator=(const CinematicVoiceStream&) = delete;

    // Index zero is the stop sentinel. The caller opens the stream once.
    void open(audio::Bank bank, const char* title, float gain);
    void pause(bool paused);
    bool voice0Active();

    // Cue carries voice (0 or 1), sound (an index into the bank) and volume.
    // A batch is applied under one lock.
    template<class Cue>
    void cues(const std::vector<Cue>& cues);

private:
    bool lock();
    void unlock();
    void setCue(unsigned voice, unsigned sound, unsigned volume);
    static void feed(void* user, float* buffer, int frames);

    std::array<vortex::audio::Mixer, 2> mixers_;
    vortex::audio::OutputStream stream_;
};

} // namespace platform::sdl

#include "platform/sdl/audio/cinematic_voice_stream.tpp"
