#pragma once

#include "extremis/audio/audio_mixer.h"

#include <vortex/audio/sdl_player.h>
#include <vector>

namespace platform::sdl {

// Owns two independently cued voices mixed to one mono SDL stream.
class CinematicVoiceStream {
public:
    CinematicVoiceStream() = default;
    CinematicVoiceStream(const CinematicVoiceStream&) = delete;
    CinematicVoiceStream& operator=(const CinematicVoiceStream&) = delete;

    // Index zero is the stop sentinel. The caller opens the stream once.
    void open(audio::Bank bank, const char* title, float gain);
    void pause(bool paused) { player_.pause(paused); }
    bool voice0Active() { return player_.active(0); }

    // Cue carries voice (0 or 1), sound (an index into the bank) and volume.
    // A batch is applied under one lock.
    template<class Cue>
    void cues(const std::vector<Cue>& cues);

private:
    vortex::audio::ChannelPlayer<2> player_{audio::mixerConfig};
};

} // namespace platform::sdl

#include "platform/sdl/audio/cinematic_voice_stream.tpp"
