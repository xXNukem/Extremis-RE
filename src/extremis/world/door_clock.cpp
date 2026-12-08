#include <vortex/core/rational_time.h>
#include <cstdint>
#include "extremis/world/pit_clock.h"
#include "extremis/world/door_clock.h"

namespace doors::dos {
void Counter::advance(Time now)
{
    if (now <= previous_) return;
    const auto ns = static_cast<std::uint64_t>((now - previous_).count());
    previous_ = now;
    // Nominal PC PIT input, also used in weapon_fire.cpp; EXE divisor 7457.
    const auto ticks=vortex::elapsedTicks(ns,extremis::pit::inputHz,extremis::pit::divisor,fraction_);
    // The PIT keeps its phase while [0x142c] inhibits counter increments.
    if (!inhibited_) value_ = static_cast<std::uint16_t>(value_ + ticks);
}

void Counter::inhibit(bool inhibited, Time now)
{
    advance(now);
    inhibited_ = inhibited;
}
} // namespace doors::dos

namespace doors::dos {
std::uint16_t Counter::value() const
{
    return value_;
}

void Counter::reset()
{
    value_ = 1;
}
} // namespace doors::dos

namespace doors::dos {

Counter::Counter(Time now) : previous_(now)
{}

} // namespace doors::dos
