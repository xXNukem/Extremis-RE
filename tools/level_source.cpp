#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/render/first_person/materials/wall_material.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/resources/game_lab.h"
#include "extremis/resources/sector_coordinates.h"
#include "extremis/resources/sprite_bank.h"
#include "extremis/resources/texture_bank.h"
#include "extremis/world/door.h"

#include <vortex/core/geometry/segment.h>
#include <vortex/core/math/constants.h>
#include <vortex/world/provider.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace extremis_source {
namespace {
namespace w = vortex::world;

std::vector<w::Id> images(w::Level& level, const sprites::Bank& bank, const std::string& prefix)
{
    std::vector<w::Id> ids(bank.images.size(), w::none);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const auto& image = bank.images[i];
        if (!vortex::sprites::validMaskedImage(image)) continue;
        ids[i] = level.addMaterial(prefix + std::to_string(i), image.texture,
                                   {{"anchorX", image.anchorX}, {"anchorY", image.anchorY}});
        level.images.back().opacity = image.indices;
    }
    return ids;
}

void actors(w::Level& level, const game_lab::Level& native, const std::filesystem::path& data)
{
    enemies::System system;
    system.load(native, data);
    const auto materials = images(level, system.scene().bank, "Actor ");
    std::vector<w::Id> selected(native.enemies.size(), w::none);
    for (std::size_t i = 0; i < system.sceneRecordIds().size(); ++i) {
        const auto id = system.sceneRecordIds()[i];
        if (id < selected.size()) selected[id] = materials.at(system.scene().objects.at(i).image);
    }
    for (std::size_t i = 0; i < native.enemies.size(); ++i) {
        const auto& e = native.enemies[i];
        const w::Id region = e.sector < native.sectors.size() ? e.sector : w::none;
        const auto p = region == w::none ? vortex::Point{double(e.x), double(e.y)}
                                         : game_lab::detail::worldPoint(native.sectors[region], {e.x, e.y});
        level.entities.push_back({"Actor", p, double(e.elevation), e.angle * vortex::math::pi / 360.,
            region, selected[i], {{"record", std::int64_t(i)}, {"health", e.health}, {"phase", e.phase},
            {"state", e.state}, {"behavior", e.behavior}, {"sector", e.sector}, {"polygon", e.polygon},
            {"sprite", e.sprite}, {"reserved", e.reserved}, {"homeX", e.homeX}, {"homeY", e.homeY}}});
    }
}

class Source final : public w::LevelSource {
public:
    explicit Source(const std::filesystem::path& lab)
        : lab_(lab), count_(game_lab::loadBankTable(lab).size()) {}

    std::size_t count() const override { return count_; }
    w::Level read(w::Id index) const override
    {
        if (index >= count_) throw std::out_of_range("Unknown level");
        const auto native = game_lab::loadLevel(lab_, static_cast<unsigned>(index)).level;
        const auto data = lab_.parent_path() / "DATA";
        w::Level level;
        level.name = "Zone " + std::to_string(index + 1);
        level.properties = {{"palette", native.palBank}, {"wallBank", native.dalleBank},
            {"objectBank", native.objetBank}, {"actorBank", native.monsBank},
            {"generatorHealth", native.generatorHealth}};
        if (native.accessCode) level.properties.push_back({"code", *native.accessCode});
        for (const auto target : native.codeTargets) level.properties.push_back({"codeTarget", target});
        for (const auto id : native.generatorSectors) level.properties.push_back({"generatorSector", id});
        for (const auto state : native.connectionStates) level.properties.push_back({"connectionState", state});
        auto walls = wall_textures::load(data, native.dalleBank, native.palBank);
        const auto count = walls.textures.size();
        for (auto& texture : walls.textures)
            level.addMaterial("Wall " + std::to_string(level.images.size()), std::move(texture));
        auto planes = wall_textures::loadPlanes(data, native.dalleBank, native.palBank);
        const auto floor = level.addMaterial("Floor", std::move(planes.floor));
        const auto ceiling = level.addMaterial("Ceiling", std::move(planes.ceiling));
        const auto scene = sprites::makeScene(native, sprites::load(data, native.objetBank, native.palBank));
        const auto objects = images(level, scene.bank, "Object ");
        std::size_t placement = 0;
        for (const auto& sector : native.sectors) {
            const auto id = level.regions.size();
            auto& area = level.regions.emplace_back();
            area.space = {vortex::VerticalRange{0, 256}, floor, ceiling};
            area.properties = {{"originX", sector.gx}, {"originY", sector.gy}};
            for (const auto v : sector.vertices) area.vertices.push_back(game_lab::detail::worldPoint(sector, v));
            for (const auto& route : sector.routes) {
                const vortex::Point waypoint{double(route.x), double(route.y)};
                area.routes.push_back({route.sector, waypoint, waypoint});
            }
            for (const auto& p : sector.polygons) {
                auto& polygon = area.polygons.emplace_back();
                polygon.vertices.assign(p.vertices.begin(), p.vertices.end());
                polygon.properties = {{"extra", p.extra}};
                for (const auto& link : p.connections) {
                    const auto waypoint = game_lab::detail::worldPoint(sector, {link.x, link.y});
                    polygon.routes.push_back({link.polygon, waypoint, waypoint});
                }
            }
            for (std::size_t i = 0; i < sector.walls.size(); ++i) {
                const auto& wall = sector.walls[i];
                const bool portal = game_lab::isConnectionWall(wall.type);
                const auto material = wallTextureIndex(wall.type, count).value_or(w::none);
                const auto neighbor = i < sector.neighborWallCount() && sector.neighbors[i] < native.sectors.size()
                                    ? w::Id(sector.neighbors[i]) : w::none;
                auto& edge = level.boundaries.emplace_back();
                edge.line = {area.vertices.at(wall.vertexA), area.vertices.at(wall.vertexB)};
                edge.front = material;
                edge.region = id;
                edge.adjacent = neighbor;
                edge.portal = portal;
                edge.properties = {{"type", wall.type}, {"extra", wall.extra},
                                   {"vertexA", wall.vertexA}, {"vertexB", wall.vertexB}};
                if (portal && wall.extra < native.connectionStates.size())
                    edge.properties.push_back({"state", native.connectionStates[wall.extra]});
            }
            for (std::size_t i = 0; i < sector.entitiesA.size(); ++i) {
                const auto& object = sector.entitiesA[i];
                const auto image = sprites::imageIndex(object.type, objects.size());
                const auto valid = object.vertex < area.vertices.size();
                const auto position = valid ? area.vertices[object.vertex] : vortex::Point{};
                level.entities.push_back({"Placement", position, double(object.param1), 0, id,
                    image ? objects[*image] : w::none, {{"type", object.type}, {"vertex", object.vertex},
                    {"placed", int(valid)}, {"parameter", object.param2}}});
                if (placement >= scene.placements.size()) continue;
                const auto& source = scene.placements[placement];
                if (source.sourceSector != id || source.sourceEntity != i) continue;
                const auto& pose = scene.objects.at(placement++);
                auto& properties = level.entities.back().properties;
                properties.push_back({"height", pose.height});
                properties.push_back({"flipX", int(pose.flipX)});
                properties.push_back({"flipY", int(pose.flipY)});
            }
        }
        for (const auto& door : doors::closedDoors(native)) {
            const auto& a = door.faces.front();
            const auto state = native.connectionStates.at(door.stateIndex);
            const auto boundary = level.boundaries.size();
            level.boundaries.push_back({{a.a, a.b}, wallTextureIndex(a.material, count).value_or(w::none),
                wallTextureIndex(door.faces.back().material, count).value_or(w::none)});
            level.dynamics.push_back({"Door", vortex::segmentPoint(a.a, a.b, .5),
                1. - doors::visibleFraction(state), boundary, w::none,
                {{"stateIndex", door.stateIndex}, {"state", state}}});
        }
        if (native.playerStart) {
            const auto& start = *native.playerStart;
            const auto p = game_lab::detail::worldPoint(native.sectors.at(start.sector), {start.x, start.y});
            level.entities.push_back({"Start", p, 0, start.angle * (2 * vortex::math::pi / 720), start.sector});
        }
        actors(level, native, data);
        return level;
    }

private:
    std::filesystem::path lab_;
    std::size_t count_;
};
}

std::unique_ptr<vortex::world::LevelSource> open(const std::filesystem::path& path)
{
    return std::make_unique<Source>(path);
}
}
