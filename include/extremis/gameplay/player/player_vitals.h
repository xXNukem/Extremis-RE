#pragma once
#include <vortex/core/frame_sequence.h>

namespace player {
enum class DeathCause { None, Health, Oxygen, SelfDestruction };

class Vitals {
public:
    static constexpr int maximumHealth = 1000;
    static constexpr int maximumOxygen = 288000;
    static constexpr int ticksPerSecond = 160; // Nominal PIT clock, divisor 7457.

    int health() const;
    int oxygen() const;
    DeathCause deathCause() const;
    bool alive() const;
    void reset(); // Verified new-game defaults.
    void startWith(int health, int oxygen);
    void update(double seconds, bool simulationActive, bool increasedOxygenUse = false);
    void applyDamage(int internalUnits); // Caller supplies damage; no invented attack formula.
    void restoreHealth(); // Original injector operation restores to full.
    bool exchangeOxygen(int& reserve); // Original bottle operation swaps, rather than adds.
private:
    int health_ = maximumHealth;
    int oxygen_ = maximumOxygen;
    vortex::FixedFrameClock oxygenClock_;
    DeathCause death_ = DeathCause::None;
};
} // namespace player
