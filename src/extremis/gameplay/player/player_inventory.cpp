#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/gameplay/player/player_vitals.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace player {
namespace {
constexpr int tickRate = Vitals::ticksPerSecond;

bool fitsWord(int amount)
{
    return amount >= 0 && amount <= 0xfff;
}

Offer timedOffer(std::uint16_t incoming, unsigned remainder, int previous)
{
    Offer offer{incoming, emptyPanel, remainder};
    const bool oxygen = (incoming >> 12) == 1;
    const int limit = oxygen ? Vitals::maximumOxygen : 0x1000 * tickRate - 1;
    if (remainder >= tickRate || (incoming & 0xfff) * tickRate + int(remainder) > limit ||
        previous < -1 || previous > limit) return offer;
    offer.result = previous < 0 ? Transfer::Taken : Transfer::Exchanged;
    if (previous >= 0) {
        offer.outgoing = std::uint16_t((incoming & 0xf000) | (previous / tickRate));
        offer.outgoingRemainder = unsigned(previous % tickRate);
    }
    return offer;
}
} // namespace

bool Offer::operator==(const Offer& other) const
{
    return incoming == other.incoming && outgoing == other.outgoing &&
           incomingRemainder == other.incomingRemainder && outgoingRemainder == other.outgoingRemainder &&
           slot == other.slot && result == other.result && weapon == other.weapon;
}

std::vector<Offer> Inventory::deposits(bool weapon) const
{
    std::vector<Offer> options;
    const auto add = [&](int kind, int value, unsigned slot = 0, int unit = 1) {
        if (value < 0 || !fitsWord(value / unit)) return;
        const auto word = std::uint16_t((kind << 12) | (value / unit));
        options.push_back({emptyPanel, word, 0, unsigned(value % unit), slot, Transfer::Deposited, weapon});
    };
    if (weapon) {
        if (multipleWeaponSlots_ && weapon_ < weaponAmmo_.size()) {
            for (unsigned i = 0; i < weaponAmmo_.size(); ++i)
                if (i != weapon_) add(int(i), weaponAmmo_[i], i);
        }
    } else {
        add(0, battery_, 0, tickRate);
        if (oxygenReserve_ <= Vitals::maximumOxygen) add(1, oxygenReserve_, 0, tickRate);
        for (unsigned i = 0; i < injectors_.size(); ++i) add(2, injectors_[i], i);
        for (unsigned i = 0; i < cards_.size(); ++i) {
            const int card = cards_[i];
            if (card >= 0 && card < 0x3000) add(3 + (card >> 12), card & 0xfff, i);
        }
        if (mine_ == 100) add(6, mine_);
    }
    return options;
}

std::vector<Offer> Inventory::offers(bool weapon, std::uint16_t contents, unsigned remainder) const
{
    Offer offer{contents, emptyPanel, remainder, 0, 0, Transfer::Unsupported, weapon};
    const unsigned kind = contents >> 12;
    if (remainder && (weapon || kind > 1)) return {offer};
    if (contents == emptyPanel) return deposits(weapon);

    if (weapon) {
        if (kind >= weaponAmmo_.size() || weapon_ >= weaponAmmo_.size()) return {offer};
        // Classic play only exchanges the equipped gun. Never overwrite another
        // copy held in a disabled slot. It can be exchanged in multi-slot mode.
        if (!multipleWeaponSlots_ && kind != weapon_ && weaponAmmo_[kind] >= 0) {
            offer.result = Transfer::Capacity;
            return {offer};
        }
        offer.slot = multipleWeaponSlots_ ? kind : weapon_;
        const int old = weaponAmmo_[offer.slot];
        if (old == -1 && multipleWeaponSlots_ && kind != weapon_) {
            offer.result = Transfer::Taken;
        } else if (fitsWord(old)) {
            offer.outgoing = std::uint16_t((offer.slot << 12) | unsigned(old));
            offer.result = Transfer::Exchanged;
        }
        return {offer};
    }
    if (kind < 2) return {timedOffer(contents, remainder, kind == 0 ? battery_ : oxygenReserve_)};

    offer.result = Transfer::Capacity;
    if (kind == 2) {
        // EXE 0x190ba tests each physical slot in order. With an empty
        // incoming container skip empty-for-empty and find a missing slot.
        for (unsigned i = 0; i < injectors_.size(); ++i) {
            const int old = injectors_[i];
            if (old != -1 && (old != 0 || contents == 0x2000)) continue;
            offer.slot = i;
            offer.result = old < 0 ? Transfer::Taken : Transfer::Exchanged;
            if (old == 0) offer.outgoing = 0x2000;
            break;
        }
    } else if (kind >= 3 && kind <= 5) {
        for (unsigned i = 0; i < cards_.size(); ++i) {
            if (cards_[i] != -1) continue;
            offer.slot = i;
            offer.result = Transfer::Taken;
            return {offer};
        }
        std::vector<Offer> options;
        for (unsigned i = 0; i < cards_.size(); ++i) {
            if (cards_[i] < 0 || cards_[i] >= 0x3000) return {offer};
            options.push_back({contents, std::uint16_t(0x3000 + cards_[i]), 0, 0, i, Transfer::Exchanged});
        }
        return options;
    } else if (kind == 6) {
        if (mine_ == -1) offer.result = Transfer::Taken;
    } else {
        offer.result = Transfer::Unsupported;
    }
    return {offer};
}

void Inventory::apply(const Offer& offer)
{
    const bool deposit = offer.result == Transfer::Deposited;
    const int kind = (deposit ? offer.outgoing : offer.incoming) >> 12;
    const int amount = offer.incoming & 0xfff;
    if (offer.weapon) {
        weaponAmmo_[offer.slot] = -1;
        if (!deposit) {
            weapon_ = unsigned(kind);
            ammunition_ = amount;
            storeEquippedSlot();
        }
        return;
    }
    const int ticks = deposit ? -1 : amount * tickRate + int(offer.incomingRemainder);
    switch (kind) {
    case 0:
        battery_ = ticks;
        if (battery_ <= 0) batteryMode_ = BatteryMode::Off;
        break;
    case 1: oxygenReserve_ = ticks; break;
    case 2: injectors_[offer.slot] = deposit ? -1 : amount; break;
    case 3: case 4: case 5: cards_[offer.slot] = deposit ? -1 : offer.incoming - 0x3000; break;
    case 6: mine_ = deposit ? -1 : 100; break; // EXE 0x191a8..0x191d2.
    }
}

Transfer Inventory::commit(bool weapon, std::uint16_t& contents, unsigned& remainder, const Offer& offer)
{
    const auto options = offers(weapon, contents, remainder);
    if (std::find(options.begin(), options.end(), offer) == options.end()) return Transfer::Unsupported;
    if (offer.result != Transfer::Taken && offer.result != Transfer::Exchanged &&
        offer.result != Transfer::Deposited) return offer.result;
    apply(offer);
    contents = offer.outgoing;
    remainder = offer.outgoingRemainder;
    return offer.result;
}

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
    if (slot >= cards_.size() || cards_[slot] < 0 || cards_[slot] >= 0x3000 ||
        contents < 0x3000 || contents >= 0x6000) return Transfer::Unsupported;
    const Offer offer{contents, std::uint16_t(cards_[slot] + 0x3000), 0, 0, slot, Transfer::Exchanged};
    apply(offer);
    contents = offer.outgoing;
    return offer.result;
}

Transfer Inventory::takeSupply(std::uint16_t& contents, bool exchangeCharged)
{
    if (contents == emptyPanel) return Transfer::Empty;
    const auto options = offers(false, contents, 0);
    if (options.size() != 1) return Transfer::Capacity; // The player must pick the card.
    const auto& offer = options.front();
    if (offer.requiresChoice() && !exchangeCharged) return Transfer::Capacity;
    if (offer.outgoingRemainder) return Transfer::Unsupported;
    unsigned remainder = 0;
    return commit(false, contents, remainder, offer);
}

Transfer Inventory::exchangeWeapon(std::uint16_t& contents)
{
    if (contents == emptyPanel) return Transfer::Empty;
    unsigned remainder = 0;
    const auto offer = offers(true, contents, 0).front();
    return commit(true, contents, remainder, offer);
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
    return vitals.alive() && oxygenReserve_ <= Vitals::maximumOxygen && oxygenReserve_ > vitals.oxygen();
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
