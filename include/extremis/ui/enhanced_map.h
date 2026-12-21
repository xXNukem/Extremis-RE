#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <vortex/core/graphics/vector_map.h>

struct Camera;
namespace game_lab { struct Level; }
namespace original_map { struct State; }

namespace enhanced_map {
// Every interactive wall family is visible immediately. Entries are derived from
// the same 0x3000..0x3600 panel families used by items::World, not exploration state.
enum class LandmarkKind { Elevator, WeaponLocker, SupplyLocker, Terminal, Reader, Security };
struct Landmark {
    LandmarkKind kind;
    std::size_t sector, wall;
    double x,y; // Position on the accessible side of the panel, in world units.
};
std::vector<Landmark> landmarks(const game_lab::Level& level);
// Projected markers are grouped when multiple same-kind panels occupy nearly
// the same pixels. Badges never overlap; displaced badges retain their anchor.
using Badge=vortex::MapLabel<LandmarkKind>;
std::vector<Badge> layoutBadges(const game_lab::Level& level,const Camera& camera);

// Draw an independent 320x200 phosphor display; the application presents it as
// a full logical screen instead of composing it through the DOS helmet margins.
class Renderer {
public:
    bool draw(std::vector<std::uint32_t>& pixels, const game_lab::Level& level,
              const original_map::State& state, const std::vector<std::uint8_t>& originalFont,
              bool simplifiedNames=false) const;
};
}
