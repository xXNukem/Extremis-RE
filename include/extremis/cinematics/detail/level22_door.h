#pragma once

#include "extremis/resources/game_lab.h"

namespace extremis::cinematics::detail {
// DOS 0xa937 and 0xb4b2 both fade until phase 60, then clear the entire
// connection word before handing control to the corresponding scene.
struct Level22Door {
    unsigned sector;
    unsigned connection;

    unsigned fade(const game_lab::Level& level, unsigned currentSector) const
    {
        const unsigned phase = openingPhase(level, currentSector);
        return phase <= fadeEnd ? phase * 100 / fadeEnd : 0;
    }

    bool trigger(game_lab::Level& level, unsigned currentSector) const
    {
        if (openingPhase(level, currentSector) <= fadeEnd) return false;
        level.connectionStates[connection] = 0;
        return true;
    }

private:
    static constexpr unsigned fadeEnd = 60;

    unsigned openingPhase(const game_lab::Level& level, unsigned currentSector) const
    {
        if (level.zoneIndex != 21 || currentSector != sector || connection >= level.connectionStates.size())
            return 0;
        const auto word = level.connectionStates[connection];
        // Any high byte enables the check. Negative signed low bytes have
        // neither a visible fade nor an activation in the port.
        const unsigned phase = word & 0xff;
        return (word >> 8) && phase < 0x80 ? phase : 0;
    }
};
} // namespace extremis::cinematics::detail
