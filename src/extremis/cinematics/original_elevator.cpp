#include "extremis/cinematics/original_elevator.h"

#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_blit.h>
#include <vortex/core/graphics/indexed_material.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <utility>
#include <vector>

namespace original_elevator {
Resources loadResources(const std::filesystem::path& directory) {
    auto background=anm_format::loadVga(directory/"A_LEVEL.VGA");
    auto sprites=spr_format::load(directory/"A_LEVEL.SPR");
    if(sprites.size()!=1) throw std::runtime_error("A_LEVEL.SPR must contain one image");
    return {std::move(background),std::move(sprites[0])};
}
Rectangle rectangle(int q) {
    const auto r=vortex::FrameTween{q,200}.rectangle({81,146,69,74},{100,6,97,105});
    return {r.x,r.y,r.width,r.height};
}
Presentation::Presentation(Resources resources,int delta):resources_(std::move(resources)) {
    const auto& s=resources_.sprite;
    if(resources_.background.frames.size() != 1 || !resources_.background.hasCompleteFrames() ||
       s.width!=97 || s.height!=105 || s.indices.size()!=97*105 || s.anchorX || s.anchorY)
        throw std::runtime_error("Invalid A_LEVEL resources");
    playback_.start({{Phase::Initial},{Phase::FadeIn,51},
                     {Phase::Move,1,vortex::StageGate::confirm},
                     {Phase::Hold,30},{Phase::FadeOut,51}},Phase::Done);
    const int extent = delta == -1 || delta == 1 ? 260 : 460;
    descending_ = delta < 0;
    start_ = descending_ ? extent : 0;
    end_ = descending_ ? 0 : extent;
    q_=std::int16_t(start_);pixels_.resize(64000);draw(q_);colors();
}
void Presentation::draw(int q) {
    drawnQ_=q;canvas_=resources_.background.frames[0];
    const auto r=rectangle(q); const auto& s=resources_.sprite;
    vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                        canvas_.data(),320,200,320,{r.x,r.y,r.w,r.h},0);

}
void Presentation::colors() {
    vortex::IndexedMaterial{canvas_.data(),320,200,resources_.background.palette.data()}.writeChannels(
        pixels_.data(),320,vortex::ChannelTransfer::brightness(brightness_,vortex::ChannelEncoding::nearestSixBits));
}
void Presentation::step() {
    if (!playback_.playing()) return;
    bool arrived=false;
    const auto stage=phase();
    if(stage==Phase::FadeIn) brightness_=2*int(playback_.frame());
    if(stage==Phase::FadeOut) brightness_=100-2*int(playback_.frame());
    if(stage==Phase::Move) {
        draw(q_);
        // The recovered acceleration law and the two arrival tests are asymmetric.
        const int distance=std::uint16_t(speed_)>>2;
        if(descending_) {
            speed_=std::int16_t(q_<start_/2+8?std::max(1,int(speed_)-1):int(speed_)+1);
            q_=std::int16_t(q_-distance);
            arrived=q_<=end_;
        } else {
            speed_=std::int16_t(speed_+(q_>end_/2-10?-1:1));
            q_=std::int16_t(q_+distance);
            arrived=q_>end_;
        }
    }
    playback_.advance(1,true,arrived);
    colors();
}
Phase Presentation::phase() const
{
    return playback_.stage();
}

int Presentation::q() const
{
    return drawnQ_;
}

int Presentation::brightness() const
{
    return brightness_;
}

bool Presentation::motor() const
{
    return phase()==Phase::Move || phase()==Phase::Hold;
}

const std::vector<std::uint8_t>& Presentation::indices() const
{
    return canvas_;
}

const std::vector<std::uint32_t>& Presentation::pixels() const
{
    return pixels_;
}
} // namespace original_elevator
