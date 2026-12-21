#pragma once

#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/resources/texture_bank.h"
#include "extremis/resources/game_lab.h"
#include "extremis/ui/original_hud.h"

#include <vortex/render/first_person/ray_lighting.h>
#include <vortex/render/first_person/scene_renderer.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace extremis::render_detail {
// Lifetime matches one static RayWorld. Only presentation poses enter here.
class WorldLights {
public:
    WorldLights(const vortex::first_person::View&, const game_lab::Level&);
    void prepare(vortex::first_person::View&, const wall_textures::Bank*, const sprites::Scene* objects,
                 const sprites::Scene* shots, const sprites::Scene* bomb, const hud::State&,
                 double seconds, bool blackout, vortex::first_person::RenderWorkers*,
                 const sprites::Scene* actors = nullptr);
    // Borrow through the current draw. The bank and original poses stay intact.
    const std::vector<sprites::Instance>* litObjects() const {
        return litObjects_.empty() ? nullptr : &litObjects_;
    }
    const std::vector<vortex::lighting::Light>& sources() const { return lights_; }
private:
    struct Fixture {
        std::size_t material;
        double nominal;
    };
    bool updateFixtures(const wall_textures::Bank*, double supply);
    struct Signal {
        std::uint64_t revision{};
        double strength{};
        vortex::lighting::Color color{};
    };
    static Signal measure(std::uint64_t, const vortex::Texture&, unsigned bank, std::size_t image,
                          vortex::lighting::Color tint);
    const Signal& screen(const wall_textures::Bank&, std::size_t image);
    unsigned bank_;
    vortex::first_person::RayLighting field_;
    std::vector<vortex::lighting::Light> lights_;
    std::vector<Fixture> fixtures_;
    std::vector<sprites::Instance> litObjects_;
    std::array<std::optional<Signal>,3> screens_{};
    std::array<Signal,32> lamps_{};
    std::uint64_t catalog_{}, revision_{};
    double supply_{-1}, seconds_{};
    vortex::lighting::Pulses pulses_;
    bool firing_{};
    unsigned barrel_{};
};
}
