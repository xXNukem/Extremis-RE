// Deterministic per-record comparison using the production parser, AI and CPU rasterizer.
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/resources/game_lab.h"
#include "extremis/world/door_control.h"
#include "extremis/world/original_travel.h"
#include "ray_scene.h"

#include <SDL3/SDL_main.h> // Match the game's UTF-8 argument handling on Windows.
#include <vortex/render/first_person/scene_renderer.h>
#include <vortex/render/first_person/sprites/sprite_renderer.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace cpu = vortex::first_person;

struct Visibility {
    const char* reason;
    std::size_t changed = 0;
};

void useFirstLiftIfMissing(game_lab::Level& level)
{
    if (level.playerStart) return;
    for (const auto& lift : interaction::original::lifts) {
        for (const auto& route : lift.routes) {
            if (route.exists && route.zone == level.zoneIndex) {
                level.playerStart = game_lab::PlayerStart{route.sector, lift.x, lift.y, lift.angle};
                return;
            }
        }
    }
}

void snapshot(const game_lab::Level& level, const enemies::System& actors,
              const sprites::Scene& objects, const std::vector<doors::Door>& doors,
              const Camera& camera)
{
    constexpr int width = 320, height = 150;
    const double plane = std::tan(Camera::horizontalFov / 2);
    const double focal = width / (2 * plane);
    const auto scene = extremis::render_detail::prepareRayScene(level, camera, &doors);
    const cpu::View view{camera.renderPose(), {width,height,std::cos(camera.angle),
        std::sin(camera.angle),plane,focal,camera.viewHeight()},256,focal,scene};
    const auto& mons = actors.scene();
    cpu::RenderBuffers buffers;
    std::vector<std::uint32_t> full, without;
    const auto render = [&](const std::vector<sprites::Instance>* instances,
                            std::vector<std::uint32_t>& pixels) {
        const cpu::SpriteLayer layers[]{{&objects.bank, &objects.objects}, {&mons.bank, instances}};
        cpu::SceneStyle style;
        style.layers = layers;
        style.layerCount = instances ? 2 : 1;
        return cpu::render(view, style, pixels, buffers);
    };
    if (!render(&mons.objects, full)) throw std::runtime_error("World render failed");
    if (!render(nullptr, without)) throw std::runtime_error("Background render failed");
    const auto backgroundDepth = buffers.depth; // Walls, doors and OBJET layer.

    const vortex::sprites::Projection projection{width, height, focal, camera.viewHeight()};
    const auto visibility = [&](std::ptrdiff_t index) -> Visibility {
        const auto& object = mons.objects.at(static_cast<std::size_t>(index));
        const auto rect = vortex::sprites::project(object, mons.bank.images.at(object.image),
                                                   view.camera, projection);
        if (!rect) return {"projection-rejected"};
        if (rect->left >= width || rect->top >= height ||
            rect->left + rect->width <= 0 || rect->top + rect->height <= 0)
            return {"outside-view"};

        auto others = mons.objects;
        others.erase(others.begin() + index);
        if (!render(&others, without)) throw std::runtime_error("Comparison render failed");
        const auto changed = cpu::LayerCapture::differences(full, without);
        if (changed) return {"visible", changed};

        // Use depth writes to distinguish actual coverage from identical colors.
        const auto draws = [&](const std::vector<double>& before) {
            auto depth = before;
            vortex::sprites::render(without, depth, mons.bank, {object}, view.camera, projection);
            return depth != before;
        };
        if (draws(backgroundDepth)) return {"enemy-overlap-or-identical-color"};
        if (draws(std::vector<double>(full.size(), std::numeric_limits<double>::infinity())))
            return {"occluded-by-world-or-objet"};
        return {"no-opaque-sample"};
    };

    const auto& ids = actors.sceneRecordIds();
    if (ids.size()!=mons.objects.size() || actors.records().size()!=level.enemies.size() ||
        !std::is_sorted(ids.begin(),ids.end()))
        throw std::runtime_error("Scene/record mapping mismatch");
    const auto connected = doors::connectedSectors(level,camera.sector.value());
    for (std::size_t i=0; i<actors.records().size(); ++i) {
        const auto& e = actors.records()[i];
        const auto pos = std::lower_bound(ids.begin(),ids.end(),i);
        const bool present = pos!=ids.end() && *pos==i;
        const auto result = present ? visibility(pos - ids.begin())
                                    : Visibility{e.health == 0xffff ? "removed-sentinel" : "missing-scene-entry"};
        std::cout << level.zoneIndex+1 << ',' << i << ',' << actors.simulationTicks() << ','
                  << level.monsBank << ',' << e.sector << ',' << e.x << ',' << e.y << ','
                  << e.health << ',' << e.behavior << ',' << e.state << ',' << e.phase << ','
                  << e.sprite << ',' << e.polygon << ',' << e.elevation << ',' << e.angle << ','
                  << e.reserved << ',' << e.homeX << ',' << e.homeY << ',' << connected.at(e.sector) << ',' << present << ','
                  << result.reason << ',' << result.changed << '\n';
        if (present!=(e.health!=0xffff)) throw std::runtime_error("Health/scene membership mismatch");
    }
}
}

int main(int argc, char** argv)
{
    if (argc!=2 && argc!=3 && argc!=7) {
        std::cerr << "enemy_record_probe GAME.LAB [--near-first | LEVEL [SECTOR LOCAL_X LOCAL_Y ANGLE_720]]\n";
        return 2;
    }
    try {
        const auto lab = std::filesystem::u8path(argv[1]);
        const auto data = lab.parent_path()/"DATA";
        const auto levels = game_lab::loadBankTable(lab);
        const bool nearFirst = argc==3 && std::string_view(argv[2])=="--near-first";
        const bool oneLevel = argc>=3 && !nearFirst;
        const auto first = oneLevel ? std::stoul(argv[2])-1 : 0;
        if (first>=levels.size()) throw std::runtime_error("Invalid level");
        std::cout << "level,record,tick,bank,sector,x,y,health,behavior,state,phase,sprite,polygon,elevation,angle,reserved,home_x,home_y,connected,instantiated,result,pixels\n";
        for (std::size_t z=first; z<(oneLevel ? first+1 : levels.size()); ++z) {
            auto level = game_lab::loadLevel(lab,static_cast<unsigned>(z)).level;
            if (argc==7) {
                const auto word = [argv](int arg, unsigned max) {
                    const auto n = std::stoul(argv[arg]);
                    if (n>max) throw std::runtime_error("Camera argument out of range");
                    return static_cast<std::uint16_t>(n);
                };
                level.playerStart = game_lab::PlayerStart{word(3,65535),word(4,65535),word(5,65535),word(6,719)};
            } else if (nearFirst) {
                const auto& e = level.enemies.at(0);
                // Fixed comparison pose. A wall between the camera and the record is valid.
                const int x = e.x ? std::max(0,int(e.x)-150) : 150;
                level.playerStart = game_lab::PlayerStart{e.sector,std::uint16_t(x),e.y,
                    std::uint16_t(e.x ? 0 : 360)};
            } else {
                useFirstLiftIfMissing(level);
            }
            const auto camera = initialCamera(level);
            enemies::System actors;
            actors.load(level,data);
            const auto objects = sprites::loadScene(level,data);
            const auto doors = doors::closedDoors(level);
            const auto world = collision::staticWorld(level);
            DoorControl control(world,doors,level);
            player::Vitals vitals;
            snapshot(level,actors,objects,doors,camera);
            actors.update(level,camera,control.movementWorld(),vitals,0,true);
            for (int i=1; i<=120; ++i) {
                actors.update(level,camera,control.movementWorld(),vitals,1./18,true,{},{},doors,&objects);
                if (i==18 || i==120) snapshot(level,actors,objects,doors,camera);
            }
        }
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
