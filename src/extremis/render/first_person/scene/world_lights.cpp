#include "world_lights.h"

#include "extremis/render/first_person/materials/wall_animation.h"
#include "extremis/render/first_person/materials/wall_material.h"
#include "extremis/resources/sector_coordinates.h"
#include "extremis/world/player_collision.h"

#include <vortex/core/geometry/polygon.h>
#include <vortex/core/geometry/region.h>

#include <vortex/core/graphics/light.h>
#include <vortex/core/graphics/texture.h>
#include <vortex/core/math/constants.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace extremis::render_detail {
namespace {
using vortex::lighting::Color;
using vortex::lighting::Light;
using vortex::lighting::Vector;

// Authored profiles, independent of the DAC tint. Distances use level units.
struct Profile {
    Color color;
    double intensity, radius, falloff;
};
constexpr std::size_t ceilingSlot = 256;
constexpr Color ambient{.198f,.206f,.235f};
constexpr Color emergency{.036f,.042f,.057f};
constexpr Profile ceiling{{.54f,1,.19f},.50,445,1.65};
constexpr Profile pilot{{1,.29f,.07f},.32,275,1.8};
constexpr Profile amber{{1,.55f,.15f},.25,335,1.8};
constexpr Profile indicator{{.48f,1,.10f},.42,310,1.75};
constexpr Profile monitor{{.19f,1,.44f},.60,430,1.65};
constexpr Profile warning{{1,.22f,.055f},.53,415,1.65};
constexpr Profile strip{{.30f,1,.065f},.30,310,1.7};
constexpr Profile red{{1,.105f,.04f},.95,510,1.55};
constexpr Profile green{{.13f,1,.23f},.74,475,1.65};
constexpr Profile tube{{.46f,1,.16f},.45,390,1.7};
constexpr Profile spark{{1,.38f,.06f},.22,170,1.7};
constexpr Profile fire{{1,.27f,.045f},.49,330,1.6};
constexpr Profile plasma{{.32f,1,.07f},.44,320,1.7};
constexpr Profile detonation{{1,.55f,.19f},1.24,485,1.6};
constexpr Profile discharge{{.46f,1,.14f},.88,430,1.7};
constexpr Profile blast{{1,.45f,.12f},1.22,570,1.6};
constexpr Profile flash{{1,.60f,.18f},1.04,680,1.55};
constexpr Profile arc{{.38f,1,.08f},.75,645,1.55};

const Profile* wallProfile(unsigned bank, std::size_t image)
{
    switch (image) {
    case 0:
    case 1: return &amber;
    case 11: return &indicator;
    case 12: return &monitor;
    case 13: return &warning;
    default: break;
    }
    if ((bank == 2 || bank == 8) && image % 10 == 7 && image >= 17) return &strip;
    if (bank == 5 && (image == 17 || image == 19 || image == 27)) return &strip;
    if (bank == 9 && (image == 21 || image == 41)) return &tube;
    if (image >= 23 && image % 10 == 3) {
        if (bank == 8 && image == 33) return &indicator;
        if ((bank == 5 && image != 23) || (bank == 6 && (image == 33 || image == 53)) ||
            (bank == 9 && image != 23 && image != 43)) return nullptr;
        return &pilot;
    }
    return nullptr;
}

// Bright SOL windows in the 128x128 ceiling tile. Adjacent panes form
// one fixture. Pitch is measured in texels, zero selects the full period.
struct CeilingLayout {
    double x, y, width, height, pitchY;
    double power = 1;
};
constexpr CeilingLayout layouts[] = {
    {31,33,16,60,64}, {33,31,53,78,0}, {32,31,50,48,0}, {52,19,90,28,0},
    {33,31,34,46,0}, {33,96,38,47,0}, {32,32,46,57,64}, {67,25,38,30,0},
    {74,36,16,30,64,.78}, {70,49,10,9,0,.35}
};

// A rendered sector need not have navigation polygons. Its wall records
// (including portals) describe closed rings in vertex order, but the records
// themselves can be permuted. Keep inner rings as holes in the same footprint.
std::vector<vortex::regions::Footprint> unpartitionedCeilings(const game_lab::Level& level)
{
    std::vector<vortex::regions::Footprint> areas;
    for (const auto& sector : level.sectors) {
        if (!sector.polygons.empty() || sector.walls.empty()) continue;
        const auto count = sector.walls.size();
        std::vector<std::size_t> next(count,count);
        for (const auto& wall : sector.walls) {
            if (wall.vertexA < count && wall.verticesInRange(sector.vertices.size()))
                next[wall.vertexA] = wall.vertexB;
        }
        vortex::regions::Footprint area{};
        std::size_t start = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (next[i] >= count) break;
            area.vertices.push_back(game_lab::worldVertex(sector,static_cast<std::uint16_t>(i)));
            if (next[i] == start && i >= start+2) {
                area.vertices.push_back(game_lab::worldVertex(sector,static_cast<std::uint16_t>(start)));
                start = i+1;
            } else if (next[i] != i+1) break;
        }
        if (start != count) continue;
        const auto bounds = vortex::polygonBounds(area.vertices.size(),
            [&](std::size_t i) { return area.vertices[i]; });
        area.low = bounds.low;
        area.high = bounds.high;
        areas.push_back(std::move(area));
    }
    return areas;
}

const Profile* spriteProfile(unsigned bank, std::size_t image)
{
    switch (bank) {
    case 1:
        if (image == 2) return &red;
        if (image == 3) return &green;
        if (image == 4 || image == 5) return &tube;
        if (image == 9) return &indicator;
        if (image >= 15 && image <= 17) return &warning;
        break;
    case 2:
        if (image >= 9 && image <= 11) return &tube;
        if (image == 18 || image == 19 || image == 20) return &warning;
        break;
    case 5:
        if (image == 11 || image == 12) return &tube;
        if (image == 13) return &amber;
        break;
    case 8:
        if (image == 19 || image == 22) return &tube;
        if (image == 20 || image == 21) return &warning;
        break;
    }
    return nullptr;
}

// Calibrated against the composited luminous region in each native bank.
// Bank 0 denotes DALLE. Keep an unchanging mount while the patch animates.
struct SignalRegion {
    unsigned bank, image;
    int x, y, width, height;
    unsigned channel;
    double dark, bright, low, high;
};
constexpr SignalRegion regions[] = {
    {0,11,12,14,37,45, 0,54,87,.08,1.15},
    {0,12,10,25,41,17, 1,55.5,58.4,.56,1.14},
    {0,13,11,17,38,10, 1,64,69,.68,1.10},
    {1,4,4,13,14,8,    2,45,117,.85,1.05},
    {1,5,0,35,4,18,    2,79,130,.86,1.04},
    {1,15,3,27,13,31,  1,78,94,.48,1.04},
    {1,16,2,21,26,20,  0,111,130,.46,1.12},
    {1,17,15,65,3,45,  0,103,183,.22,1.06},
    {2,9,0,0,69,69,    1,50,57,.72,1.08},
    {2,10,0,0,69,69,   1,50,57,.72,1.08},
    {2,11,0,0,68,69,   1,50,57,.72,1.08},
    {2,18,6,37,21,33,  1,58,76,.58,1.06},
    {2,19,41,0,22,10,  0,54,78,0,.78},
    {2,20,24,10,12,7,  1,61,75,.22,.66},
    {5,11,6,43,20,8,   0,154,173,.85,1.05},
    {5,12,5,60,28,63,  1,0,77,0,1.60},
    {5,13,0,46,15,9,   0,62,90,.32,1.08},
    {8,20,2,6,17,53,   1,50,88,.43,1.06},
    {8,21,4,14,31,50,  0,48,62,0,.80},
    {8,22,5,16,15,10,  2,65,112,.84,1.05}
};

// Mount height as a fraction of the displayed image. Shadow geometry
// comes from the same world pose and opacity mask as every other sprite.
struct LightPost {
    unsigned bank, image;
    double centreFromTop;
};
constexpr LightPost posts[] = {
    {1,4,.33}, {1,5,.50}, {1,15,.47}, {1,16,.32},
    {2,18,.44}, {5,11,.48}, {8,20,.35}, {8,22,.33}
};

const LightPost* lightPost(unsigned bank, std::size_t image)
{
    for (const auto& post : posts)
        if (post.bank == bank && post.image == image) return &post;
    return nullptr;
}

Light source(std::uint64_t id, Vector position, const Profile& profile)
{
    Light l;
    l.id = id;
    l.position = position;
    l.color = profile.color;
    l.radius = profile.radius;
    l.intensity = profile.intensity;
    l.falloff = profile.falloff;
    return l;
}

Light panel(std::uint64_t id, const vortex::PreparedRaySurface& wall, double height, const Profile& p)
{
    // One world unit towards the visible side of the directed A->B face.
    const auto length = std::hypot(wall.edge.x,wall.edge.y);
    const auto centre = vortex::segmentPoint(wall.start,wall.finish,.5);
    return source(id,{centre.x+wall.edge.y/length,centre.y-wall.edge.x/length,height*.55},p);
}

constexpr std::uint64_t doorId = 5ull << 32;
constexpr std::uint64_t objectId = 1ull << 32, flightId = 2ull << 32;
constexpr std::uint64_t bombId = 3ull << 32, muzzleId = 4ull << 32;
}

WorldLights::WorldLights(const vortex::first_person::View& view, const game_lab::Level& level)
    : bank_(level.dalleBank), field_(view.scene,view.wallHeight,200,25,vortex::first_person::RayLighting::Options{ambient,{}})
{
    for (const auto& wall : view.scene.walls) {
        const auto image = wallTextureIndex(wall.material, 256);
        const auto* profile = image ? wallProfile(bank_,*image) : nullptr;
        if (!profile) continue;
        if (std::hypot(wall.edge.x,wall.edge.y) < 1) continue;
        lights_.push_back(panel(1+fixtures_.size(),wall,view.wallHeight,*profile));
        fixtures_.push_back({*image,profile->intensity});
    }
    if (bank_ == 0 || bank_ > std::size(layouts)) return;
    const auto grid = field_.grid();
    constexpr double period = wall_textures::solRepeatPeriod;
    static constexpr double unit = period/128;
    const auto first = [](double origin, double step, double texel) {
        const auto offset = texel*unit;
        return std::ceil((origin-offset)/step)*step + offset;
    };
    const auto areas = unpartitionedCeilings(level);
    const auto covered = [&](vortex::Point p) {
        return collision::locate(level,p) || std::any_of(areas.begin(),areas.end(),
            [p](const auto& area) { return area.contains(p); });
    };
    const auto mount = [&](double x, double y, CeilingLayout layout) {
        auto l = source(1+fixtures_.size(),{x,y,view.wallHeight-2},ceiling);
        l.shape = vortex::lighting::Shape::Rectangle;
        l.pitch = -vortex::math::pi*.5;
        // With zero yaw the rectangle's U axis follows world Y.
        l.width = layout.height*unit;
        l.height = layout.width*unit;
        l.side = .65;
        l.power = 1.1;
        l.intensity *= layout.power;
        fixtures_.push_back({ceilingSlot,l.intensity});
        lights_.push_back(std::move(l));
    };
    const auto install = [&](CeilingLayout layout) {
        const double rowStep = layout.pitchY ? layout.pitchY*unit : period;
        for (double y = first(grid.origin.y,rowStep,layout.y); y < grid.origin.y+grid.height*grid.pitch; y+=rowStep) {
            for (double x = first(grid.origin.x,period,layout.x); x < grid.origin.x+grid.width*grid.pitch; x+=period) {
                if (covered({x,y})) {
                    mount(x,y,layout);
                } else if (bank_ == 4 || bank_ == 8) {
                    // These tracks straddle the half-tile wall grid. A visible
                    // group can survive on just one side of the nominal centre.
                    auto half = layout;
                    half.width *= .5;
                    half.power *= .5;
                    const double offset = half.width*unit*.5;
                    for (const double side : {x-offset,x+offset})
                        if (covered({side,y})) mount(side,y,half);
                }
            }
        }
    };
    install(layouts[bank_-1]);
    // The lower row in SOL5 is offset. SOL8 has two tracks, each with
    // a short upper pane and an extended lower group spanning two panes.
    if (bank_ == 5) install({34,96,34,46,0});
    if (bank_ == 8) {
        install({124,25,39,30,0,.8});
        install({67,97,38,53,0});
        install({124,97,39,53,0,.8});
    }
    if (bank_ == 9) install({117,36,16,30,64,.78});
}

WorldLights::Signal WorldLights::measure(std::uint64_t revision, const vortex::Texture& t,
                                         unsigned bank, std::size_t image, Color tint)
{
    for (const auto& region : regions) {
        if (region.bank != bank || region.image != image) continue;
        const auto rgb = vortex::meanRgb(t,region.x,region.y,region.width,region.height);
        const auto peak = *std::max_element(rgb.begin(),rgb.end());
        if (!peak) return {revision,0,tint};
        const auto value = (rgb[region.channel]-region.dark)/(region.bright-region.dark);
        const auto power = region.low + (region.high-region.low)*std::clamp(value,0.,1.);
        const Color hue{float(rgb[0]/peak),float(rgb[1]/peak),float(rgb[2]/peak)};
        return {revision,power,tint*.7 + hue*.3};
    }
    return {revision,1,tint};
}

const WorldLights::Signal& WorldLights::screen(const wall_textures::Bank& walls, std::size_t image)
{
    auto& signal = screens_[image-11];
    const auto revision = walls.textureRevision(image);
    if (!signal || signal->revision != revision)
        signal = measure(revision,walls.textures[image],0,image,wallProfile(bank_,image)->color);
    return *signal;
}

bool WorldLights::updateFixtures(const wall_textures::Bank* walls, double supply)
{
    // Ignore animation revisions while the circuit is down. The supply edge
    // forces a read of the latest composed frames when power returns.
    if (!supply && !supply_) return false;
    const auto catalog = walls ? walls->generation.value() : 0;
    const auto revision = walls ? walls->revision : 0;
    const bool replaced = catalog != catalog_;
    if (!replaced && revision == revision_ && supply == supply_) return false;
    if (replaced) screens_ = {};
    catalog_ = catalog;
    revision_ = revision;
    supply_ = supply;
    bool changed = false;
    for (std::size_t i = 0; i < fixtures_.size(); ++i) {
        const auto fixture = fixtures_[i];
        const auto image = fixture.material;
        double power = image == ceilingSlot ? supply : 0;
        if (supply && walls && image < walls->textures.size() && vortex::validTexture(walls->textures[image])) {
            power = supply;
            if (wall_animation::isAnimated(image)) {
                const auto& signal = screen(*walls,image);
                changed |= !(lights_[i].color == signal.color);
                lights_[i].color = signal.color;
                power *= signal.strength;
            }
        }
        changed |= lights_[i].intensity != fixture.nominal*power;
        lights_[i].intensity = fixture.nominal*power;
    }

    return changed;
}

void WorldLights::prepare(vortex::first_person::View& view, const wall_textures::Bank* walls,
                          const sprites::Scene* objects, const sprites::Scene* shots,
                          const sprites::Scene* bomb, const hud::State& hud, double seconds,
                          bool blackout, vortex::first_person::RenderWorkers* workers,
                          const sprites::Scene* actors)
{
    const vortex::first_person::SpriteLayer casters[]{
        {objects ? &objects->bank : nullptr, objects ? &objects->objects : nullptr},
        {actors ? &actors->bank : nullptr, actors ? &actors->objects : nullptr}
    };
    field_.setCasters(casters,std::size(casters));
    field_.setPlaneEmission(true,blackout ? 0 : bank_==10 ? 205 : 150);
    field_.setAmbient(blackout ? emergency : ambient);
    const double supply = blackout ? 0. : 1.;
    bool changed = updateFixtures(walls,supply);
    auto count = fixtures_.size();
    const auto publish = [&](Light l) {
        if (count < lights_.size()) {
            const auto& old = lights_[count];
            if (old.id != l.id || old.key() != l.key() || !(old.color == l.color) ||
                old.intensity != l.intensity || old.birth != l.birth || (l.lifetime && seconds_ != seconds)) {
                changed = true;
                lights_[count] = std::move(l);
            }
        } else {
            changed = true;
            lights_.push_back(std::move(l));
        }
        ++count;
    };
    if (walls) {
        for (std::size_t i = 0; i < view.scene.dynamicSurfaces.size(); ++i) {
            const auto& face = view.scene.dynamicSurfaces[i];
            const auto image = wallTextureIndex(face.material,walls->textures.size());
            const auto* p = image ? wallProfile(bank_,*image) : nullptr;
            if (!p || face.textureSpan <= 0 || std::hypot(face.edge.x,face.edge.y) < 1) continue;
            auto l = panel(doorId+i,face,view.wallHeight,*p);
            l.intensity *= supply*face.textureSpan;
            if (supply && wall_animation::isAnimated(*image)) {
                const auto& signal = screen(*walls,*image);
                l.color = signal.color;
                l.intensity *= signal.strength;
            }
            publish(std::move(l));
        }
    }
    litObjects_.clear();
    if (objects) {
        const auto& bank = objects->bank;
        for (std::size_t i = 0; i < objects->objects.size(); ++i) {
            const auto& o = objects->objects[i];
            const auto* p = spriteProfile(objects->objetBank,o.image);
            if (!p || o.image >= bank.images.size() || o.image >= lamps_.size()) continue;
            const auto& image = bank.images[o.image];
            const auto& t = image.texture;
            if (!vortex::validTexture(t)) continue;
            const double anchor = double(image.anchorY)/t.height;
            const auto* post = lightPost(objects->objetBank,o.image);
            // OBJET1 9 has a luminous cap above a short stem.
            const double centre = post ? post->centreFromTop :
                                  objects->objetBank == 1 && o.image == 9 ? .14 : .5;
            const double z = o.z + (o.flipY ? centre-anchor : anchor-centre)*o.height;
            auto l = source(objectId+i,{o.x,o.y,std::clamp(z,1.,view.wallHeight-1)},*p);
            if (supply) {
                auto& lamp = lamps_[o.image];
                const auto revision = bank.imageRevision(o.image);
                if (lamp.revision != revision) lamp = measure(revision,t,objects->objetBank,o.image,p->color);
                l.color = lamp.color;
                l.intensity *= lamp.strength;
            } else l.intensity = 0;
            if (l.intensity > 0) {
                if (litObjects_.empty()) litObjects_ = objects->objects;
                litObjects_[i].emissionPeak = 155;
            }
            publish(std::move(l));
        }
    }

    pulses_.retire(seconds);
    if (hud.firing && hud.weapon && (!firing_ || hud.barrelPhase != barrel_)) {
        auto l = source(muzzleId,{view.camera.x,view.camera.y,view.projection.eyeHeight},
                        *hud.weapon >= 4 ? arc : flash);
        l.birth = seconds;
        l.animation.duration = l.lifetime = .085;
        l.animation.repeat = vortex::lighting::Repeat::Once;
        auto& curve = l.animation.tracks[0];
        curve.interpolation = vortex::lighting::Interpolation::Smooth;
        curve.keys = {{0,1},{.32,.68},{1,0}};
        pulses_.submit(std::move(l));
    }
    firing_ = hud.firing;
    barrel_ = hud.barrelPhase;
    for (const auto& pulse : pulses_.lights()) publish(pulse);
    if (shots) {
        for (std::size_t i = 0; i < shots->objects.size(); ++i) {
            const auto& o = shots->objects[i];
            if (o.image >= 26) continue;
            const auto weapon = std::min(o.image/4,std::size_t(5));
            const auto frame = o.image - 4*weapon;
            const auto& p = weapon >= 4 ? (frame ? discharge : plasma) :
                            weapon == 3 ? (frame ? detonation : fire) : spark;
            auto l = source(flightId+i,{o.x,o.y,o.z},p);
            if (frame) {
                constexpr double impact[] = {0,1,.74,.46,.32,.16};
                l.intensity *= impact[frame];
                if (weapon < 3) l.radius *= 1.32;
            } else l.intensity *= .7;
            publish(std::move(l));
        }
    }
    if (bomb && !bomb->objects.empty()) {
        const auto& o = bomb->objects.front();
        if (o.image == 1 || o.image == 2) {
            auto l = source(bombId,{o.x,o.y,std::min(135.,o.height*.5)},blast);
            l.intensity *= std::clamp(1.16-o.height/600.,.35,1.);
            publish(std::move(l));
        }
    }
    changed |= lights_.size() != count;
    lights_.resize(count);
    field_.update(view.scene,lights_,seconds,workers,!changed);
    seconds_ = seconds;
    view.radiance = &field_;
}
}
