#include "extremis/gameplay/enemies/enemy_effects.h"
#include "extremis/gameplay/enemies/enemy_profiles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <stdexcept>

namespace enemies {
namespace {
const vortex::effects::SpriteBurstStyle& deathStyle(unsigned bank)
{
    static constexpr auto count = std::size(original::effects);
    if (bank < 1 || bank > count) throw std::runtime_error("Missing native monster death descriptor");
    static const auto styles=[] {
        std::array<vortex::effects::SpriteBurstStyle, count> result;
        for (unsigned i=0;i<result.size();++i) {
            auto& style=result[i];
            style.requiredImages=original::profiles[i].frames;
            style.pulseTicks=30;
            style.distance=100;
            style.releaseImages={12,13,14,15};
            // File 0x100ef. The second layer overlaps the fragment sequence.
            style.layers={{0,{10,11},{{0,0,0}}},{2,{15,14,13,12,13,14,15},{}}};
            for (std::size_t j = 0; j < std::size(original::effects[i]); ++j) {
                const auto& row=original::effects[i][j];
                if (j<7) style.layers[1].placements.push_back({unsigned(row[0]),double(row[1]),double(row[2])});
                else if (row[0]>=0)
                    style.fragments.push_back({std::size_t(row[0]),-double(row[1]),double(row[2])});
            }
        }
        return result;
    }();
    return styles[bank-1];
}

bool splashNear(collision::Point point,const Camera& camera)
{
    // EXE 0xfdd4..0xfdfd / 0x10013..0x1003c. No line-of-sight condition.
    return std::max(std::abs(point.x-camera.x),std::abs(point.y-camera.y))<400;
}
}

void DeathEffects::begin(collision::Point point,double elevation,const Camera& camera,
                         double baseHeight,bool bodyFragments,unsigned bank)
{
    const auto heading=std::atan2(camera.y-point.y,camera.x-point.x);
    SpriteBurst::begin(deathStyle(bank),{point.x,point.y,elevation},heading,baseHeight,
                       bodyFragments,splashNear(point,camera));
}
void DeathEffects::step(const Camera& camera,const collision::World& walls)
{
    // EXE 0xff9d..0x10048 starts the release on displacement.
    constexpr collision::Settings body{};
    advance(walls,{body.radius,body.skin,body.maxContacts},
            [&](auto point){return splashNear(point,camera);});
}
}
