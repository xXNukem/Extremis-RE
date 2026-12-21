#include <vortex/core/math/random.h>
#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/indexed_light_grid.h>
#include <vortex/core/geometry/point.h>
#include <optional>
#include <cstddef>
#include <array>
#include <cstdint>
#include "extremis/ui/ambient_effects.h"
#include "extremis/world/pit_clock.h"
#include "extremis/resources/game_lab.h"

#include <algorithm>
#include <cmath>

namespace extremis {
PaletteTint lampTint(const game_lab::Level& level, unsigned index, double x, double y, bool enabled)
{
    if (!enabled || level.objetBank != 1 || index >= level.sectors.size()) return {};
    const auto& sector = level.sectors[index];
    const auto [lamp,distance]=vortex::firstSquareEmitter(sector.entitiesA,
        std::trunc(x)-sector.gx,std::trunc(y)-sector.gy,160,[&](const auto& entity)->std::optional<vortex::Point> {
            const unsigned image=entity.type&255u;
            if ((entity.type&0x3000) || (image!=2 && image!=3) || entity.vertex>=sector.vertices.size()) return {};
            const auto vertex=sector.vertices[entity.vertex];
            return vortex::Point{double(vertex.x),double(vertex.y)};
        });
    if (lamp==sector.entitiesA.end()) return {};
    return {80u-static_cast<unsigned>(distance)/2,(lamp->type&255u)==2 ?
        std::array<unsigned,3>{63,0,0} : std::array<unsigned,3>{0,63,0},false,false,true};
}

vortex::ChannelTables tintChannels(PaletteTint tint,bool quantize,unsigned fade) {
    const auto output=100-std::min(fade,100u);
    if (!tint.percent && !tint.optics && !quantize)
        return vortex::makeChannelTables(vortex::ChannelTransfer::brightness(output));
    const std::array<unsigned,3> gain=tint.optics ? std::array<unsigned,3>{0,2,0}
                                                  : std::array<unsigned,3>{1,1,1};
    return vortex::makeChannelTables(vortex::ChannelTransfer::tint(tint.percent,tint.dac,gain,output));
}

void tintFrame(const std::uint32_t* source, std::uint32_t* output, std::size_t count, PaletteTint tint)
{
    if (!tint.percent && !tint.optics) {
        std::copy_n(source, count, output);
        return;
    }
    const auto table=tintChannels(tint,false,0);
    vortex::applyChannelTables(source,output,count,table);
}

unsigned PowerSurge::randomWord()
{
    // Independent host PRNG. The DOS executable shares its RNG with other systems.
    return vortex::math::xorShift32(random_) & 65535u;
}

bool PowerSurge::update(std::uint16_t ticks, bool higherPriorityEffect)
{
    surge_.advance(ticks);
    const bool active=surge_.expired();
    pulse_.blackout = active;
    pulse_.percent = active && !higherPriorityEffect ? (randomWord() & 63u) + 30u : 0;
    if (surge_.overrun()>640) surge_.restart(9600+randomWord());
    return active;
}

bool PowerSurge::updateElapsed(double seconds, bool higherPriorityEffect)
{
    if (!std::isfinite(seconds) || seconds < 0) return false;
    const auto whole=pit_.take(seconds*extremis::pit::inputHz/extremis::pit::divisor,1);
    // The surge owns only its fractional PIT phase. The shared door counter's
    // one-unit-per-frame reset must not shorten this event at higher FPS.
    return update(static_cast<std::uint16_t>(whole), higherPriorityEffect);
}

PaletteTint PowerSurge::tint() const { return pulse_; }

PaletteTint ambientTint(PaletteTint lamp, PaletteTint transient, bool optics)
{
    auto tint=transient.percent ? transient : optics ? PaletteTint{} : lamp;
    tint.optics=optics;
    tint.blackout=transient.blackout;
    return tint;
}
}
