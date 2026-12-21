#include "extremis/render/first_person/sprites/sprite_scene.h"

#include "extremis/resources/sector_coordinates.h"
#include "extremis/resources/sprite_bank.h"
#include "original_sprite_data.h"

#include <vortex/core/frame_sequence.h>
#include <vortex/render/first_person/sprites/image_animation.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <utility>

namespace sprites {
std::optional<double> worldHeight(unsigned bank, std::size_t image)
{
    static_assert(original::heights.size() == detail::objetCounts.size());
    if (!detail::hasObjetDimensions(bank, image)) return {};
    return original::heights[bank-1][image];
}

const vortex::sprites::SpriteProgram& original::animation(unsigned bank)
{
    static const auto programs=[] {
        using vortex::Playback;
        using vortex::sprites::ImageCycle;
        // Bank zero is the empty program, including for unrecognized bank IDs.
        std::array<vortex::sprites::SpriteProgram, detail::objetCounts.size() + 1> result;
        // EXE 0x14d1f..0x1517e. The patch and column tables use one-based
        // image IDs. Convert the inclusive native row spans once at load.
        const auto patch=[&](unsigned id,unsigned to,unsigned first,int x,int y,ImageCycle cycle,
                             unsigned stride=1,unsigned last=UINT32_MAX) {
            result[id].patches.push_back({to-1,first-1,x,y,cycle,stride,last});
        };
        const auto flow = [&](unsigned id, unsigned target, const auto& table) {
            const unsigned count = table[1];
            if (table.size() != 2 + 2 * count)
                throw std::logic_error("Invalid OBJET column table");
            vortex::sprites::ColumnFlow run{target - 1, 2, count & 1, {}};
            run.columns.reserve(count);
            for (unsigned col = 0; col < count; ++col) {
                const auto row = 2 + 2 * col;
                run.columns.push_back({int(table[0] + col), int(table[row]), int(table[row + 1] + 1)});
            }
            result[id].flows.push_back(std::move(run));
        };
        constexpr ImageCycle pair{{2,Playback::loop}},loop4{{4,Playback::loop}};
        constexpr ImageCycle ping3{{3,Playback::reflect}},ping4{{4,Playback::alternate}};
        flow(1,5,flow1);
        flow(1,6,flow2);
        patch(1,16,23,3,27,loop4,2);
        patch(1,16,24,3,51,loop4,2);
        patch(1,17,31,2,21,ping3);
        patch(1,18,34,15,65,{{5,Playback::reflect}});
        patch(1,18,39,15,88,pair);
        patch(1,18,41,15,104,loop4);

        patch(2,19,22,6,37,{{2,Playback::loop},2});
        patch(2,20,24,41,0,{{7},1,8});
        patch(2,21,31,24,10,{{14},1,32});
        flow(3,15,flow3);
        patch(3,14,30,19,22,ping3);
        patch(3,20,33,11,0,pair);
        patch(4,22,23,0,6,{{2,Playback::loop},4});
        patch(4,22,25,62,6,{{2,Playback::loop},4});
        flow(5,12,flow5);
        patch(5,13,15,5,60,{{6,Playback::reflect},1,32,0,10});
        patch(5,14,21,0,46,{{7,Playback::loop}});

        patch(7,26,28,8,34,ping4);
        patch(7,27,32,15,55,ping4);
        flow(8,23,flow8);
        patch(8,21,24,2,6,{{5,Playback::loop}});
        patch(8,22,29,4,14,ping3);
        for (int y:{21,30,40,48,57}) patch(9,18,28,2,y,{{8,Playback::alternate}},1,5);
        patch(9,19,34,7,36,{{8,Playback::alternate}},1,4);

        // Object records are zero-based. OBJET2 preserves the starting frame.
        result[2].ranges={{9,{{3,Playback::loop},2},true}};
        // 0x11e49 and 0x11ec3: half rate and a pulse only at phases 16..27.
        result[3].ranges={{15,{{4,Playback::alternate},2}},{22,{{7,Playback::reflect},1,32,16,12}}};
        // 0x11e0e and 0x11ef7: full rate, repeated endpoints.
        result[4].ranges={{26,ping4}};
        result[9].ranges={{13,ping4},{19,ping4},{23,ping4}};
        return result;
    }();
    return programs[bank<programs.size() ? bank : 0];
}

void composeImages(Scene& scene, unsigned tick, bool scroll)
{
    if (scene.animateImages && !original::animation(scene.objetBank).compose(scene.bank,tick,scroll))
        throw std::runtime_error("Invalid original OBJET animation image");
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
    // Animated material patches can include transparent electric arcs.
    // Preserve the actual fitting's mask before the first composition.
    for (const auto& patch : original::animation(scene.objetBank).patches) {
        auto& image = scene.bank.editImage(patch.destination);
        if (image.shadowMask.empty()) image.shadowMask = image.indices;
    }
    scene.animateImages=true;
    composeImages(scene,0,false);
    return scene;
}
} // namespace sprites
