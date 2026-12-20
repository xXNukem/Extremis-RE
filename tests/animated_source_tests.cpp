#include "extremis/render/first_person/materials/wall_animation.h"
#include "extremis/resources/game_lab.h"
#include "test_check.h"
#include <vortex/world/provider.h>
#include <vortex/world/level_validation.h>
#include <iostream>

namespace extremis_source { vortex::world::OpenLevelSource open; }

int main(int argc,char** argv) try {
    using extremis_test::check;
    if (argc!=2) return 2;
    const auto lab=std::filesystem::u8path(argv[1]);
    const auto data=lab.parent_path()/"DATA";
    auto source=extremis_source::open(lab);
    check(source->count()==30,"Missing zones");
    for (unsigned i=0;i<source->count();++i) {
        const auto level=vortex::world::inspect(*source,i);
        const auto zone=game_lab::loadLevel(lab,i).level;
        auto native=wall_textures::load(data,zone.dalleBank,zone.palBank);
        if (native.textures.size()<14) {
            check(level.animations.empty(),"Unexpected wall animation");
            continue;
        }
        const auto patches=wall_textures::loadWallOverlays(data,zone.palBank);
        if (!i) {
            // Preserve the original catalog check independently of images appended by the adapter.
            std::size_t count=level.images.size(),texels=0;
            for (const auto& entry:level.animations)
                for (auto f:entry.second.frames())
                    count=std::min(count,level.materials.at(f.image).image);
            for (std::size_t j=0;j<count;++j) texels+=level.images[j].rgb.pixels.size();
            check(count==120 && texels==447430,"Original image catalog changed");
        }
        for (unsigned t=0;t<384;++t) {
            wall_animation::compose(native,patches,std::uint16_t(t));
            for (unsigned id:{11u,12u,13u}) {
                const auto& clip=level.animations.at(id);
                const auto frame=clip.sample(t*wall_animation::Clock::provisionalTickSeconds);
                const auto& picture=level.images.at(level.materials.at(frame.image).image).rgb;
                const auto& expected=native.textures.at(id);
                check(picture.width==expected.width && picture.height==expected.height &&
                      std::equal(picture.pixels.begin(),picture.pixels.end(),expected.pixels.begin(),
                            [](auto x,auto y){ return x.r==y.r && x.g==y.g && x.b==y.b; }),
                      "Editor frame differs from original wall composition");
            }
        }
        std::cout<<i<<" "<<level.animations.size()<<" tracks verified\n";
    }
    return 0;
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
