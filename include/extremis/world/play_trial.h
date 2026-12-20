#pragma once
#include "extremis/world/door.h"
#include "extremis/world/player_collision.h"
#include <vortex/core/math/constants.h>
#include <vortex/world/trial.h>
#include <cmath>
#include <set>

namespace extremis {
// Applied before collision, actor and artwork preparation. Never write GAME.LAB.
inline void applyTrial(game_lab::Level& level,const vortex::world::Trial& trial) {
    using C=vortex::world::Change;
    const auto require=[](bool ok,const char* why) { if (!ok) throw std::runtime_error(why); };
    const auto local=[&](const game_lab::Sector& s,double x,double y) {
        x-=s.gx;
        y-=s.gy;
        require(x>=0 && y>=0 && x<=65535 && y<=65535 && x==std::floor(x) && y==std::floor(y),
                "Placement must use integral coordinates inside the original sector");
        return game_lab::Vertex{std::uint16_t(x),std::uint16_t(y)};
    };
    const auto doorsAtLoad=doors::closedDoors(level);
    std::set<std::size_t> states;
    const auto originalStart=level.playerStart;
    bool placed=false;
    for (const auto& change:trial.changes) {
        auto i=change.id;
        const auto& v=change.values;
        if (change.kind==C::endpoint || change.kind==C::surface) {
            bool bound=false;
            for (auto& s:level.sectors) {
                if (i>=s.walls.size()) { i-=s.walls.size(); continue; }
                auto& wall=s.walls.at(i);
                if (change.kind==C::surface) {
                    require(change.slot<256 && !game_lab::isConnectionWall(wall.type),"Unsupported wall family");
                    wall.type=std::uint16_t((wall.type&0xff00)|change.slot);
                } else {
                    const auto id=change.slot?wall.vertexB:wall.vertexA;
                    for (const auto& obj:s.entitiesA)
                        require(obj.vertex!=id,"Vertex is shared with a native object");
                    s.vertices.at(id)=local(s,v[0],v[1]);
                }
                bound=true;
                break;
            }
            require(bound,"Cannot reshape a connection leaf");
        } else if (change.kind==C::start) {
            require(!placed && change.slot<=1 && std::isfinite(v[2]),"Invalid start edit");
            placed=true;
            const auto turns=std::remainder(v[2],2*vortex::math::pi)*360/vortex::math::pi;
            const auto angle=std::uint16_t((std::lround(turns)+720)%720);
            // A native spawn can lie exactly on a polygon edge. A heading edit
            // keeps its original owner. Play from camera always locates anew.
            if (!change.slot && originalStart) {
                const auto& start=*originalStart;
                const auto& sector=level.sectors.at(start.sector);
                if (v[0]==double(sector.gx)+start.x && v[1]==double(sector.gy)+start.y) {
                    level.playerStart->angle=angle;
                    continue;
                }
            }
            const auto location=collision::locate(level,{v[0],v[1]});
            require(bool(location),"Start is outside the playable polygons");
            auto p=local(level.sectors.at(location->sector),v[0],v[1]);
            level.playerStart=game_lab::PlayerStart{location->sector,p.x,p.y,angle};
        } else if (change.kind==C::entity) {
            bool bound=false;
            for (auto& s:level.sectors) {
                if (i>=s.entitiesA.size()) { i-=s.entitiesA.size(); continue; }
                require(!v[2] && s.vertices.size()<65535,"Object rotation is not native");
                auto& obj=s.entitiesA.at(i);
                obj.vertex=std::uint16_t(s.vertices.size());
                s.vertices.push_back(local(s,v[0],v[1]));
                bound=true;
                break;
            }
            require(bound,"Only native placements can be relocated");
        } else if (change.kind==C::door) {
            const auto key=doorsAtLoad.at(i).stateIndex;
            auto& word=level.connectionStates.at(key);
            require(v[0]>=0 && v[0]<=1 && v[2]<=4,"Invalid connection phase");
            const auto phase=std::lround(v[0]*60);
            const auto locked=change.slot?(word&doors::dos::locked):(v[1]?doors::dos::locked:0);
            const auto next=std::uint16_t((phase==60?64:phase)|locked|(v[2]==1?doors::dos::opening:0));
            require(states.insert(key).second || word==next,"Conflicting linked door edits");
            word=next;
        } else throw std::runtime_error("Unsupported sector edit");
    }
}
}
