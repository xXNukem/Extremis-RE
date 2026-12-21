#pragma once
#include <vortex/core/frame_sequence.h>

#include <array>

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
    // Bits select temporary visor highlights only. Unspecified hits flash the whole suit.
    void applyDamage(int internalUnits, unsigned flashes = 0x3f);
    unsigned suitFlashes() const;
    void clearSuitFlashes();
    void restoreHealth(); // Original injector operation restores to full.
    bool exchangeOxygen(int& reserve); // Original bottle operation swaps, rather than adds.
private:
    int health_ = maximumHealth;
    int oxygen_ = maximumOxygen;
    vortex::FixedFrameClock oxygenClock_;
    std::array<unsigned,6> flashTicks_{};
    vortex::FixedFrameClock flashClock_;
    unsigned flashPhase_ = 0;
    DeathCause death_ = DeathCause::None;
};
} // namespace player
