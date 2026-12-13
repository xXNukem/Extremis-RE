#pragma once

#include "extremis/cinematics/playback_result.h"
#include "extremis/resources/audio_data.h"

#include <SDL3/SDL_error.h>
#include <vortex/input/sdl_input.h>

#include <cstdint>
#include <filesystem>
#include <stdexcept>

namespace extremis::cinematics {
// The mixer reserves slot zero for stop. PSEQ and FSEQ start at sound 1.
// The shuttle starts at scene 0, so its slot is the scene number plus one.
template<class Id, class Filename>
audio::Bank loadVoices(const std::filesystem::path& directory, Id first, Id end,
                       std::uint8_t volume, Filename filename)
{
    audio::Bank bank(1);
    for (unsigned i = unsigned(first); i < unsigned(end); ++i)
        bank.push_back({audio::loadSample(directory / filename(static_cast<Id>(i))), volume, 0, 0});
    return bank;
}

inline StartupCreditsResult finishMovie(vortex::input::PumpStatus status)
{
    using vortex::input::PumpStatus;
    if (status == PumpStatus::quit) return StartupCreditsResult::Quit;
    if (status == PumpStatus::failed) throw std::runtime_error(SDL_GetError());

    // Only the startup players stop the event pump to skip the whole sequence.
    // Discard queued repeats on that path before entering the next player.
    const bool skipped = status == PumpStatus::stopped;
    vortex::input::resetKeyboard(skipped ? vortex::input::Discard::keys : vortex::input::Discard::none);
    return skipped ? StartupCreditsResult::SkipAll : StartupCreditsResult::Continue;
}
} // namespace extremis::cinematics
