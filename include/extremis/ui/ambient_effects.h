#pragma once
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/frame_sequence.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace game_lab { struct Level; }

namespace extremis {
struct PaletteTint {
    unsigned percent = 0;
    std::array<unsigned, 3> dac{};
    bool optics = false;
    // The circuit can be down even while a higher-priority tint is visible.
    bool blackout = false;
    bool proximity = false;
};

PaletteTint lampTint(const game_lab::Level& level, unsigned sector, double x, double y, bool enabled = true);
vortex::ChannelTables tintChannels(PaletteTint tint,bool quantize,unsigned fade);
void tintFrame(const std::uint32_t* source, std::uint32_t* output, std::size_t count, PaletteTint tint);

class PowerSurge {
public:
    bool update(std::uint16_t ticks, bool higherPriorityEffect = false);
    bool updateElapsed(double seconds, bool higherPriorityEffect = false);
    PaletteTint tint() const;
private:
    unsigned randomWord();
    vortex::Countdown surge_{9600,vortex::Expiry::belowZero};
    std::uint32_t random_ = 0x7481c5d3u;
    PaletteTint pulse_{};
    vortex::FixedFrameClock pit_;
};

PaletteTint ambientTint(PaletteTint lamp, PaletteTint transient, bool optics = false);
}
