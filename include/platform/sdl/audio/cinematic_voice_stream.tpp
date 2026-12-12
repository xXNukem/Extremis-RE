#pragma once

#include <vector>
namespace platform::sdl {

template<class Cue>
void CinematicVoiceStream::cues(const std::vector<Cue>& cues)
{
    stream_.control(cues,[&](const auto& cue) {
        setCue(cue.voice, static_cast<unsigned>(cue.sound), cue.volume);
    });
}

} // namespace platform::sdl
