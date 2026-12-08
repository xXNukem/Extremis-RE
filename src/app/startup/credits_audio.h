#pragma once

#include <vortex/audio/sdl_player.h>

namespace startup_credits {
class CreditsAudio {
public:
    CreditsAudio() = default;
    CreditsAudio(const CreditsAudio&) = delete;
    CreditsAudio& operator=(const CreditsAudio&) = delete;
    ~CreditsAudio() = default;

    void start(float gain);
    void setFocused(bool focused);

private:
    vortex::audio::OutputStream stream;
};
}
