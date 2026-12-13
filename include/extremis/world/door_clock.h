#pragma once
#include "extremis/world/pit_clock.h"

#include <vortex/core/rational_time.h>

#include <cstdint>

namespace doors::dos {
// Isolated [0x1428] counter. This does not schedule DOS main-loop iterations.
using Counter=vortex::GatedCounter<std::uint16_t,extremis::pit::inputHz,extremis::pit::divisor,1>;
} // namespace doors::dos
