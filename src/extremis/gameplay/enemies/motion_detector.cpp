#include "extremis/gameplay/enemies/motion_detector.h"
#include "extremis/resources/game_lab.h"
#include "extremis/world/original_angle_tables.h"

#include <vortex/core/math/heading.h>
#include <vortex/core/math/tabulated_angle.h>

#include <cmath>
#include <vector>

namespace detector {
Reading scan(const game_lab::Level& level, const std::vector<game_lab::EnemyRecord>& enemies,
             const Camera& camera, unsigned phase, bool enabled)
{
    Reading result;
    if (!enabled || !std::isfinite(camera.angle) || !std::isfinite(camera.x) || !std::isfinite(camera.y)) return result;
    result.phase=phase&7;
    const int heading=int(vortex::quantizedHeading(camera.angle,720));
    const unsigned rotation=unsigned((180-heading+1440)%720);
    const auto c=cosine[rotation],s=cosine[(rotation+540)%720];
    const auto cameraX = std::round(camera.x);
    const auto cameraY = std::round(camera.y);
    unsigned eligible = 0;
    for (const auto& enemy:enemies) {
        if (enemy.health==0xffff || enemy.sector>=level.sectors.size()) continue;
        const auto& sector=level.sectors[enemy.sector];
        const double dx=double(sector.gx)+enemy.x-cameraX;
        const double dy=double(sector.gy)+enemy.y-cameraY;
        if (std::abs(dx)>=32768 || std::abs(dy)>=32768) continue;
        // EXE 0x11196–0x111a4 subtracts DY*sin from DX*cos before the shifts.
        const auto local=vortex::math::rotateFixed<1048576>(int(dx),int(dy),c,s);
        const int x=int(local[0]), y=int(local[1]);
        if (x< -27 || x>=27 || y< -3 || y>=32) continue;
        const unsigned sectorAngle=vortex::math::tabulatedAngle(-x,y,arctangent,180)/60;
        const unsigned fade=unsigned(std::abs(int(*result.phase)-int(sectorAngle)-1));
        if (fade<=2) result.contacts[result.count++]={x+24,198-y,fade};
        if (++eligible == result.contacts.size()) break; // Before sweep filtering, original record order.
    }
    return result;
}
}
