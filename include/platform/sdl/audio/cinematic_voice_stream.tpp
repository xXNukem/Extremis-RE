#pragma once

#include <vector>
namespace platform::sdl {

template<class Cue>
void CinematicVoiceStream::cues(const std::vector<Cue>& cues)
{
    player_.cues(cues,[](const auto& cue) {
        const auto sound=static_cast<unsigned>(cue.sound);
        auto options=audio::playbackOptions(false,audio::Playback::Native);
        options.gain=static_cast<std::uint8_t>(cue.volume)/64.f;
        return vortex::audio::ChannelCue{static_cast<unsigned>(cue.voice),
            sound ? std::optional<std::size_t>(sound) : std::nullopt,options};
    });
}

} // namespace platform::sdl
