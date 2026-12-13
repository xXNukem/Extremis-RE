#include "extremis/ui/game_messages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace messages {
namespace {
// The display uses nominal units. Do not substitute the fractional PIT rate.
constexpr int ticksPerSecond = 160;
constexpr int ticksPerMinute = 60 * ticksPerSecond;
constexpr int lifetimeTicks = 800;
} // namespace

std::string_view text(Id id)
{
    switch (id) {
    case Id::PortalLocked: return "ATTENTION:\r\n  IMPOSSIBLE TO OPEN PORTAL!\r\n  DISABLE THE SECURITY  ";
    case Id::DoorUnlocked: return "VALID CARD..... DOOR UNLOCKING!";
    case Id::CardRejected: return "IMPOSSIBLE TO UNLOCK THIS DOOR...";
    case Id::AlreadyDisabled: return "THE SECURITY IS ALREADY DISABLE";
    // English localization of EXE file 0x2193f; original wording is documented.
    // Verbatim original strings at EXE file 0x21972 and 0x21990.
    case Id::MapBlocked: return "ATTENTION: AN ALIEN IS NEAR!!";
    case Id::MapUnavailable: return "ATTENTION:\r\n  ACCESS NOT POSSIBLE WITH CARD!!";
    case Id::SelfDestruction: return "ATTENTION:\r\n0M 00S UNTIL EXPLOSION!";
    case Id::BombWarning: return "ATTENTION:\r\n  5 SECONDS BEFORE EXPLOSION!";
    case Id::Shock: return "ATTENTION: SHOCKS   ";
    case Id::PowerSurge: return "ATTENTION\r\n POWER IS SURGING!!!";
    case Id::BatteryLow: return "ATTENTION:\r\n  NEW BATTERY HAS FAILED!!!!!!";
    case Id::RadarExpired: return "ATTENTION: RADAR SENSOR WAS ACTIVATED";
    case Id::OpticsExpired: return "ATTENTION: SENSORS ACTIVATED";
    case Id::EmptyPanel: return "THIS COMPARTMENT IS EMPTY!";
    }
    return {};
}
void Queue::post(Id id)
{
    post(id,text(id));
}
void Queue::postDestruction(std::int32_t remaining)
{
    std::string value(text(Id::SelfDestruction));
    remaining = std::clamp<std::int32_t>(remaining, 0, 5 * ticksPerMinute);
    const int seconds = (remaining % ticksPerMinute) / ticksPerSecond;
    value[12] = char('0' + remaining / ticksPerMinute);
    value[15] = char('0' + seconds / 10);
    value[16] = char('0' + seconds % 10);
    post(Id::SelfDestruction,value);
}
void Queue::post(Id id,std::string_view value)
{
    if (value.empty()) return;
    for (unsigned i = 0; i < size_; ++i) {
        if (entries_[i].id != id) continue;
        // Update the countdown in place, keeping its original expiry.
        if (id == Id::SelfDestruction) entries_[i].text = value;
        return;
    }
    if (size_ == entries_.size()) dropOldest();
    entries_[size_++] = {id, std::string(value), 0};
}

void Queue::dropOldest()
{
    std::move(entries_.begin() + 1, entries_.begin() + size_, entries_.begin());
    entries_[--size_] = {};
}

void Queue::clear()
{
    entries_ = {};
    size_ = 0;
}

void Queue::update(double seconds, bool active)
{
    if (!active || !std::isfinite(seconds) || seconds <= 0) return;
    const auto ticks = std::min(seconds, double(lifetimeTicks) / ticksPerSecond) * ticksPerSecond;
    for (unsigned i = 0; i < size_; ++i) entries_[i].age += ticks;
    while (size_ && entries_[0].age >= lifetimeTicks - 1e-8) dropOldest();
}

std::array<std::string_view,5> Queue::visible() const
{
    std::array<std::string_view,5> result{};
    for (unsigned i = 0; i < size_; ++i) result[i] = entries_[i].text;
    return result;
}
}
