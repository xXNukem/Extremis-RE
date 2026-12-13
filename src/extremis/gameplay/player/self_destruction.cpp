#include <cstdint>
#include "extremis/gameplay/player/self_destruction.h"

std::int32_t SelfDestruction::remaining() const
{
    return std::int32_t(countdown_.remaining());
}

bool SelfDestruction::expired() const
{
    return countdown_.expired();
}

bool SelfDestruction::active() const
{
    return active_;
}

void SelfDestruction::activate()
{
    active_=true;
}

void SelfDestruction::deactivate()
{
    active_=false;
}

bool SelfDestruction::update(std::uint16_t ticks, bool enabled)
{
    return enabled && active_ && countdown_.advance(ticks);
}

#ifdef EXTREMIS_DEBUG_MENU
void SelfDestruction::debugShorten()
{
    if (countdown_.remaining()>1600) countdown_.restart(1600);
}
#endif
