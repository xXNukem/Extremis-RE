#pragma once

#include <vortex/effects/particle_visuals.h>
#include <vortex/render/first_person/decals/decal_material.h>

#include <array>
#include <cstdint>
#include <vector>

namespace enemies::gore {
// Single palette for both the moving droplets and the deposited marks.
// This belongs to Extremis RE, not to Vortex Engine.
inline constexpr std::array<vortex::decals::Material,8> alienMaterials{{
    {{14,96,26},{7,61,17},234},    // Deep green
    {{19,111,30},{9,69,19},234},
    {{23,131,36},{12,85,24},238},
    {{30,156,43},{17,105,30},239}, // Bright blood green, not neon
    {{17,120,33},{9,79,22},236},
    {{34,172,46},{20,117,32},237},
    {{15,102,29},{8,67,20},239},
    {{26,144,40},{13,93,27},239}
}};
inline std::vector<vortex::effects::ParticleVisualMaterial> particleMaterials()
{
    std::vector<vortex::effects::ParticleVisualMaterial> result;
    result.reserve(alienMaterials.size());
    for (const auto& m:alienMaterials) {
        // Match the average ink actually seen in the decal renderer, instead
        // of using its brighter primary color as the flying particle color.
        // Identical shade range as accumulated decals; choose one stable
        // mid-tone for each material. The engine varies material per particle.
        const auto mix=[](unsigned a,unsigned b) { return std::uint8_t((a*140+b*115+127)/255); };
        const vortex::Rgb shade{mix(m.primary.r,m.secondary.r),
            mix(m.primary.g,m.secondary.g),mix(m.primary.b,m.secondary.b)};
        result.push_back({shade,shade,12.0,0,.03,4});
    }
    return result;
}
} // namespace enemies::gore
