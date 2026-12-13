#include "extremis/cinematics/original_shuttle.h"
#include "extremis/resources/executable_text.h"
#include "extremis/ui/cinematic_text.h"
#include "extremis/ui/localization.h"

#include <vortex/core/frame_sequence.h>
#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/indexed_blit.h>
#include <vortex/core/graphics/indexed_material.h>
#include <vortex/core/math/random.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace original_shuttle {
namespace {
constexpr Stage stages[]{
    {"NAV_INTE.VGA","ALARME4.DSS",1,20},{"NAV_HANG.VGA","ALARME3.DSS",1,26},
    {"NAV_SEQ3.ANM","DEPART.DSS",61,16},{"NAV_SEQ4.ANM","BARGE2.DSS",49,19},
    {"VAIS_EXP.ANM","EXPLO.DSS",60,11},{"NAV_INTE.VGA","CABINE.DSS",1,20},
    {"NAV_SEQ7.ANM","BARGE2.DSS",60,21},{"NAV_SEQ8.ANM","BARGE1.DSS",62,20},
    {"ARR_BASE.ANM","BARGE1.DSS",62,20},{"FSEQ2_1.VGA","VENT.DSS",1,10}};
static_assert(std::size(stages) == unsigned(Scene::Done));

struct Instrument {
    int x, y, width;
    vortex::RevealTrack timing;
    int firstSprite;
};
constexpr Instrument instruments[]{
    {40, 11, 73, {16, 5}, 1},      {216, 10, 71, {18, 18}, 8},   {88, 110, 22, {14, 10}, 26},
    {120, 110, 22, {14, 8}, 36},   {152, 114, 4, {6, 13}, 44},   {161, 114, 4, {6, 13}, 57},
    {170, 114, 4, {6, 13}, 44},    {188, 109, 3, {15, 13}, 70},  {203, 110, 30, {14, 6}, 83}};
} // namespace

const Stage& stage(Scene scene)
{
    if (unsigned(scene) >= std::size(stages)) throw std::out_of_range("Invalid shuttle scene");
    return stages[unsigned(scene)];
}

Resources loadResources(const std::filesystem::path& directory) {
    Resources r;
    for (std::size_t i = 0; i < r.visuals.size(); ++i) {
        const auto path = directory / stages[i].visual;
        r.visuals[i] = stages[i].frames > 1 ? anm_format::load(path) : anm_format::loadVga(path);
    }
    constexpr const char* names[]{"NAV_INST.SPR","NAV_INS2.SPR","NAV_SEQ2.SPR","INBASE.SPR"};
    static_assert(std::size(names) == r.sprites.size());
    for (std::size_t i = 0; i < r.sprites.size(); ++i) r.sprites[i] = spr_format::load(directory / names[i]);
    std::ifstream exe(directory.parent_path()/"EXTREMIS.EXE",std::ios::binary);
    r.text = extremis::resources::readShuttleText(exe);
    return r;
}
Presentation::Presentation(Resources r,bool inherited):resources_(std::move(r)),escape_(inherited) {
    for (std::size_t i = 0; i < resources_.visuals.size(); ++i) {
        if(resources_.visuals[i].frames.size()!=stages[i].frames) throw std::runtime_error("Invalid shuttle frame count");
        if (!resources_.visuals[i].hasCompleteFrames()) throw std::runtime_error("Invalid shuttle frame");
    }
    constexpr unsigned counts[]{69, 89, 16, 7};
    for (std::size_t i = 0; i < std::size(counts); ++i) {
        if(resources_.sprites[i].size()!=counts[i]) throw std::runtime_error("Invalid shuttle sprite count");
        for (const auto& s : resources_.sprites[i])
            if (!s.fits(320, 200) || s.anchorX || s.anchorY) throw std::runtime_error("Invalid shuttle sprite");
        if(resources_.text[i].empty() || resources_.text[i].size()>1024) throw std::runtime_error("Invalid shuttle script");
    }
    enter(Scene::Startup);
}
std::vector<int> Presentation::takeCues()
{
    return std::exchange(cues_, {});
}
void Presentation::sprite(unsigned bank,int n,int x,int y,int w,int h) {
    if(n<1 || unsigned(n)>resources_.sprites[bank].size()) return;
    const auto& s = resources_.sprites[bank][unsigned(n) - 1];
    if (w < 0) {
        w = s.width;
        h = s.height;
    }
    if (w <= 0 || h <= 0) return;
    vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                        canvas_.data(),320,200,320,{x,y,w,h},0);
}
void Presentation::drawConsole()
{
    static_assert(std::size(instruments) == 9);
    instruments_.advance(tick_, [](std::size_t i) { return instruments[i].timing; },
        [&](std::size_t i, bool revealing, unsigned ordinal) {
            const auto& instrument = instruments[i];
            const int frame = int(ordinal);
            // The second instrument animates an inset over a fixed face (sprite 7).
            const bool inset = i == 1;
            if (revealing) {
                const int y = instrument.y + int(instrument.timing.revealFrames) - frame;
                sprite(1, inset ? 7 : instrument.firstSprite, instrument.x, y, instrument.width, 2 * frame);
                return;
            }
            if (inset) sprite(1, 7, instrument.x, instrument.y);
            sprite(1, instrument.firstSprite + frame, instrument.x + (inset ? 35 : 0),
                   instrument.y + (inset ? 2 : 0));
        });
    sprite(1, 6, 121, 0);
    const auto& text=resources_.text[script_];
    const std::string key="shuttle.script.0"+std::to_string(script_+1);
    const auto localized=localization::cinematicById(key,localization::current());
    if(!localized.empty()) {
        std::string framed="-------------------\r  ";
        for(std::size_t i=0;i<localized.size();++i) {
            if(i+2<localized.size() && localized.substr(i,3)==" / ") {framed+="\r  ";i+=2;}
            else framed+=localized[i];
        }
        framed+="\r-------------------";
        localization::drawIndexed(canvas_,resources_.sprites[0],framed,characters_,unsigned(text.size()),
            125,5,310,90,5,localization::movieGlyph);
    } else {
        const auto run=localization::nativeRun(resources_.sprites[0],text,localization::movieGlyph,{1,0,0,true});
        vortex::TextLayout box{125,5,5};
        box.prefix=characters_;
        vortex::TextCanvas<std::uint8_t>{canvas_.data(),320,200,320}.draw(run,box);
    }
    textDone_ = characters_ >= text.size();
    if (!textDone_) ++characters_;
}
void Presentation::colors(unsigned brightness) {
    vortex::IndexedMaterial{canvas_.data(),320,200,palette_.data()}.writeChannels(
        pixels_.data(),320,vortex::ChannelTransfer::brightness(brightness,vortex::ChannelEncoding::upperSixBits));
}
void Presentation::enter(Scene s) {
    scene_=s;ticks_=0;waiting_=false;cut_=false;
    movie_.reset();
    if(s==Scene::Done) return;
    const auto& clip = stage(s);
    if (clip.frames > 1) movie_.start({clip.frames, std::uint16_t(clip.interval + 1)});
    if (s==Scene::Hangar) hangar_.start({{s,36,vortex::StageGate::intervalOnPulse,27}},Scene::Nav3);
    cues_.push_back(-1);cues_.push_back(int(s));
    palette_=resources_.visuals[unsigned(s)].palette;palette_[0]=255;
    canvas_=resources_.visuals[unsigned(s)].frames[0];
    if(s==Scene::Startup) {sprite(1,89,0,39);background_=canvas_;colors();return;}
    if(s==Scene::Cruise) {
        script_=2;characters_=1;textDone_=false;tick_=true;total_=0;
        drawConsole();background_=canvas_;
        // Host deterministic RNG adaptation; original seed/state remains uncalibrated.
        std::uint32_t rng=0x22;
        const auto next=[&](){return vortex::math::lcg32(rng)>>8;};
        stars_.reset(200,[&](unsigned i) {
            int x=next()&2047;
            if ((200-i)&1) x=-x;
            const int z=(next()&4095)+1000;
            return vortex::effects::Star{x,int(next()&1023)-500,z};
        });
    } else background_=canvas_;
    cut_=true;std::fill(pixels_.begin(),pixels_.end(),255);
}
void Presentation::draw() {
    if (stage(scene_).frames > 1) {
        canvas_ = resources_.visuals[unsigned(scene_)].frames[frame()];
        if (scene_ == Scene::Nav3) {
            tick_ = true;
            drawConsole();
        }
    } else if (scene_ == Scene::Startup) {
        if(textDone_ && script_==0) {script_=1;characters_=1;textDone_=false;}
        canvas_=background_;drawConsole();
    } else if(scene_==Scene::Hangar) {
        const auto step=hangar_.frame();
        canvas_=background_;
        sprite(2,step<2?step+1:3+step%2,91,145);
        if(step>=12 && step<24) sprite(2,int(step%12)+5,16,21);
        background_=canvas_;
    } else if(scene_==Scene::Cruise) {
        if(textDone_) {characters_=1;if(total_>3200) script_=3;}
        canvas_=background_;drawConsole();background_=canvas_;
        drawStars();
    } else if (scene_ == Scene::Base) {
        canvas_ = background_;
        constexpr vortex::FrameSequence descent{7, vortex::Playback::reflect};
        sprite(3, 1 + descent.sample(delta_).frame, 154, y_);
    }
    colors();
}

void Presentation::drawStars()
{
    constexpr unsigned char colors[]{255, 6, 13, 17, 25, 31, 43, 82, 132, 159, 188, 248};
    stars_.advance({{0, 39, 320, 65}, 160, 71, 256},
        [&](int z) { return colors[std::min(int(std::size(colors)) - 1, z / 500)]; },
        [](int z, bool inside) {
            if (!inside) return z + 4000;
            const int next = z - 10;
            return next < 1000 ? next + 4000 : next;
        });
    stars_.draw(canvas_.data(), 320, 200, 320, 0);
}

void Presentation::stepBase(bool retrace)
{
    if (fade_) {
        if (!retrace) return;
        colors(brightness_);
        if (!vortex::advanceToFrame(brightness_, 0, 2)) enter(Scene::Done);
        return;
    }
    if (!waiting_) {
        draw();
        waiting_ = true;
        ticks_ = 0;
        return;
    }
    if (!vortex::consumeSampleInterval(ticks_, 11)) return;
    constexpr int deltas[]{-1, -3, -2, -1, 0, 0, -2, -2, -1, -1, -1, -1};
    y_ += deltas[delta_++ % std::size(deltas)];
    if (y_ > 100) {
        draw();
        return;
    }
    cues_.push_back(-1);
    fade_ = true;
    brightness_ = 100;
}

void Presentation::step(unsigned ticks,bool retrace,bool compose,bool escape) {
    if(scene_==Scene::Done) return;
    auto next=[&](){enter(static_cast<Scene>(unsigned(scene_)+1));};
    if(cut_) {cut_=false;return;}
    if(movie_.playing()) {
        if(!movie_.pending() && escape_ && escape) {next();return;}
        const auto event=movie_.advance(std::uint16_t(ticks),retrace);
        if(event==vortex::FrameAction::publish) draw();
        if(event==vortex::FrameAction::complete) {escape_=false;next();}
        return;
    }
    if(scene_==Scene::Hangar) {
        if(compose) draw();
        if(hangar_.advance(std::uint16_t(ticks),compose).complete) enter(hangar_.stage());
        return;
    }
    ticks_=(ticks_+ticks)&65535;
    if (scene_ == Scene::Base) {
        stepBase(retrace);
        return;
    }
    if(!compose) return;
    draw();
    const auto age=ticks_;
    tick_=vortex::consumeSampleInterval(ticks_,21);
    if(tick_ && scene_==Scene::Cruise) total_=(total_+age)&65535;
    const bool startupComplete = scene_ == Scene::Startup && script_ == 1;
    const bool cruiseComplete = scene_ == Scene::Cruise && total_ > 4800;
    if (textDone_ && (startupComplete || cruiseComplete)) next();
}
void Presentation::advance(double seconds,bool escape) {
    const auto [ticks,sample]=clock_.advance(std::max(0.0,seconds));
    step(static_cast<unsigned>(ticks),sample,sample,escape);
}
Scene Presentation::scene() const
{
    return scene_;
}

unsigned Presentation::frame() const
{
    return movie_.frame();
}

bool Presentation::escapeEnabled() const
{
    return escape_;
}

const std::vector<std::uint32_t>& Presentation::pixels() const
{
    return pixels_;
}

const std::vector<std::uint8_t>& Presentation::indices() const
{
    return canvas_;
}
} // namespace original_shuttle
