#pragma once
#include "extremis/resources/sector_coordinates.h"
#include <vortex/core/graphics/vector_map.h>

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
    if(mode!=MapLayers::sectorOrder) for(const auto& sector:level.sectors) {
        for(const auto& v:sector.vertices) map.include({double(sector.gx)+v.x,double(sector.gy)+v.y});
        if(mode==MapLayers::inspectorContours) contours(sector);
    }
    for(const auto& sector:level.sectors) {
        if(mode==MapLayers::sectorOrder) contours(sector);
        for(const auto& wall:sector.walls) {
            if(wall.vertexA>=sector.vertices.size() || wall.vertexB>=sector.vertices.size()) continue;
            map.segment(worldVertex(sector,wall.vertexA),worldVertex(sector,wall.vertexB),style(wall.type));
        }
    }
    return map;
}
}
