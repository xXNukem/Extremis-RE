#include "extremis/world/door.h"

#include "extremis/resources/sector_coordinates.h"

#include <vortex/world/navigation.h>
#include <vortex/core/geometry/segment.h>
#include <vortex/core/geometry/opening_geometry.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace doors {
void dos::updateTable(std::vector<std::uint16_t>& states, std::uint16_t counter)
{
    phases.cycle().advance(states,increment(counter));
}

std::uint16_t dos::update(std::uint16_t state, std::uint8_t delta)
{
    return phases.cycle().advance(state,delta);
}

double visibleFraction(std::uint16_t state) {
    return dos::phases.coverage(state).visibleFraction;
}

namespace {
bool same(Point a, Point b) { return a.x == b.x && a.y == b.y; }

struct Candidate {
    std::size_t sector;
    std::uint16_t stateIndex;
    Face face;
};

std::vector<Candidate> candidates(const game_lab::Level& level)
{
    std::vector<Candidate> result;
    for (std::size_t i = 0; i < level.sectors.size(); ++i) {
        const auto& sector = level.sectors[i];
        for (const auto& wall : sector.walls) {
            if (!game_lab::isConnectionWall(wall.type) || wall.extra >= level.connectionStates.size()) continue;
            const auto state = level.connectionStates[wall.extra];
            // Only the two closed words observed in level 1 are supported.
            if (state != 0 && state != dos::locked) continue;
            const auto points = game_lab::wallEndpoints(sector, wall);
            if (!points) continue;
            const auto& [a, b] = *points;
            if (same(a, b)) continue;
            const auto material = static_cast<std::uint16_t>(wall.type & 0xff);
            result.push_back({i, wall.extra, {a, b, material}});
        }
    }
    return result;
}

bool reversedPair(const Candidate& a, const Candidate& b)
{
    return a.sector != b.sector &&
           same(a.face.a, b.face.b) && same(a.face.b, b.face.a);
}
} // namespace

bool connectionEnabled(const game_lab::Level& level, std::uint16_t stateIndex)
{
    return stateIndex < level.connectionStates.size() &&
           dos::connected(level.connectionStates[stateIndex]);
}

std::vector<bool> connectedSectors(const game_lab::Level& level, std::size_t start)
{
    return vortex::navigation::reachable(level.sectors.size(),start,[&](std::size_t node,auto visit) {
        const auto& sector=level.sectors[node];
        for (std::size_t i = 0; i < sector.neighborWallCount(); ++i)
            if (connectionEnabled(level,sector.walls[i].extra)) visit(sector.neighbors[i]);
    });
}

std::optional<Face> visibleFace(const game_lab::Level& level, const Door& door, const Face& closedFace)
{
    const auto span=vortex::OpeningStateView{dos::phases,level.connectionStates}(door);
    if (span == 0) return {};
    const auto line=vortex::retractedSegment({closedFace.a,closedFace.b},span);
    return Face{line.a,line.b,closedFace.material,span};
}

std::vector<Door> closedDoors(const game_lab::Level& level)
{
    const auto faces = candidates(level);
    std::vector<Door> result;
    vortex::pairOpeningFaces(faces,[](const Candidate& c){ return c.stateIndex; },reversedPair,
        [&](const Candidate& a,const Candidate& b){ result.push_back({a.stateIndex,{a.face,b.face}}); });
    return result;
}
} // namespace doors
