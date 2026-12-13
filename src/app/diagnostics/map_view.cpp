#include <cstddef>
#include <cstdint>
#include "app/diagnostics/map_view.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include "extremis/resources/map_geometry.h"

namespace {
SDL_Color wallColor(std::uint16_t type)
{
    switch (type & 0xf000) {
    case 0x0000: return {170, 170, 170, 255};
    case 0x1000: return {70, 140, 255, 255};
    case 0x2000: return {255, 220, 60, 255};
    case 0x3000: return {255, 100, 190, 255};
    default: return {255, 255, 255, 255};
    }
}

bool setColor(SDL_Renderer* renderer, SDL_Color color)
{
    return SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

bool drawPlayerMarker(SDL_Renderer* renderer, SDL_FPoint position, double angle)
{
    const float dx = float(std::cos(angle)), dy = -float(std::sin(angle));
    const SDL_FPoint arrow[] = {
        {position.x + dx * 10, position.y + dy * 10},
        {position.x - dx * 5 - dy * 5, position.y - dy * 5 + dx * 5},
        {position.x - dx * 5 + dy * 5, position.y - dy * 5 - dx * 5},
        {position.x + dx * 10, position.y + dy * 10}};
    return setColor(renderer, {255, 255, 255, 255}) &&
           SDL_RenderLines(renderer, arrow, 4) &&
           SDL_RenderLine(renderer, position.x, position.y,
                          position.x + dx * 20, position.y + dy * 20);
}
} // namespace

bool drawMap(SDL_Renderer* renderer, const game_lab::Level& level, bool showPolygons,
             const Camera* camera)
{
    int width = 0, height = 0;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height)) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return true;
    }
    // Recalculate each frame so resizing and pixel-density changes fit naturally.
    const float margin = std::min(32.0f, std::min(width, height) * 0.1f);
    const auto map=game_lab::mapGeometry(level,showPolygons ? game_lab::MapLayers::inspectorContours :
        game_lab::MapLayers::inspectorWalls,[](auto type){return 1u+type;});
    const auto projection=map.fit(vortex::IndexedRect{0,0,width,height},margin,vortex::MapFit::continuous);
    if (!projection) return true;
    if (!map.visit(*projection,[&](auto a,auto b,auto style) {
        const auto ink=style ? wallColor(std::uint16_t(style-1)) : SDL_Color{80,210,220,255};
        return setColor(renderer,ink) && SDL_RenderLine(renderer,float(a.x),float(a.y),float(b.x),float(b.y));
    })) return false;
    const auto project=[&](vortex::Point p) {
        const auto xy=projection->project(p);
        return SDL_FPoint{float(xy.x),float(xy.y)};
    };

    // Draw markers after walls so entities remain visible at wall vertices.
    const float markerSize = std::min(6.0f, margin);
    for (const auto& sector : level.sectors) {
        for (const auto& entity : sector.entitiesA) {
            SDL_Color color{255, 255, 255, 255};
            switch (entity.type & 0xf000) {
            case 0x4000: color = {255, 70, 70, 255}; break;
            case 0x5000: color = {70, 230, 100, 255}; break;
            }
            const auto point = project(game_lab::worldVertex(sector,entity.vertex));
            const SDL_FRect marker{point.x - markerSize * 0.5f,
                                   point.y - markerSize * 0.5f,
                                   markerSize, markerSize};
            if (!setColor(renderer, color) || !SDL_RenderFillRect(renderer, &marker)) {
                return false;
            }
        }
    }
    return !camera || drawPlayerMarker(renderer, project({camera->x,camera->y}), camera->angle);
}
