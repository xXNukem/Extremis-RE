#include "extremis/cinematics/original_ending.h"

#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_blit.h>
#include <vortex/core/graphics/indexed_material.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>

namespace original_ending {
namespace {
constexpr unsigned counts[]{16,1,12,1,52,12};
constexpr unsigned firstPasses=4;
// EXE 0x21823..0x21856, DOS sprites 1..13.
struct Position { int x, y; };
constexpr Position positions[]{{77,24},{78,24},{78,24},{79,23},{81,23},{82,23},{85,23},
    {87,22},{90,22},{84,22},{77,21},{69,21},{62,21}};
constexpr unsigned descentSprites = 7;

std::uint16_t framePeriod(Scene scene)
{
    switch (scene) {
    case Scene::Fseq1:
    case Scene::Fseq2: return 11;
    case Scene::Fseq4Poses: return 32;
    case Scene::Fseq5: return 13;
    default: return 14;
    }
}

int signedWord(std::uint16_t v) { return v<32768?int(v):int(v)-65536; }
}
Resources loadResources(const std::filesystem::path& directory) {
    Resources r;
    constexpr const char* names[]{"FSEQ1.ANM","FSEQ2_1.VGA","FSEQ3.ANM","FSEQ4_1.VGA","FSEQ5.ANM","FSEQ6.ANM"};
    static_assert(std::size(names) == std::size(counts));
    static_assert(std::size(names) == r.visuals.size());
    for (std::size_t i = 0; i < r.visuals.size(); ++i) {
        const auto path = directory / names[i];
        r.visuals[i] = counts[i] == 1 ? anm_format::loadVga(path) : anm_format::load(path);
    }
    r.sprites[0]=spr_format::load(directory/"FSEQ2_2.SPR");
    r.sprites[1]=spr_format::load(directory/"FSEQ4_2.SPR");
    return r;
}
const char* soundFile(Sound sound) {
    constexpr const char* names[]{"","MONSTRE.DSS","VENT.DSS","LABO.DSS","BARGE2.DSS","RADAR.DSS"};
    static_assert(std::size(names) == unsigned(Sound::Count));
    if (unsigned(sound) >= std::size(names)) throw std::out_of_range("Invalid ending sound");
    return names[unsigned(sound)];
}
Presentation::Presentation(Resources resources,EntryImage entry)
    :entryPixels_(std::move(entry.rgba)),resources_(std::move(resources)),palette_(entry.palette),canvas_(std::move(entry.indices)) {
    if(!entryPixels_.empty() && entryPixels_.size()!=64000) throw std::runtime_error("Invalid ending RGBA canvas");
    if(canvas_.size()!=64000) throw std::runtime_error("Invalid ending entry canvas");
    for (std::size_t i = 0; i < resources_.visuals.size(); ++i) {
        const auto& a=resources_.visuals[i];
        if(a.frames.size()!=counts[i]) throw std::runtime_error("Unsupported FSEQ frame count");
        if (!a.hasCompleteFrames()) throw std::runtime_error("Invalid FSEQ canvas");
    }
    constexpr std::size_t expected[]{descentSprites, std::size(positions)};
    for (std::size_t bank = 0; bank < std::size(expected); ++bank) {
        if (resources_.sprites[bank].size() != expected[bank]) throw std::runtime_error("Unsupported FSEQ sprite count");
        for(const auto& s:resources_.sprites[bank])
            if (!s.fits(320, 200) || s.anchorX || s.anchorY) throw std::runtime_error("Invalid FSEQ sprite");
    }
    colors(true,true);
}
unsigned Presentation::visual() const {
    switch(scene_) {
    case Scene::Fseq1:return 0;
    case Scene::Fseq2:return 1;
    case Scene::Fseq3:return 2;
    case Scene::Fseq4Move:case Scene::Fseq4Poses:return 3;
    case Scene::Fseq5:return 4;
    default:return 5;
    }
}
bool Presentation::poses() const { return scene_==Scene::Fseq2 || scene_==Scene::Fseq4Poses; }
void Presentation::cue(unsigned voice,Sound sound,unsigned volume) { cues_.push_back({voice,sound,volume}); }
std::vector<Cue> Presentation::takeCues()
{
    return std::exchange(cues_, {});
}
void Presentation::enter(Scene scene) {
    scene_=scene;ticks_=0;retraces_=0;motionTime_=0;
    cut_=false;
    playback_.reset();
    if(scene==Scene::Hold) {cue(1,Sound::Radar,48);return;}
    if(scene==Scene::Fade) {amount_=100;return;}
    if(scene==Scene::Done) {
        cue(1);cue(0);canvas_.assign(64000,0);pixels_.assign(64000,255);return;
    }
    if(scene!=Scene::Fseq4Move) {
        unsigned frames = counts[visual()];
        if (scene == Scene::Fseq2) frames = 48;
        if (scene == Scene::Fseq4Poses) frames = std::size(positions);
        const auto passes = scene == Scene::Fseq1 ? firstPasses : 1u;
        const auto reveal = scene == Scene::Fseq1 || scene == Scene::Fseq6 ? 26u : 0u;
        // The DOS signed comparison also counts time spent awaiting retrace and revealing.
        playback_.start({frames, framePeriod(scene), vortex::IntervalOrigin::selection, passes, reveal, 32767});
    }
    if(scene==Scene::Fseq4Poses) {playback_.advance(0,true);compose();return;}
    if(scene==Scene::Fseq1) {
        cue(0,Sound::Monster,64);return; // Retain gold DAC until reveal.
    }
    cue(0);
    switch(scene) {
    case Scene::Fseq2:cue(0,Sound::Wind,48);break;
    case Scene::Fseq3:cue(0,Sound::Wind,32);break;
    case Scene::Fseq4Move:cue(0,Sound::Labo,48);break;
    case Scene::Fseq5:cue(0,Sound::Barge,48);break;
    case Scene::Fseq6:cue(0,Sound::Radar,48);break;
    default:break;
    }
    // Explicit black boundary, but no invented DOS disk-loading duration.
    cut_=true;canvas_.assign(64000,0);pixels_.assign(64000,255);
}
void Presentation::colors(bool blend,bool gold) {
    const auto channel=blend ?
        vortex::ChannelTransfer::tint(amount_,{gold?63u:0u,gold?48u:0u,0}) :
        vortex::ChannelTransfer::brightness(amount_,vortex::ChannelEncoding::nearestSixBits);
    if(scene_==Scene::Gold) entryTint_=amount_;
    if(scene_==Scene::Gold && !entryPixels_.empty()) {
        vortex::applyChannelTables(entryPixels_.data(),pixels_.data(),64000,vortex::makeChannelTables(channel),true);
        return;
    }
    vortex::IndexedMaterial{canvas_.data(),320,200,palette_.data()}.writeChannels(pixels_.data(),320,channel);
}
void Presentation::sprite(unsigned bank,unsigned number,int x,int y) {
    const auto& s=resources_.sprites[bank][number-1];
    vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                        canvas_.data(),320,200,320,{x,y,s.width,s.height},0);

}
void Presentation::compose() {
    const auto& a=resources_.visuals[visual()];palette_=a.palette;canvas_=a.frames[0];amount_=100;
    if(scene_==Scene::Fseq2) {
        constexpr vortex::FrameSequence descent{descentSprites, vortex::Playback::reflect};
        sprite(0,1+descent.sample(pose()).frame,154,102+int(pose()));
    } else if (scene_ == Scene::Fseq4Move) {
        const auto x = vortex::FrameTween{signedWord(motionTime_), 320}.between(274, positions[0].x);
        sprite(1, 1, x, positions[0].y);
    } else {
        const auto index = pose();
        sprite(1, index + 1, positions[index].x, positions[index].y);
    }
    colors();
}
void Presentation::presentFrame() {
    const auto& a=resources_.visuals[visual()];
    canvas_=a.frames[frame()];palette_=a.palette;amount_=100;
    colors(playback_.revealing(),scene_==Scene::Fseq1);
}
void Presentation::advance(double seconds,bool /*escape*/) {
    if(!std::isfinite(seconds) || seconds<0 || scene_==Scene::Done) return;
    const auto [whole,retrace]=clock_.advance(seconds);
    step(std::uint16_t(whole),retrace);
}
void Presentation::step(std::uint16_t elapsedTicks,bool retrace) {
    if(scene_==Scene::Done) return;
    if(scene_==Scene::Gold) {
        if(!retrace) return;
        colors(true,true);
        if(!vortex::advanceToFrame(amount_,100,4)) enter(Scene::Fseq1);
        return;
    }
    if(cut_) {cut_=false;elapsedTicks=0;}
    if(scene_==Scene::Hold) {
        if(retrace && vortex::stepUntil(retraces_,350)) enter(Scene::Fade);
        return;
    }
    if(scene_==Scene::Fade) {
        if(!retrace) return;
        colors();
        if(!vortex::advanceToFrame(amount_,0)) enter(Scene::Done);
        return;
    }
    if(scene_==Scene::Fseq4Move) {
        ticks_=std::uint16_t(ticks_+elapsedTicks);
        if(!retrace) return;
        compose(); // Draw at previous t, then accumulate the time spent awaiting retrace.
        motionTime_=std::uint16_t(motionTime_+ticks_);ticks_=0;
        if(signedWord(motionTime_)>=320) enter(Scene::Fseq4Poses);
        return;
    }
    switch(playback_.advance(elapsedTicks,poses() || retrace)) {
    case vortex::FrameAction::publish:
        if(poses()) compose(); else presentFrame();
        break;
    case vortex::FrameAction::reveal:
        colors(true,scene_==Scene::Fseq1);
        vortex::advanceToFrame(amount_,0,4);
        break;
    case vortex::FrameAction::complete:
        enter(static_cast<Scene>(unsigned(scene_)+1));
        break;
    default: break;
    }
}
Scene Presentation::scene() const
{
    return scene_;
}

Phase Presentation::phase() const
{
    if(cut_) return Phase::Cut;
    switch(scene_) {
    case Scene::Gold:return Phase::Tint;
    case Scene::Hold:return Phase::Hold;
    case Scene::Fade:return Phase::Fade;
    case Scene::Done:return Phase::Done;
    case Scene::Fseq4Move:return Phase::Move;
    default:
        if(playback_.pending()) return Phase::Frame;
        return playback_.revealing()?Phase::Reveal:Phase::Wait;
    }
}

unsigned Presentation::frame() const
{
    return poses()?0:playback_.frame();
}

unsigned Presentation::pass() const
{
    return scene_==Scene::Gold?1:scene_==Scene::Fseq1?playback_.pass()+1:firstPasses;
}

unsigned Presentation::pose() const
{
    return poses()?playback_.frame():0;
}

unsigned Presentation::amount() const
{
    return amount_;
}

const std::vector<std::uint8_t>& Presentation::indices() const
{
    return canvas_;
}

const std::vector<std::uint32_t>& Presentation::pixels() const
{
    return pixels_;
}
} // namespace original_ending
