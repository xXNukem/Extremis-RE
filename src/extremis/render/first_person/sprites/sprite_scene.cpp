#include <vortex/core/frame_sequence.h>
#include <vortex/render/first_person/sprites/image_edits.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/resources/sector_coordinates.h"
#include "original_sprite_data.h"

#include <array>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace sprites {
std::optional<double> worldHeight(unsigned bank, std::size_t image)
{
    if(bank<1 || bank>original::counts.size() || image>=original::counts[bank-1]) return {};
    return original::heights[bank-1][image];
}

void composeImages(Scene& scene, unsigned tick, bool scroll)
{
    if(!scene.animateImages) return;
    // EXE 0x14d1f..0x1517e. Convert its one-based sprite API here only.
    const auto patch=[&](unsigned to,unsigned from,int x,int y) {
        if (!to || !from || !vortex::sprites::copyImageRegion(scene.bank,to-1,from-1,x,y))
            throw std::runtime_error("Invalid original OBJET animation image");
    };
    const auto flow=[&](unsigned target,const auto& table) {
        if(!scroll) return;
        const auto count=table[1];
        if (!vortex::sprites::rotateImageColumns(scene.bank,target-1,count,(count^tick)&1,2,[&](unsigned col) {
            return vortex::sprites::ColumnRun{int(table[0]+col),int(table[2+2*col]),int(table[3+2*col]+1)};
        })) throw std::runtime_error("Invalid original OBJET column rotation");
    };
    const unsigned ping4=vortex::FrameSequence{4,vortex::Playback::alternate}.sample(tick).frame;
    const unsigned ping3=vortex::FrameSequence{3,vortex::Playback::reflect}.sample(tick).frame;
    switch(scene.objetBank) {
    case 1:
        flow(5,original::flow1); flow(6,original::flow2);
        patch(16,23+2*(tick&3),3,27); patch(16,24+2*(tick&3),3,51);
        patch(17,31+ping3,2,21);
        patch(18,34+vortex::FrameSequence{5,vortex::Playback::reflect}.sample(tick).frame,15,65);
        patch(18,39+(tick&1),15,88); patch(18,41+(tick&3),15,104); break;
    case 2:
        patch(19,22+((tick&2)>>1),6,37);
        patch(20,24+std::min(tick&7,6u),41,0);
        patch(21,31+std::min(tick&31,13u),24,10); break;
    case 3:
        flow(15,original::flow3); patch(14,30+ping3,19,22);
        patch(20,33+(tick&1),11,0); break;
    case 4:
        patch(22,23+((tick&4)>>2),0,6); patch(22,25+((tick&4)>>2),62,6); break;
    case 5: {
        flow(12,original::flow5);
        unsigned phase=tick&31; if(phase>=10) phase=0; if(phase>=6) phase=10-phase;
        patch(13,15+phase,5,60); patch(14,21+tick%7,0,46); break;
    }
    case 7: patch(26,28+ping4,8,34); patch(27,32+ping4,15,55); break;
    case 8:
        patch(21,24+tick%5,2,6); patch(22,29+ping3,4,14);
        flow(23,original::flow8); break;
    case 9: {
        const unsigned phase=vortex::FrameSequence{8,vortex::Playback::alternate}.sample(tick).frame;
        for(int y:{21,30,40,48,57}) patch(18,28+std::min(phase,5u),2,y);
        patch(19,34+std::min(phase,4u),7,36); break;
    }
    default: break; // OBJET6/10 have no OBJET-to-OBJET patch branch.
    }
    // 0x15180 onwards copies ADALLE into wall textures, not decorative sprites.
}

std::optional<std::size_t> imageIndex(std::uint16_t type, std::size_t count)
{
    const auto family = type & 0xf000;
    const std::size_t index = type & 0xff;
    if ((family != 0x4000 && family != 0x5000) || index >= count) return std::nullopt;
    return index;
}

Scene makeScene(const game_lab::Level& level, Bank bank)
{
    Scene scene;
    scene.bank = std::move(bank);
    scene.objetBank=level.objetBank;
    for (std::size_t s = 0; s < level.sectors.size(); ++s) {
        const auto& sector = level.sectors[s];
        for (std::size_t e = 0; e < sector.entitiesA.size(); ++e) {
            const auto& entity = sector.entitiesA[e];
            const auto image = imageIndex(entity.type, scene.bank.images.size());
            const auto height=image?worldHeight(level.objetBank,*image):std::nullopt;
            if (!height || *height==0 ||
                entity.vertex >= sector.vertices.size()) {
                ++scene.skipped;
                continue;
            }
            const auto [x, y] = game_lab::worldVertex(sector, entity.vertex);
            scene.objects.push_back({x, y, double(entity.param1), *height,
                *image, (entity.type & 0x0200) != 0, (entity.type & 0x0100) != 0});
            scene.placements.push_back({s, e, entity.type, entity.param2});
        }
    }
    return scene;
}

Scene loadScene(const game_lab::Level& level, const std::filesystem::path& directory)
{
    auto bank = load(directory, level.objetBank, level.palBank);
    auto scene=makeScene(level,std::move(bank));
    scene.animateImages=true;
    composeImages(scene,0,false);
    return scene;
}
} // namespace sprites
