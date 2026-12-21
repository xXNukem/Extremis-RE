#pragma once

#include "extremis/gameplay/enemies/enemy_effects.h"
#include "extremis/gameplay/player/camera.h"
#include "extremis/gameplay/player/player_vitals.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/world/door.h"
#include "extremis/world/player_collision.h"

#include <vortex/core/rational_time.h>
#include <vortex/effects/particle_visuals.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace vortex { struct RegionActorOrder; }
namespace enemies {
struct ShotHit { std::size_t enemy; double distance; };
class System {
public:
    void load(const game_lab::Level& level, const std::filesystem::path& directory);
    void update(const game_lab::Level& level, const Camera& player, const collision::World& walls,
                player::Vitals& vitals, double seconds, bool active,
                const std::function<void(double)>& movePlayer = {},
                const std::function<void()>& recoilPlayer = {},
                const std::vector<doors::Door>& dynamicDoors = {},
                const sprites::Scene* objets = nullptr);
    std::optional<ShotHit> trace(const Camera& view, collision::Point origin,
                                collision::Point direction, double range) const;
    void hit(std::size_t enemy, unsigned weapon, double angle,
             std::optional<vortex::effects::Vec3> impact = {});
    void updateGenerators(const game_lab::Level& level, const Camera& camera, std::uint16_t ticks,
                          std::uint16_t& campaignAccumulator);
    std::vector<unsigned> blast(game_lab::Level& level, game_lab::Vertex origin);
    void constrainPlayer(const game_lab::Level& level, const Camera& before, Camera& after,
                         const collision::World& walls) const;
    std::vector<unsigned> takeSounds();
    // DOS connected-sector membership, shared with behavior 2 activation.
    // The connection words in level decide visibility. Moving door faces are ignored.
    bool blocksInterface(const game_lab::Level& level, const Camera& camera,
                         const std::vector<doors::Door>& dynamicDoors = {}) const;
    // MONS9 death requests the DOS ending; presentation remains with the caller.
    bool terminalDefeated() const;
    void clearPlayerImpact(); // Shuttle common cleanup, EXE 0xc7bc.
    bool reacting() const;
    unsigned simulationTicks() const;
    const DeathEffects& effects() const;
    const std::vector<vortex::effects::Decal>& goreDecals() const { return gore_.decals(); }
    const vortex::effects::ParticleVisuals& goreVisuals() const { return gore_.visuals(); }
    void setEnhancedGore(bool enabled);
    void syncGoreSurfaces(const game_lab::Level& level, const std::vector<doors::Door>& doors);
    const sprites::Scene& scene() const;
    const std::vector<game_lab::EnemyRecord>& records() const;
    // Only actors that attempted a real inter-sector pursuit step this frame.
    const std::vector<doors::EnemyDoorAttempt>& doorRequestCandidates() const { return doorRequestCandidates_; }
    const std::vector<std::uint16_t>& sceneRecordIds() const { return objectRecords_; }
private:
    sprites::Scene scene_;
    // One entry per visible instance, in scene order. Removed records have no entry.
    std::vector<std::uint16_t> objectRecords_;
    DeathEffects effects_;
    std::vector<game_lab::EnemyRecord> records_;
    // Per level. Preserve existing paint and continue repainting at saturation.
    static constexpr std::size_t paintTiles=10240;
    vortex::effects::ParticleScene gore_{
        vortex::effects::Limits{160,1024,true,paintTiles,{},128u*1024*1024,paintTiles},false};
    collision::World goreWorld_;
    std::vector<doors::EnemyDoorAttempt> doorRequestCandidates_;
    std::vector<collision::Point> origins_;
    std::vector<std::array<std::uint8_t,8>> masks_;
    std::vector<unsigned> sounds_;
    std::vector<unsigned> recoil5_;
    double accumulator_=0;
    unsigned reaction_=0, attackIndex_=0, ticks_=0;
    unsigned newSuitFlashes_=0;
    vortex::ActiveIntervals intervals_;
    unsigned bank_=1;
    double speed_=30, baseElevation_=0;
    bool terminalDefeated_=false;
    bool directionalCycle_=false;
    double baseHeight_=270;
    void rebuildScene();
    collision::Point position(std::size_t index) const;
    // A supplied lookup may itself be empty when the camera is outside all polygons.
    static std::vector<bool> visibleSectors(const game_lab::Level& level, const Camera& camera,
                                           const std::optional<collision::Location>* knownLocation = nullptr);
    void finishDeath(std::size_t index, const Camera& camera);
    void startReaction();
    void waitFrame(game_lab::EnemyRecord& enemy, bool mirrorOnWrap) const;
    void advance5(std::size_t index, const game_lab::Level& level, const Camera& camera,
                  const collision::World& walls, std::optional<collision::Location> playerLocation,
                  const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets);
    void step(const game_lab::Level& level, const Camera& player, const collision::World& walls,
              player::Vitals& vitals, const std::function<void()>& recoilPlayer,
              const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets);
    void move(std::size_t index, const game_lab::Level& level, const vortex::RegionActorOrder& order,
              const collision::World& walls, bool connectionMode,
              const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets);
    void advance(std::size_t index, const game_lab::Level& level, const Camera& player,
                 const collision::World& walls, std::optional<collision::Location> playerLocation,
                 const std::vector<doors::Door>& dynamicDoors, const sprites::Scene* objets);
};
} // namespace enemies
