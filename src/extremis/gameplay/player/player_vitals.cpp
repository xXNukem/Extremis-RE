#include "extremis/gameplay/player/player_vitals.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace player {
namespace {
constexpr unsigned flashDurationTicks = 50;
}

int Vitals::health() const { return health_; }
int Vitals::oxygen() const { return oxygen_; }
DeathCause Vitals::deathCause() const { return death_; }
bool Vitals::alive() const { return death_ == DeathCause::None; }

void Vitals::reset()
{
    startWith(maximumHealth, maximumOxygen);
}

void Vitals::startWith(int health, int oxygen)
{
    health_ = health;
    oxygen_ = oxygen;
    oxygenClock_={};
    flashClock_ = {};
    flashPhase_ = 0;
    clearSuitFlashes();
    death_ = DeathCause::None;
}

void Vitals::update(double seconds, bool simulationActive, bool increasedOxygenUse)
{
    if (!alive() || !simulationActive || !std::isfinite(seconds) || seconds <= 0) return;
    // A partial tick can finish an odd reserve at double consumption.
    // Keep both the ceiling division and the final subtraction in the wider type.
    const std::int64_t multiplier = increasedOxygenUse ? 2 : 1;
    const auto ticksToDeath = (oxygen_ + multiplier - 1) / multiplier;
    // Bound before multiplication, including unusually long suspended frames.
    if (seconds >= double(ticksToDeath) / ticksPerSecond) {
        oxygen_ = 0;
        death_ = DeathCause::Oxygen;
        oxygenClock_={};
        return;
    }
    const auto ticks = std::int64_t(oxygenClock_.take(seconds * ticksPerSecond, 1, 1e-9));
    oxygen_ = int(std::max<std::int64_t>(0, oxygen_ - ticks * multiplier));
    if (!oxygen_) death_ = DeathCause::Oxygen;

    // The DOS HUD counted loop iterations. Match the port's 18 Hz reaction cadence.
    const auto steps = unsigned(flashClock_.take(seconds * 18, 1, 1e-9));
    if (steps) {
        flashPhase_ += steps;
        for (auto& remaining : flashTicks_) vortex::advanceToFrame(remaining, 0, steps);
    }
}

void Vitals::applyDamage(int internalUnits, unsigned flashes)
{
    if (!alive() || internalUnits <= 0) return;
    health_ -= std::min(health_,internalUnits);
    if (!health_) death_ = DeathCause::Health;
    for (unsigned i = 0; i < flashTicks_.size(); ++i)
        if (flashes & (1u << i)) flashTicks_[i] = flashDurationTicks;
}

unsigned Vitals::suitFlashes() const
{
    if (!alive() || health_ == maximumHealth || !(flashPhase_ & 4)) return 0;
    unsigned visible = 0;
    for (unsigned i = 0; i < flashTicks_.size(); ++i)
        if (flashTicks_[i]) visible |= 1u << i;
    return visible;
}

void Vitals::clearSuitFlashes()
{
    flashTicks_.fill(0);
}

void Vitals::restoreHealth()
{
    if (!alive()) return;
    health_ = maximumHealth;
    clearSuitFlashes();
}

bool Vitals::exchangeOxygen(int& reserve)
{
    if (!alive() || reserve < 0) return false;
    const int previous = oxygen_;
    oxygen_ = std::min(reserve,maximumOxygen);
    reserve = previous;
    if (!oxygen_) death_ = DeathCause::Oxygen;
    return true;
}
} // namespace player
