#include "world_lights.h"
#include "ray_scene.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/render/first_person/materials/wall_animation.h"
#include "extremis/render/first_person/sprites/decorative_animation.h"

#include <vortex/render/first_person/render_workers.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
void require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void screenCases(wall_textures::Bank& walls, const wall_textures::Bank& overlays)
{
    using namespace extremis::render_detail;
    game_lab::Level level;
    level.dalleBank = 1;
    vortex::first_person::RayWorld world;
    world.replace([](auto emit) {
        emit({0,0},{0,200},11);
        emit({0,200},{200,200},12);
        emit({200,200},{200,0},13);
    },vortex::first_person::RayIndex::automatic);
    auto view = world.prepare({100,100,0},{320,150,165,wallHeight,fov});
    WorldLights lights(view,level);
    const auto sample = [&](std::uint16_t tick) {
        wall_animation::compose(walls,overlays,tick);
        lights.prepare(view,&walls,nullptr,nullptr,nullptr,{},0,0,nullptr);
        require(lights.sources().size() == 3,"ADALLE fixture count");
        if (tick) require(!view.radiance->field().stats().rays,"screen recast geometry");
        return lights.sources();
    };
    const auto initial = sample(0);
    const auto secondPatch = sample(8); // Same left half, different six-frame right half.
    require(initial[1].intensity != secondPatch[1].intensity,"second monitor patch");
    const auto peak = sample(21);
    require(initial[0].intensity < peak[0].intensity && initial[1].intensity < peak[1].intensity &&
            initial[2].intensity == peak[2].intensity,"indicator and monitor phases");
    const auto slow = sample(32);
    require(initial[2].intensity != slow[2].intensity && !(initial[2].color == slow[2].color),
            "slow scanline patch");
}

// Drive the real compositor and image ranges, including two deliberately
// offset instances. All placements remain fixed throughout the ten ticks.
template<class Prepare>
void animationCases(sprites::Scene& scene, const extremis::render_detail::WorldLights& fixtures,
                    const vortex::first_person::View& view, Prepare prepare)
{
    std::vector<std::size_t> slots;
    switch (scene.objetBank) {
    case 1: slots = {4,5,15,16,17}; break;
    case 2: slots = {9,10,11,18,19,20}; break;
    case 5: slots = {11,12,13}; break;
    case 8: slots = {20,21,22}; break;
    default: return;
    }
    const auto objects = scene.objects;
    scene.objects.clear();
    prepare(.9);
    const auto start = fixtures.sources().size();
    for (const auto slot : slots) {
        const auto placement = scene.objetBank == 2 && slot <= 11 ? 9 : slot;
        const auto it = std::find_if(objects.begin(),objects.end(),[&](const auto& o) {
            return o.image == placement;
        });
        require(it != objects.end(),"missing animation fixture");
        scene.objects.push_back(*it);
        scene.objects.back().image = slot;
    }
    prepare(1);
    const auto& sources = fixtures.sources();
    require(sources.size() == start+slots.size(),"missing object emitter");
    const std::vector<vortex::lighting::Light> initial(sources.begin()+start,sources.end());
    std::vector<bool> changed(slots.size());
    sprites::DecorativeAnimation clock;
    for (unsigned tick = 1; tick <= 10; ++tick) {
        // Some composited panels also edit index zero. Compare opacity
        // independently of palette indices and animation frame selection.
        const auto masks = [&] {
            std::vector<std::vector<std::uint8_t>> result;
            for (const auto& object : scene.objects) {
                const auto& image = scene.bank.images.at(object.image);
                auto opacity = image.shadowMask.empty() ? image.indices : image.shadowMask;
                for (auto& index : opacity) index = index != 0;
                result.push_back(std::move(opacity));
            }
            return result;
        };
        const auto before = masks();
        clock.step(scene);
        prepare(1+tick*.05);
        require(sources.size() == start+slots.size(),"animation lost a fixture");
        if (before == masks())
            require(!view.radiance->field().stats().rays,"energy-only animation recast geometry");
        for (std::size_t i = 0; i < slots.size(); ++i) {
            const auto& light = sources[start+i];
            require(light.id == initial[i].id && light.key() == initial[i].key(),"unstable mount");
            if (light.intensity != initial[i].intensity && !(light.color == initial[i].color))
                changed[i] = true;
            if (scene.objetBank == 2 && i < 3) {
                const auto phase = (i+tick/2)%3;
                require(scene.objects[i].image == phase+9 && light.intensity == initial[phase].intensity &&
                        light.color == initial[phase].color,"per-instance relative frame");
            }
            if (scene.objetBank == 5 && slots[i] == 12)
                require(!initial[i].intensity && (light.intensity > 0) == (tick < 10),"post on/off");
            if (scene.objetBank == 2 && slots[i] == 19)
                require((light.intensity == 0) == (tick == 6 || tick == 7),"relay on/off");
        }
    }
    require(std::all_of(changed.begin(),changed.end(),[](bool value) { return value; }),
            "missing frame power or hue change");
}
}

int main(int argc, char** argv) try {
    using namespace extremis::render_detail;
    require(argc == 2, "Expected GAME.LAB");
    const auto directory = std::filesystem::path(argv[1]).parent_path()/"DATA";
    vortex::first_person::RenderWorkers workers(3);
    for (unsigned zone = 0; zone < 30; ++zone) {
        const auto level = game_lab::loadLevel(argv[1],zone).level;
        const auto camera = initialCamera(level);
        const auto doors = doors::closedDoors(level);
        auto sprites = sprites::loadScene(level,directory);
        auto textures = wall_textures::load(directory,level.dalleBank,level.palBank);
        const auto overlays = wall_textures::loadWallOverlays(directory,level.palBank);
        vortex::first_person::RayWorld world;
        loadRayWorld(world,level,vortex::first_person::RayIndex::automatic);
        auto view = world.prepare(camera.renderPose(),{320,150,165,wallHeight,fov},&doors,
            vortex::OpeningStateView{doors::dos::phases,level.connectionStates});
        WorldLights fixtures(view,level);
        hud::State instruments;
        sprites::Scene shots,bomb;
        const auto prepare = [&](double seconds, bool blackout = false) {
            fixtures.prepare(view,&textures,&sprites,&shots,&bomb,instruments,seconds,blackout,&workers);
            return view.radiance->map().revision;
        };
        if (!zone) screenCases(textures,overlays);
        wall_animation::compose(textures,overlays,0);
        const auto first = prepare(0);
        const auto total = fixtures.sources().size();
        require(first && total && prepare(.01) == first,"empty or unstable light field");
        std::cout << zone+1 << ',' << total << ',' << view.radiance->field().stats().bytes << '\n';
        require(view.radiance->exposure(),"missing Vortex response");
        const auto initial = view.radiance->map().words;
        require(view.radiance->planeEmission(true) && !view.radiance->planeEmission(false),
                "ceiling material response");
        const auto dark = prepare(.02,true);
        require(dark != first && !view.radiance->planeEmission(true) &&
                !view.radiance->field().stats().rays && !fixtures.litObjects() &&
                std::all_of(fixtures.sources().begin(),fixtures.sources().end(),
                            [](const auto& source) { return !source.intensity; }),
                "power loss left an electrical fixture on or recast geometry");
        require(prepare(.03,true) == dark,"steady blackout republished");
        prepare(.04);
        require(view.radiance->map().words == initial && !view.radiance->field().stats().rays,
                "power restoration vs cold");
        const auto mounted = [&](double x, double y) {
            return std::any_of(fixtures.sources().begin(),fixtures.sources().end(),[=](const auto& source) {
                return source.shape == vortex::lighting::Shape::Rectangle &&
                       source.position.x == x && source.position.y == y &&
                       source.direction().z < -.99 && source.intensity > 0;
            });
        };
        if (zone == 1) require(!mounted(2503.125,2296.875),"fixture in inner ring");
        if (zone == 22) require(mounted(1832.8125,859.375),"missing clipped SOL4 group");
        if (zone == 2) {
            require(level.sectors.front().polygons.empty() && mounted(2503.125,3296.875) &&
                    mounted(2906.25,3500),"SOL5 rows missing in an unpartitioned sector");
            const auto& atlas = view.radiance->atlas();
            const auto& field = view.radiance->field();
            require(!field.visible({800,1030,90},{800,1190,90},atlas) &&
                    field.visible({800,1030,90},{940,1190,90},atlas),"native pillar shadow");
        }
        if (zone == 1 || zone == 2 || zone == 15) animationCases(sprites,fixtures,view,prepare);
        if (zone != 0) continue;
        const auto& field = view.radiance->field();
        const auto& atlas = view.radiance->atlas();
        require(fixtures.litObjects() && !field.visible({2500,2175,80},{2500,2350,1},atlas) &&
                field.visible({2500,2175,80},{2575,2350,1},atlas) &&
                !field.visible({1900,1700,96},{2100,1700,96},atlas),"green post core visibility");
        const auto post = std::find_if(fixtures.sources().begin(),fixtures.sources().end(),[](const auto& l) {
            return l.position.x == 2500 && l.position.y == 2300;
        });
        require(post != fixtures.sources().end() && post->position.z > 150 && post->position.z < 165 &&
                post->intensity > 0,"emitter mount");
        const auto rail = std::find_if(fixtures.sources().begin(),fixtures.sources().end(),[](const auto& l) {
            return l.shape == vortex::lighting::Shape::Rectangle && l.position.x > 3200 && l.position.y < 1200;
        });
        require(rail != fixtures.sources().end() && rail->direction().z < -.99 && rail->width > rail->height &&
                rail->height == 50 && rail->position.z == 254 && rail->radius > 256,"SOL mounting");
        auto turned = world.prepare({camera.x,camera.y,camera.angle+1.2},{320,150,165,wallHeight,fov},&doors,
            vortex::OpeningStateView{doors::dos::phases,level.connectionStates});
        const auto revision = view.radiance->map().revision;
        fixtures.prepare(turned,&textures,&sprites,&shots,&bomb,instruments,.04,false,&workers);
        require(turned.radiance->map().revision == revision && turned.radiance->map().words == initial,
                "camera rotation changed world shadow");
        const auto unlit = prepare(.05,true);
        wall_animation::compose(textures,overlays,21);
        require(prepare(.06,true) == unlit,"unpowered display republished");
        const auto floor = [&](double x) { return view.radiance->plane(x,2350,false); };
        const auto shadow = floor(2500);
        shots.objects.push_back({2500,2175,80,40,13});
        prepare(.07,true);
        require(floor(2500) == shadow && floor(2575) != shadow,"impact shadow behind post");
        shots.objects.front().x = 2650;
        prepare(.08,true);
        require(floor(2500) != shadow,"post shadow failed to follow moving light");
        shots.objects.clear();
        prepare(.09,true);
        prepare(.1);
        require(view.radiance->map().words != initial && !view.radiance->field().stats().rays,
                "screen energy update");
        const auto animated = view.radiance->map().words;
        prepare(.2,true);
        const auto blackout = view.radiance->map().words;
        require(blackout != animated && !field.stats().rays,"electrical interruption");
        instruments.weapon = 3;
        instruments.firing = true;
        prepare(.3,true);
        require(fixtures.sources().size() == total+1 && view.radiance->map().words != blackout,
                "missing flash during outage");
        const auto pulse = view.radiance->map().revision;
        require(prepare(.3,true) == pulse && prepare(.34,true) != pulse && !view.radiance->field().stats().rays,
                "paused or fading pulse");
        instruments.firing = false;
        prepare(.4);
        require(fixtures.sources().size() == total && view.radiance->map().words == animated,"flash lifetime");
        shots.objects.push_back({camera.x,camera.y,105,26,12});
        prepare(.5,true);
        require(fixtures.sources().size() == total+1 && view.radiance->map().words != blackout,"projectile");
        const auto travelling = view.radiance->map().words;
        shots.objects.front().image = 13;
        prepare(.6,true);
        require(view.radiance->map().words != travelling,"impact");
        bomb.objects.push_back({camera.x,camera.y,0,130,1});
        const auto impact = view.radiance->map().words;
        prepare(.7,true);
        require(fixtures.sources().size() == total+2 && view.radiance->map().words != impact,
                "concurrent explosion during outage");
        shots.objects.clear();
        bomb.objects.front().image = 0;
        prepare(.8);
        require(fixtures.sources().size() == total && view.radiance->map().words == animated,"retired effects");
        animationCases(sprites,fixtures,view,prepare);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
