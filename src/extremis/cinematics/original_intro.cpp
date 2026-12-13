#include "extremis/cinematics/original_intro.h"
#include "extremis/resources/executable_text.h"
#include "extremis/ui/cinematic_text.h"
#include "extremis/ui/localization.h"

#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_blit.h>
#include <vortex/core/graphics/indexed_material.h>
#include <vortex/core/math/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace original_intro {
namespace {
template<class E> constexpr unsigned index(E e) { return static_cast<unsigned>(e); }
constexpr const char* visualFiles[]{"PSEQ1.ANM","PSEQ2_1.VGA","PSEQ2_2.VGA","PSEQ3.ANM",
    "PSEQ4.ANM","PSEQ6_1.ANM","PSEQ7_1.VGA","PSEQ8.ANM","PSEQ10_1.VGA",
    "PSEQ11_1.VGA","PSEQ12_1.VGA","PSEQ14_1.VGA","PSEQ14_2.VGA"};
constexpr const char* spriteFiles[]{"PSEQ2_3.SPR","PSEQ6_2.SPR","PSEQ7_2.SPR","PSEQ10_2.SPR",
    "PSEQ10_3.SPR","PSEQ11_2.SPR","PSEQ12_2.SPR","PSEQ14_3.SPR","CON_VUET.SPR"};
constexpr unsigned spriteCounts[]{37,4,7,7,2,1,9,5,76};
constexpr const char* soundFiles[]{"","BARGE2.DSS","CABINE.DSS","RADAR.DSS","LABO.DSS",
    "ALARME1.DSS","ALARME4.DSS","TOUCHE.DSS","OXYGENE.DSS","EXPLO.DSS"};
static_assert(std::size(visualFiles) == index(Visual::Count));
static_assert(std::size(spriteFiles) == index(Bank::Count));
static_assert(std::size(spriteCounts) == index(Bank::Count));
static_assert(std::size(soundFiles) == index(Sound::Count));

struct Motion { int duration,x0,y0,x1,y1,sprite,panel,blink; };
// EXE file 0x20d9f: thirteen records, not inferred animation keyframes.
constexpr Motion motions[]{
    {40,297,112,189,83,1,-1,-1},{40,187,83,187,83,2,1,-1},
    {40,189,83,166,54,1,-1,-1},{40,164,54,164,54,2,2,-1},
    {40,166,54,166,87,1,-1,-1},{40,164,87,164,87,2,3,-1},
    {40,166,87,189,150,1,-1,-1},{40,187,150,187,150,2,4,-1},
    {40,189,150,189,150,1,-1,-1},{40,187,150,187,150,2,4,-1},
    {40,189,150,166,150,1,-1,-1},{40,164,150,164,150,2,5,1},
    {160,166,150,400,199,1,-1,1}};
Visual visual(Scene s) {
    switch(s) {
    case Scene::Ship:return Visual::Ship;
    case Scene::Cockpit:case Scene::CockpitAlarm:return Visual::Cockpit;
    case Scene::Radar:return Visual::Radar;
    case Scene::Labo:return Visual::Labo;
    case Scene::Message:return Visual::Message;
    case Scene::Stars:return Visual::Stars;
    case Scene::Alarm:return Visual::Alarm;
    case Scene::Panel:return Visual::Panel;
    case Scene::Depart:return Visual::Depart;
    case Scene::Transfer:return Visual::Transfer;
    default:return Visual::Explosion;
    }
}
// The DOS movie wait uses a strict greater-than test. Return the first
// tick that passes it (zero denotes a scene without an ANM).
std::uint16_t moviePeriod(Scene scene)
{
    switch (scene) {
    case Scene::Radar: return 8 + 1;
    case Scene::Labo: return 10 + 1;
    case Scene::Alarm: return 20 + 1;
    case Scene::Ship:
    case Scene::Message: return 15 + 1;
    default: return 0;
    }
}

std::uint16_t actionDuration(Scene scene)
{
    switch (scene) {
    case Scene::Stars: return 280;
    case Scene::Depart: return 320;
    case Scene::Explosion: return 480;
    case Scene::Cockpit:
    case Scene::CockpitAlarm: return 321;
    default: return 0;
    }
}
} // namespace

const char* soundFile(Sound sound)
{
    if (index(sound) >= std::size(soundFiles)) throw std::out_of_range("Invalid intro sound");
    return soundFiles[index(sound)];
}
Resources loadResources(const std::filesystem::path& directory) {
    Resources r;
    for(unsigned i=0;i<r.visuals.size();++i) {
        const auto p=directory/visualFiles[i];
        r.visuals[i]=p.extension()==".ANM"?anm_format::load(p):anm_format::loadVga(p);
    }
    for(unsigned i=0;i<r.sprites.size();++i) r.sprites[i]=spr_format::load(directory/spriteFiles[i]);
    // Bounded reads of the original localized prose; never embed it in the port.
    std::ifstream exe(directory.parent_path()/"EXTREMIS.EXE",std::ios::binary);
    r.text = extremis::resources::readIntroText(exe);
    return r;
}
Presentation::Presentation(Resources resources,bool skipAtEntry):resources_(std::move(resources)) {
    for(const auto& a:resources_.visuals) {
        if(a.frames.empty() || a.frames.size()>1000) throw std::runtime_error("Invalid intro animation count");
        if (!a.hasCompleteFrames()) throw std::runtime_error("Invalid intro canvas");
    }
    for(unsigned i=0;i<resources_.sprites.size();++i) {
        const auto& bank=resources_.sprites[i];
        if(bank.size()!=spriteCounts[i]) throw std::runtime_error("Unsupported intro sprite count");
        for(const auto& s:bank)
            if (!s.fits(320, 200) || !s.anchorWithin(320, 200))
                throw std::runtime_error("Invalid intro sprite bounds");
    }
    for(const auto& t:resources_.text)
        if(t.empty() || t.size()>1024 || t.size()%2 || t.find('\0')!=std::string::npos)
            throw std::runtime_error("Invalid intro text bounds");
    if(skipAtEntry) { scene_=Scene::Done;canvas_.assign(64000,0);pixels_.assign(64000,255); }
    else enter(Scene::Ship);
}
void Presentation::cue(unsigned voice,Sound sound,unsigned volume) { cues_.push_back({voice,sound,volume}); }
std::vector<Cue> Presentation::takeCues()
{
    return std::exchange(cues_, {});
}
void Presentation::finish() {
    cue(1); cue(0); scene_=Scene::Done; canvas_.assign(64000,0); pixels_.assign(64000,255);
}
void Presentation::schedule() {
    using Gate=vortex::StageGate;
    using Clip=decltype(playback_)::Clip;
    if (const auto period = moviePeriod(scene_)) {
        const auto count=unsigned(resources_.visuals[index(visual(scene_))].frames.size());
        const Clip film{Part::film,count,Gate::intervalOnPulse,period,true};
        if(scene_==Scene::Ship) playback_.start({{Part::reveal,26},film},Part::idle);
        else if(scene_==Scene::Message) {
            // ANM callbacks consume two original bytes each. The tail has at least one pose.
            const auto poses=unsigned(std::max(1,int(resources_.text[1].size()/2)-int(count)));
            playback_.start({film,{Part::message,poses,Gate::interval,15}},Part::message);
        } else playback_.start({film},Part::idle);
    } else if(scene_==Scene::Panel || scene_==Scene::Transfer) {
        std::vector<Clip> records;
        if(scene_==Scene::Panel) {
            records.reserve(std::size(motions));
            for(const auto& motion:motions)
                records.push_back({Part::motion,1,Gate::interval,std::uint16_t(motion.duration)});
        } else records.assign(9,{Part::motion,1,Gate::interval,20});
        playback_.start(std::move(records),Part::idle);
    } else if(scene_==Scene::Fade) playback_.start({{Part::fade,26}},Part::idle);
    else if (const auto duration = actionDuration(scene_)) {
        playback_.start({{Part::action,1,Gate::interval,duration}},Part::idle);
    } else playback_.reset();
}
void Presentation::enter(Scene s) {
    if (s==Scene::Explosion) explosion_.reset();
    scene_=s;phase_=0;brightness_=100;
    schedule();
    if(s==Scene::Done) { finish(); return; }
    if(s==Scene::Fade || s==Scene::AudioWait) return;
    if(s!=Scene::Radar) { cue(1); cue(0); }
    else cue(0);
    switch(s) {
    case Scene::Ship:brightness_=0; cue(0,Sound::Barge,32);break;
    case Scene::Cockpit:cue(0,Sound::Cabin,48);break;
    case Scene::Radar:textPosition_=0;moviePass_=1;cue(0,Sound::Cabin,48);cue(1,Sound::Radar,48);break;
    case Scene::Labo:cue(0,Sound::Labo,48);break;
    case Scene::CockpitAlarm:cue(0,Sound::Alarm1,48);break;
    case Scene::Message:textPosition_=0;cue(0,Sound::Alarm4,48);break;
    case Scene::Stars: {
        cue(0,Sound::Alarm1,16);
        // Adapted deterministic RNG. DOS RNG/state has not been recovered.
        std::uint32_t state=0x1993;
        const auto random=[&state]() { return vortex::math::xorShift32(state); };
        stars_.reset(400,[&](unsigned i) {
            const unsigned count=400-i;
            const int x=int(random()&2047)*(count&1?-1:1),z=1000+int(random()&2047);
            const int y=int(random()&1023)*(count&2?-1:1);
            return vortex::effects::Star{x,y,z};
        });
        break;
    }
    case Scene::Alarm:case Scene::Panel:cue(0,Sound::Alarm4,48);break;
    case Scene::Depart:case Scene::Transfer:case Scene::Explosion:
        cue(0,Sound::Alarm1,16);cue(1,Sound::Oxygen,48);break;
    default:break;
    }
    palette_=resources_.visuals[index(visual(s))].palette; palette_[0]=255;
    if (moviePeriod(s)) movieFrame();
    else compose();
}
void Presentation::sprite(Bank bank,int number,int x,int y,int w,int h,bool anchors) {
    const auto& b=resources_.sprites[index(bank)];
    // Original overflow/out-of-range requests must never address host memory.
    if(number<1 || unsigned(number)>b.size()) return;
    const auto& s=b[number-1];
    const bool scaled=w!=0 || h!=0;
    if(!scaled) { w=s.width;h=s.height;if(anchors){x-=s.anchorX;y-=s.anchorY;} }
    if(w<=0 || h<=0 || w>65535 || h>65535) return;
    vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                        canvas_.data(),320,200,320,{x,y,w,h},0);

}
void Presentation::drawText(unsigned which) {
    const auto& text=resources_.text[which];
    const auto localized=localization::cinematicById(which?"intro.pseq6.body":"intro.pseq3.body",localization::current());
    const auto& font=resources_.sprites[index(Bank::Font)];
    if(!localized.empty()) {
        localization::drawIndexed(canvas_,font,localized,textPosition_,unsigned(text.size()),
            10,10,310,195,11,localization::movieGlyph,true);
    } else {
        const auto run=localization::nativeRun(font,text,localization::movieGlyph,{0,4,0,true,true});
        vortex::TextLayout box{10,10,11};
        box.prefix=textPosition_;
        vortex::TextCanvas<std::uint8_t>{canvas_.data(),320,200,320}.draw(run,box);
    }
    textPosition_=std::min(textPosition_ + 2, unsigned(text.size()));
}
void Presentation::movieFrame() {
    canvas_=resources_.visuals[index(visual(scene_))].frames.at(frame());
    if(scene_==Scene::Radar || scene_==Scene::Message) drawText(scene_==Scene::Radar?0:1);
    colors();
}
void Presentation::colors() {
    const vortex::IndexedMaterial image{canvas_.data(),320,200,palette_.data()};
    if (brightness_==100) { image.write(pixels_.data(),320);return; }
    image.writeChannels(pixels_.data(),320,vortex::ChannelTransfer::brightness(brightness_,vortex::ChannelEncoding::nearestSixBits));
}
void Presentation::compose() {
    auto background=visual(scene_);
    const int t=playback_.time(),p=phase_;
    if(scene_==Scene::CockpitAlarm && t%40>=20) background=Visual::CockpitFlash;
    if(scene_==Scene::Explosion && (t>=400 || (t>=320 && (t/10)&1))) background=Visual::ExplosionFlash;
    canvas_=resources_.visuals[index(background)].frames[0];
    switch(scene_) {
    case Scene::Cockpit:case Scene::CockpitAlarm: {
        // Preserve the EXE's signed, out-of-bank request after a PIT wrap.
        // Its phase subtracts 232 only once, even after a long stall.
        const int q=p>>3;
        sprite(Bank::Cockpit,17+(q<15?q:29-q),129,70);
        constexpr int ys[]{73,80,87,94,101}, masks[]{512,256,128,64,32};
        for(unsigned i=0;i<5;++i) sprite(Bank::Cockpit,t&masks[i]?33:32,192,ys[i]);
        sprite(Bank::Cockpit,1+t/20,136,74);
        constexpr vortex::FrameSequence lights{4,vortex::Playback::alternate};
        sprite(Bank::Cockpit,34+lights.sample(t/40).frame,91,68);
        break;
    }
    case Scene::Message:
        canvas_.assign(64000,0);sprite(Bank::Message,1+int(playback_.frame()%4),169,113);drawText(1);break;
    case Scene::Stars:
        sprite(Bank::Stars,t<160?1:2+(t-160)/20,142,67);
        stars_.advance({{0,0,320,200},160,71,256},[](int z){return std::clamp((z-1000)/136,1,15);},
            [](int z,bool){return z+10>=3047 ? z+10-2047 : z+10;});
        stars_.draw(canvas_.data(),320,200,320,0);
        break;
    case Scene::Panel: {
        const auto& m=motions[record()];
        if(m.panel!=-1) sprite(Bank::Panel,m.panel,151,45);
        sprite(Bank::Panel,m.blink!=-1 && (t&32)?6:7,56,95);
        const vortex::FrameTween position{t,m.duration};
        sprite(Bank::Hand,m.sprite,position.between(m.x0,m.x1),position.between(m.y0,m.y1),0,0,true);
        // Called once upon entry to each record (not on every zero-tick pulse).
        break;
    }
    case Scene::Depart: {
        const auto r=vortex::FrameTween{t,320}.rectangle({72,30,82,103},{130,65,29,37});
        sprite(Bank::Depart,1,r.x,r.y,r.width,r.height);break;
    }
    case Scene::Transfer:
        // 0x207fa selects stale compressed VGA bytes, not PSEQ12_2.SPR.
        // Safety limitation: retain background/timing/audio, omit invalid draw.
        break;
    case Scene::Explosion: {
        explosion_.sample(t,[&](const Cue& event){cues_.push_back(event);});
        const int q=p/40;
        const auto r=vortex::FrameTween{t,480}.rectangle({118,65,18,18},{183,12,93,91});
        sprite(Bank::Explosion,1+(q<=4?q:(~q)&3),r.x,r.y,r.width,r.height);
        break;
    }
    default:break;
    }
    colors();
}
bool Presentation::unpaced() const {
    return scene_ == Scene::Panel || scene_ == Scene::Transfer || actionDuration(scene_) != 0;
}
void Presentation::advance(double seconds,bool escape,bool voice0Active) {
    if(scene_==Scene::Done || !std::isfinite(seconds) || seconds<0) return;
    pendingEscape_|=escape;
    // Whole PIT ticks, retaining the phase of the interrupt clock across resets.
    const auto [ticks,retrace]=clock_.advance(seconds);
    if(scene_==Scene::AudioWait) { if(!voice0Active) finish();return; }
    const auto part=playback_.stage();
    if(pendingEscape_ && (part==Part::film || part==Part::action)) {finish();return;}
    const auto oldRecord=record();
    const auto change=playback_.advance(std::uint16_t(ticks),retrace);
    // Poll Escape only at the end of a record or message interval.
    const bool intervalEnded = change.advanced && (part == Part::motion || part == Part::message);
    if (intervalEnded && pendingEscape_) {
        interruptedMotion_ = oldRecord;
        finish();
        return;
    }
    if(change.complete) {
        if(scene_==Scene::Radar && textPosition_<resources_.text[0].size()) {
            playback_.restart();
            ++moviePass_;
            cue(1, Sound::Radar, 48);
            movieFrame();
            return;
        }
        enter(static_cast<Scene>(index(scene_)+1));return;
    }
    if(part==Part::reveal || part==Part::fade) {
        if(change.advanced && !change.entered) {
            brightness_=part==Part::fade?100-4*playback_.frame():4*playback_.frame();
            colors();
        }
        return;
    }
    if(part==Part::film || part==Part::message) {
        if(!change.advanced) return;
        if(playback_.stage()==Part::film) movieFrame(); else compose();
        return;
    }
    if(part==Part::motion) {
        if(change.entered && scene_==Scene::Panel && motions[record()].panel!=-1) cue(1,Sound::Touch,48);
    } else {
        // At most one subtraction per iteration. The cockpit includes phase 232.
        phase_=std::uint16_t(phase_+ticks);
        if(scene_==Scene::Cockpit || scene_==Scene::CockpitAlarm) {
            if(phase_>232) phase_-=232;
        } else if(scene_==Scene::Explosion && phase_>=320) phase_-=320;
    }
    compose();
}
Scene Presentation::scene() const
{
    return scene_;
}

unsigned Presentation::frame() const
{
    if(playback_.stage()==Part::message) return unsigned(resources_.visuals[index(Visual::Message)].frames.size());
    return playback_.stage()==Part::film?playback_.frame():0;
}

unsigned Presentation::record() const
{
    if(scene_==Scene::Done) return interruptedMotion_;
    return playback_.stage()==Part::motion?unsigned(playback_.index()):0;
}

unsigned Presentation::textPosition() const
{
    return textPosition_;
}

unsigned Presentation::moviePass() const
{
    return moviePass_;
}

const std::vector<std::uint8_t>& Presentation::indices() const
{
    return canvas_;
}

const std::vector<std::uint32_t>& Presentation::pixels() const
{
    return pixels_;
}
} // namespace original_intro
