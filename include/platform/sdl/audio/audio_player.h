#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include "extremis/audio/audio_mixer.h"
#include "vortex/audio/sdl_player.h"

namespace audio {
// Translate DSS resources and native playback flags at the game boundary.
class Player : private vortex::audio::Player {
    using Backend = vortex::audio::Player;
public:
    Player() : Backend(mixerConfig) {}
    bool open(const std::filesystem::path& bank, std::string& error, bool single = false);
    bool play(std::size_t id, bool repeat = false, Playback playback = Playback::Native);
    std::size_t effectCount() const { return sampleCount(); }
    using Backend::close;
    using Backend::trigger;
    using Backend::stop;
    using Backend::stopAll;
    using Backend::setVolume;
    using Backend::pause;
    using Backend::activeVoices;
    using Backend::playing;
    using Backend::statistics;
};
} // namespace audio
