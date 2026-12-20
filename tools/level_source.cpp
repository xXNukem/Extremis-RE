#include "extremis/render/first_person/materials/wall_animation.h"
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/render/first_person/materials/wall_material.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/resources/game_lab.h"
#include "extremis/resources/sector_coordinates.h"
#include "extremis/resources/sprite_bank.h"
#include "extremis/resources/texture_bank.h"
#include "extremis/world/door.h"
#include "extremis/world/play_trial.h"
#include "extremis/world/pit_clock.h"

#include <vortex/core/geometry/segment.h>
#include <vortex/core/math/constants.h>
#include <vortex/world/provider.h>

#include <cstddef>
#include <map>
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
        level.materials.back().billboard = true;
        level.materials.back().anchor = std::array<int,2>{image.anchorX,image.anchorY};
    }
    return ids;
}

// Publish a finite set of fully composited images for authoring. The game
// still updates only the original patches with its wrapping 16-bit clock.
void wallClips(w::Level& level, const std::filesystem::path& data, unsigned palette,
               const std::map<w::Id,w::Id>& aliases) {
    if (level.materials.size()<14) return;
    auto source=wall_textures::loadWallOverlays(data,palette);
    wall_textures::Bank work;
    work.textures.resize(14);
    for (unsigned id=11;id<=13;++id) work.textures[id]=level.images.at(id).rgb;
    const auto period=vortex::animation::interval(1./wall_animation::Clock::provisionalTickSeconds);
    for (unsigned id=11;id<=13;++id) {
        const unsigned length=id==11?64:id==12?24:4;
        const unsigned step=id==13?32:1;
        std::vector<vortex::animation::Frame> frames;
        std::map<unsigned,unsigned> catalog;
        for (unsigned i=0;i<length;++i) {
            const auto tick=std::uint16_t(i*step);
            const auto patches=wall_animation::overlays(tick);
            unsigned key=0;
            for (const auto& patch:patches)
                if (patch.material==id) key=key*32+unsigned(patch.image);
            auto [entry,fresh]=catalog.emplace(key,0);
            if (fresh) {
                wall_animation::compose(work,source,tick);
                entry->second=unsigned(level.addMaterial("Panel "+std::to_string(id)+" / "+
                                                        std::to_string(i+1),work.textures[id]));
            }
            frames.push_back({entry->second,period*step});
        }
        level.animations.emplace(id,vortex::animation::Clip(frames));
        const auto alias=aliases.find(id);
        if (alias!=aliases.end()) level.animations.emplace(alias->second,vortex::animation::Clip(frames));
    }
}

void actors(w::Level& level, const game_lab::Level& native, const std::filesystem::path& data)
{
    enemies::System system;
    system.load(native, data);
    const auto materials = images(level, system.scene().bank, "Actor ");
    std::vector<w::Id> selected(native.enemies.size(), w::none);
    std::vector<double> heights(selected.size());
    for (std::size_t i = 0; i < system.sceneRecordIds().size(); ++i) {
        const auto id = system.sceneRecordIds()[i];
        if (id < selected.size()) {
            const auto& pose = system.scene().objects.at(i);
            selected[id] = materials.at(pose.image);
            heights[id] = pose.height;
        }
    }
    for (std::size_t i = 0; i < native.enemies.size(); ++i) {
        const auto& e = native.enemies[i];
        const w::Id region = e.sector < native.sectors.size() ? e.sector : w::none;
        const auto p = region == w::none ? vortex::Point{double(e.x), double(e.y)}
                                         : game_lab::detail::worldPoint(native.sectors[region], {e.x, e.y});
        level.entities.push_back({"Actor", p, double(e.elevation), e.angle * vortex::math::pi / 360.,
            region, selected[i], {{"record", std::int64_t(i)}, {"health", e.health}, {"phase", e.phase},
            {"state", e.state}, {"behavior", e.behavior}, {"sector", e.sector}, {"polygon", e.polygon},
            {"sprite", e.sprite}, {"reserved", e.reserved}, {"homeX", e.homeX}, {"homeY", e.homeY}}, heights[i]});
    }
}

class Source final : public w::LevelSource {
public:
    explicit Source(const std::filesystem::path& lab)
        : lab_(lab), count_(game_lab::loadBankTable(lab).size()) {}

    std::size_t count() const override { return count_; }
    std::string title(w::Id index) const override { return "Zone " + std::to_string(index + 1); }
    w::LightProfile lighting() const override {
        return {"Distance attenuation and native palette effects. Static luminance trial.",32,1,false,-1};
    }
    std::filesystem::path prepare(w::Trial& trial) const override {
        if (trial.ordinal>=count_) throw std::out_of_range("Unknown level");
        auto level=game_lab::loadLevel(lab_,unsigned(trial.ordinal)).level;
        const auto textures=wall_textures::load(lab_.parent_path()/"DATA",level.dalleBank,level.palBank);
        for (const auto& e:trial.changes)
            if (e.kind==w::Change::surface && e.slot>=textures.textures.size())
                throw std::runtime_error("Select a full native wall texture");
        extremis::applyTrial(level,trial);
        return std::filesystem::u8path(VORTEX_GAME_EXECUTABLE);
    }
    w::Level read(w::Id index) const override
    {
        if (index >= count_) throw std::out_of_range("Unknown level");
        const auto native = game_lab::loadLevel(lab_, static_cast<unsigned>(index)).level;
        const auto data = lab_.parent_path() / "DATA";
        w::Level level;
        level.name = title(index);
        level.presentation.wallHeight = 256;
        level.presentation.planeRepeat = wall_textures::solRepeatPeriod;
        level.presentation.horizontalFov = Camera::horizontalFov;
        level.presentation.eyeFraction = Camera::eyeHeight / 256;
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
        std::map<w::Id,w::Id> shortened;
        const auto binding = [&](std::uint16_t type) {
            const auto id = wallTextureIndex(type,count).value_or(w::none);
            if (id == w::none) return id;
            const auto width = level.images.at(id).rgb.width;
            const auto columns = wallTextureColumnCount(type,width);
            if (columns == width) return id;
            const auto entry = shortened.emplace(id,level.materials.size());
            if (entry.second) {
                auto alias = level.materials.at(id);
                alias.name += " (short)";
                alias.widthFraction = double(columns)/width;
                level.materials.push_back(std::move(alias));
            }
            return entry.first->second;
        };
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
                const auto material = binding(wall.type);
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
                auto& objectView = level.entities.back();
                objectView.height = pose.height;
                objectView.flipX = pose.flipX;
                objectView.flipY = pose.flipY;
                auto& properties = objectView.properties;
                properties.push_back({"height", pose.height});
                properties.push_back({"flipX", int(pose.flipX)});
                properties.push_back({"flipY", int(pose.flipY)});
            }
        }
        for (const auto& door : doors::closedDoors(native)) {
            const auto& a = door.faces.front();
            const auto state = native.connectionStates.at(door.stateIndex);
            const auto boundary = level.boundaries.size();
            level.boundaries.push_back({{a.a, a.b}, binding(a.material),
                binding(door.faces.back().material)});
            level.dynamics.push_back({"Door", vortex::segmentPoint(a.a, a.b, .5),
                1. - doors::visibleFraction(state), boundary, w::none,
                {{"stateIndex", door.stateIndex}, {"state", state},
                 {"retractedAt", 60}, {"passableAt", 61}, {"peak", doors::dos::phases.cycle().limit}}});
            auto& mechanism = level.dynamics.back().door.emplace();
            mechanism.frame = {a.a,a.b};
            mechanism.top = level.presentation.wallHeight;
            mechanism.drive.group = std::uint64_t(door.stateIndex)+1;
            mechanism.drive.initial = level.dynamics.back().fraction;
            if (mechanism.drive.initial)
                mechanism.drive.state = state & doors::dos::phases.cycle().openingBit ?
                    w::Phase::opening : w::Phase::closing;
            mechanism.drive.automatic = mechanism.drive.proximity = true;
            // Continuous preview of the visible stroke. DOS discards half ticks.
            constexpr double phasesPerSecond = extremis::pit::rate / 2;
            mechanism.drive.openingRate = mechanism.drive.closingRate = phasesPerSecond / 60;
            mechanism.drive.wait = 2 * (doors::dos::phases.cycle().limit-60) / phasesPerSecond;
            mechanism.drive.radius = 256;
            mechanism.drive.locked = (state & doors::dos::locked) != 0;
        }
        if (native.playerStart) {
            const auto& start = *native.playerStart;
            const auto p = game_lab::detail::worldPoint(native.sectors.at(start.sector), {start.x, start.y});
            level.presentation.start = level.entities.size();
            level.entities.push_back({"Start", p, 0, start.angle * (2 * vortex::math::pi / 720), start.sector});
        } else {
            const auto pose = initialCamera(native);
            level.presentation.start = level.entities.size();
            level.entities.push_back({"Start", {pose.x,pose.y}, 0, pose.angle, w::none, w::none,
                                      {{"fallback", 1}}});
        }
        actors(level, native, data);
        if (count>=14) wallClips(level,data,native.palBank,shortened);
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
