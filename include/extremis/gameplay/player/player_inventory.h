#pragma once

#include "extremis/gameplay/player/player_vitals.h"
#include <array>
#include <cstdint>
#include <vector>

namespace player {
enum class BatteryMode { Off, Radar, Optics };
enum class Transfer { Taken, Exchanged, Empty, Capacity, Unsupported, Deposited, LiftCardRequired };

inline constexpr std::uint16_t emptyPanel = 0xffff;

// Terms shown before confirmation, in native panel words. A time remainder
// belongs to that word and is measured in ticks [0, Vitals::ticksPerSecond).
struct Offer {
    std::uint16_t incoming = emptyPanel, outgoing = emptyPanel;
    unsigned incomingRemainder = 0, outgoingRemainder = 0;
    unsigned slot = 0; // Physical card, injector or weapon index.
    Transfer result = Transfer::Unsupported;
    bool weapon = false;

    bool requiresChoice() const
    {
        return !weapon && result == Transfer::Exchanged && (incoming >> 12) < 2 &&
               ((outgoing & 0xfff) != 0 || outgoingRemainder != 0);
    }
    bool operator==(const Offer& other) const;
};

// Original fixed slots, not a generic bag. Empty containers remain occupied.
class Inventory {
public:
    struct Loadout {
        std::array<int,3> cards;
        std::array<int,2> injectors;
        int mine, oxygenReserve, battery;
        unsigned weapon;
        int ammunition;
    };
    void startWith(const Loadout& loadout);
    // A raw word alone cannot hold fractional charge. Use the World API for live lockers.
    Transfer takeSupply(std::uint16_t& contents, bool exchangeCharged = false);
    std::vector<Offer> offers(bool weapon, std::uint16_t contents, unsigned remainder) const;
    // Recompute and validate the terms before changing either side.
    Transfer commit(bool weapon, std::uint16_t& contents, unsigned& remainder, const Offer& offer);
    Transfer exchangeWeapon(std::uint16_t& panelContents);
    void setMultipleWeaponSlots(bool enabled);
    bool multipleWeaponSlots() const;
    bool selectWeapon(unsigned index);
    void populatePreviousWeaponSlots(int ammunition = 150); // DOS continuation templates only.
    int weaponSlotAmmunition(unsigned index) const; // -1 when not owned.
    Transfer replaceCard(std::uint16_t& panelContents, unsigned slot);
    bool canUseInjector(const Vitals& vitals) const;
    bool useInjector(Vitals& vitals);
    bool useInjector(Vitals& vitals, unsigned slot);
    bool canUseOxygen(const Vitals& vitals) const;
    bool useOxygen(Vitals& vitals);
    const std::array<int,3>& cards() const;
    const std::array<int,2>& injectors() const;
    int oxygenReserve() const;
    int mine() const;
    bool useMine();
    unsigned weapon() const;
    int ammunition() const;
    bool consumeShot();
    int batteryCharge() const;
    BatteryMode batteryMode() const;
    bool detectorEnabled() const;
    bool setBatteryMode(BatteryMode mode);
    bool toggleDetector();
    void updateBattery(std::uint16_t gameplayTicks);
private:
    void storeEquippedSlot();
    std::vector<Offer> deposits(bool weapon) const;
    void apply(const Offer& offer);
    std::array<int,3> cards_{-1,-1,-1};
    std::array<int,2> injectors_{-1,-1};
    int oxygenReserve_ = -1;
    int mine_ = -1;
    int battery_ = -1; // Original new-game template 0x1d8be DWORD -1.
    BatteryMode batteryMode_ = BatteryMode::Off;
    unsigned weapon_ = 0;
    int ammunition_ = 500; // Original new-game template.
    bool multipleWeaponSlots_ = false;
    std::array<int,6> weaponAmmo_{500,-1,-1,-1,-1,-1}; // -1 = no weapon; 0 = empty.
};
} // namespace player
