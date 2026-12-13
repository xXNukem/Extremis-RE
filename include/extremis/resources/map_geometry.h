#pragma once
#include "extremis/resources/sector_coordinates.h"
#include <vortex/core/graphics/vector_map.h>

#include <optional>

namespace game_lab {
// The full map draws each sector in file order. The inspector fits every
// vertex and draws all contours first, then walls in native material colours.
enum class MapLayers { sectorOrder, inspectorWalls, inspectorContours };
template<class WallStyle>
vortex::VectorMap mapGeometry(const Level& level,MapLayers mode,WallStyle style)
{
    vortex::VectorMap map;
    const auto contours=[&](const Sector& sector) {
        for(const auto& polygon:sector.polygons)
            map.outline(polygon.vertices,0,[&](auto index)->std::optional<vortex::Point> {
                if(index>=sector.vertices.size()) return {};
                return worldVertex(sector,index);
            });
    };
    if (mode != MapLayers::sectorOrder) {
        for (const auto& sector : level.sectors) {
            for (const auto& vertex : sector.vertices)
                map.include(detail::worldPoint(sector, vertex));
            if (mode == MapLayers::inspectorContours) contours(sector);
        }
    }
    for(const auto& sector:level.sectors) {
        if(mode==MapLayers::sectorOrder) contours(sector);
        for (const auto& wall : sector.walls) {
            if (const auto points = wallEndpoints(sector, wall))
                map.segment(points->first, points->second, style(wall.type));
        }
    }
    return map;
}
}
