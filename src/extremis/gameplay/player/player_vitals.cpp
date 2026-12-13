#include "extremis/gameplay/player/player_vitals.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace player {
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
}

void Vitals::applyDamage(int internalUnits)
{
    if (!alive() || internalUnits <= 0) return;
    health_ -= std::min(health_,internalUnits);
    if (!health_) death_ = DeathCause::Health;
}

void Vitals::restoreHealth()
{
    if (alive()) health_ = maximumHealth;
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
