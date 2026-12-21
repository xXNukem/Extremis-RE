#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/gameplay/player/player_vitals.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace player {
namespace {
constexpr std::uint16_t emptyPanel = 0xffff;

// Panel quantities are whole seconds. A depleted container stays in its
// slot, so a later exchange must return an empty container of the same kind.
Transfer takeTimedSupply(int& slot, std::uint16_t& contents, bool allowChargedExchange)
{
    if (slot > 0 && !allowChargedExchange) return Transfer::Capacity;
    const int seconds = contents & 0x0fff;
    const int previous = std::exchange(slot, seconds * Vitals::ticksPerSecond);
    if (previous < 0) {
        contents = emptyPanel;
        return Transfer::Taken;
    }
    contents = std::uint16_t((contents & 0xf000) | (previous / Vitals::ticksPerSecond));
    return Transfer::Exchanged;
}
} // namespace

void Inventory::storeEquippedSlot()
{
    if (weapon_ < weaponAmmo_.size()) weaponAmmo_[weapon_] = ammunition_;
}

void Inventory::startWith(const Loadout& loadout)
{
    cards_ = loadout.cards;
    injectors_ = loadout.injectors;
    mine_ = loadout.mine;
    oxygenReserve_ = loadout.oxygenReserve;
    battery_ = loadout.battery;
    weapon_ = loadout.weapon;
    ammunition_ = loadout.ammunition;
    weaponAmmo_.fill(-1);
    storeEquippedSlot();
    batteryMode_ = BatteryMode::Off;
}

Transfer Inventory::replaceCard(std::uint16_t& contents, unsigned slot)
{
    const auto kind=contents>>12;
    if (slot>=cards_.size() || cards_[slot]<0 || kind<3 || kind>5) return Transfer::Unsupported;
    const auto previous=cards_[slot];
    cards_[slot]=int(contents)-0x3000;
    contents=std::uint16_t(previous+0x3000);
    return Transfer::Exchanged;
}
Transfer Inventory::takeSupply(std::uint16_t& contents, bool exchangeChargedBattery)
{
    if (contents == emptyPanel) return Transfer::Empty;
    switch (contents >> 12) {
    case 0:
        return takeTimedSupply(battery_, contents, exchangeChargedBattery);
    case 1:
        if ((contents & 0x0fff) > Vitals::maximumOxygen / Vitals::ticksPerSecond)
            return Transfer::Unsupported;
        return takeTimedSupply(oxygenReserve_, contents, false);
    case 2:
        return takeInjector(contents);
    case 3:
    case 4:
    case 5:
        return takeCard(contents);
    case 6:
        // EXE 0x191a8..0x191d2 initializes the single slot to 100 on pickup.
        if (mine_ >= 0) return Transfer::Capacity;
        mine_ = 100;
        contents = emptyPanel;
        return Transfer::Taken;
    default:
        return Transfer::Unsupported;
    }
}

Transfer Inventory::takeInjector(std::uint16_t& contents)
{
    for (auto& slot : injectors_) {
        if (slot > 0) continue;
        const int previous = slot;
        slot = contents & 0xfff;
        contents = previous < 0 ? emptyPanel : 0x2000;
        return previous < 0 ? Transfer::Taken : Transfer::Exchanged;
    }
    return Transfer::Capacity;
}

Transfer Inventory::takeCard(std::uint16_t& contents)
{
    for (auto& slot : cards_) {
        if (slot >= 0) continue;
        slot = int(contents)-0x3000; // (kind-3)<<12 | card identifier.
        contents = emptyPanel;
        return Transfer::Taken;
    }
    return Transfer::Capacity;
}

Transfer Inventory::exchangeWeapon(std::uint16_t& contents)
{
    if (contents == emptyPanel) return Transfer::Empty;
    const unsigned next = contents >> 12;
    if (next >= weaponAmmo_.size()) return Transfer::Unsupported;
    const int ammunition = contents & 0x0fff;

    auto result = Transfer::Exchanged;
    if (multipleWeaponSlots_) {
        if (weapon_ >= weaponAmmo_.size()) return Transfer::Unsupported;
        storeEquippedSlot();
        // Only the incoming family is exchanged. A first pickup empties the cabinet.
        const int previous = weaponAmmo_[next];
        if (previous < 0) {
            contents = emptyPanel;
            result = Transfer::Taken;
        } else {
            contents = std::uint16_t((next << 12) | unsigned(previous));
        }
    } else {
        // Classic mode always returns the equipped item and clears dormant slots.
        contents = std::uint16_t((weapon_ << 12) | unsigned(ammunition_));
        weaponAmmo_.fill(-1);
    }
    weapon_ = next;
    ammunition_ = ammunition;
    storeEquippedSlot();
    return result;
}

void Inventory::setMultipleWeaponSlots(bool enabled)
{
    if (multipleWeaponSlots_==enabled) return;
    storeEquippedSlot();
    multipleWeaponSlots_ = enabled;
}

bool Inventory::multipleWeaponSlots() const { return multipleWeaponSlots_; }

bool Inventory::selectWeapon(unsigned index)
{
    if (!multipleWeaponSlots_ || index>=weaponAmmo_.size() || index==weapon_ || weaponAmmo_[index]<0)
        return false;
    storeEquippedSlot();
    weapon_ = index;
    ammunition_ = weaponAmmo_[index];
    return true;
}

void Inventory::populatePreviousWeaponSlots(int ammunition)
{
    // Only the caller loading a DOS continuation template invokes this.
    // Do not change the template's current weapon or its original ammunition.
    if (!multipleWeaponSlots_ || weapon_>=weaponAmmo_.size() || ammunition<0 || ammunition>0xfff) return;
    for (unsigned slot=0;slot<weapon_;++slot)
        if (weaponAmmo_[slot]<0) weaponAmmo_[slot]=ammunition;
}

int Inventory::weaponSlotAmmunition(unsigned index) const
{
    return index<weaponAmmo_.size() ? weaponAmmo_[index] : -1;
}

bool Inventory::canUseInjector(const Vitals& vitals) const
{
    return vitals.alive() && vitals.health() < Vitals::maximumHealth &&
           std::any_of(injectors_.begin(), injectors_.end(), [](int charge) { return charge > 0; });
}

bool Inventory::useInjector(Vitals& vitals)
{
    for (unsigned slot=0;slot<injectors_.size();++slot)
        if (useInjector(vitals,slot)) return true;
    return false;
}
bool Inventory::useInjector(Vitals& vitals, unsigned slot)
{
    if (slot >= injectors_.size() || injectors_[slot] <= 0 || !canUseInjector(vitals)) return false;
    vitals.restoreHealth(); injectors_[slot]=0; return true;
}

bool Inventory::canUseOxygen(const Vitals& vitals) const
{
    // Port rule: compare actual ticks, even when both displayed percentages match.
    return vitals.alive() && oxygenReserve_ > 0 && oxygenReserve_ > vitals.oxygen();
}

bool Inventory::useOxygen(Vitals& vitals)
{
    // Keep the remaining oxygen in the other bottle (EXE 0x1bd59..0x1bd6e).
    return canUseOxygen(vitals) && vitals.exchangeOxygen(oxygenReserve_);
}

const std::array<int,3>& Inventory::cards() const { return cards_; }
const std::array<int,2>& Inventory::injectors() const { return injectors_; }
int Inventory::oxygenReserve() const { return oxygenReserve_; }
unsigned Inventory::weapon() const { return weapon_; }
int Inventory::ammunition() const { return ammunition_; }
bool Inventory::consumeShot()
{
    if (weapon_ >= weaponAmmo_.size() || ammunition_ <= 0) return false;
    --ammunition_;
    storeEquippedSlot();
    return true;
}

bool Inventory::setBatteryMode(BatteryMode mode)
{
    if (mode!=BatteryMode::Off && battery_<=0) return false;
    batteryMode_=mode;
    return true;
}

bool Inventory::toggleDetector()
{
    if (battery_<=0) return false;
    return setBatteryMode(detectorEnabled() ? BatteryMode::Off : BatteryMode::Radar);
}

void Inventory::updateBattery(std::uint16_t gameplayTicks)
{
    if (batteryMode_==BatteryMode::Off) return;
    battery_=std::max(0,battery_-int(gameplayTicks));
    if (!battery_) batteryMode_=BatteryMode::Off;
}
bool Inventory::useMine()
{
    if (mine_<0) return false;
    mine_=-1;
    return true;
}

int Inventory::mine() const
{
    return mine_;
}

int Inventory::batteryCharge() const
{
    return battery_;
}

BatteryMode Inventory::batteryMode() const
{
    return batteryMode_;
}
bool Inventory::detectorEnabled() const
{
    return batteryMode_==BatteryMode::Radar;
}
} // namespace player
