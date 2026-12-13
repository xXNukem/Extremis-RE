#include <vortex/core/math/random.h>
#include <cstdint>
#include "extremis/gameplay/player/placed_bomb.h"

#include <algorithm>

namespace player {
void PlacedBomb::place(std::uint16_t sector, std::uint16_t localX, std::uint16_t localY)
{
    sector_ = sector;
    x_ = localX;
    y_ = localY;
    constexpr auto timed=vortex::StageGate::interval;
    sequence_.start({{Phase::Armed,1,timed,800},{Phase::Explosion,1,timed,100},
                     {Phase::Afterglow,1,timed,160}},Phase::Idle);
}

bool PlacedBomb::armed() const { return sequence_.stage()==Phase::Armed; }
std::uint16_t PlacedBomb::sector() const { return sector_; }
std::uint16_t PlacedBomb::x() const { return x_; }
std::uint16_t PlacedBomb::y() const { return y_; }

unsigned PlacedBomb::randomWord()
{
    // Host stream for the three shock draws. DOS shares its RNG with other systems.
    return vortex::math::xorShift32(randomState_) & 65535u;
}

BombFrame PlacedBomb::update(std::uint16_t ticks)
{
    BombFrame frame;
    // The player consumes the previous shock before the bomb updates its state.
    if (!shock_.expired()) {
        frame.shock = true;
        frame.shakeX = int(randomWord() & 31) - 16;
        frame.shakeY = int(randomWord() & 31) - 16;
        frame.shakeHeight = int(randomWord() & 47) - 32;
        shock_.advance(ticks);
    }
    // DOS reuses the full frame delta on each transition.
    frame.alarm=armed();
    sequence_.advanceIntervals(ticks,[&](Phase next) {
        if (next==Phase::Explosion) frame.explosionSound=true;
        if (next==Phase::Afterglow) frame.damage=true;
    });
    const auto elapsed=sequence_.time();
    switch (sequence_.stage()) {
    case Phase::Armed:
        frame.image=0;
        frame.size=50;
        break;
    case Phase::Explosion:
        frame.image=(elapsed&4) ? 2 : 1;
        frame.size=50+4*elapsed;
        frame.white=std::min(100u,30+elapsed);
        if (shock_.expired()) shock_.restart(320);
        break;
    case Phase::Afterglow:
        frame.white=std::min(100u,160-elapsed);
        break;
    case Phase::Idle:
        break;
    }
    return frame;
}
}
