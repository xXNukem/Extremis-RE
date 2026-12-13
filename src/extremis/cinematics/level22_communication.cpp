#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/frame_sequence.h>
#include "extremis/resources/executable_text.h"
#include <vortex/core/graphics/indexed_blit.h>
#include <string_view>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "extremis/cinematics/level22_communication.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/cinematic_text.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace communication {
namespace {
void image(std::vector<std::uint8_t>& canvas,const spr_format::Image& s,int x,int y,bool opaque=false) {
    vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                        canvas.data(),320,200,320,{x,y,s.width,s.height},opaque?-1:0);

}
void clearText(std::vector<std::uint8_t>& canvas) {
    vortex::fillIndexed(canvas.data(),320,200,320,{96,19,160,132},0);
}
int phaseWord(const game_lab::Level& level,unsigned sector) {
    if(level.zoneIndex!=21 || sector!=16 || level.connectionStates.size()<=44) return 0;
    const auto word=level.connectionStates[44];
    return (word>>8)?static_cast<std::int8_t>(word&255):0;
}
}
unsigned doorFade(const game_lab::Level& level,unsigned sector) {
    const int phase=phaseWord(level,sector);return phase>0 && phase<=60?unsigned(phase)*100/60:0;
}
bool trigger(game_lab::Level& level,unsigned sector) {
    if(phaseWord(level,sector)<=60) return false;
    level.connectionStates[44]=0;return true;
}
Resources loadResources(const std::filesystem::path& directory) {
    Resources r;
    r.prompt=anm_format::loadVga(directory/"CON_VUE.VGA");
    r.first=anm_format::loadVga(directory/"CON_ECR1.VGA");
    r.second=anm_format::loadVga(directory/"CON_ECR2.VGA");
    r.font=spr_format::load(directory/"CON_VUET.SPR");
    r.sprites=spr_format::load(directory/"CON_VISA.SPR");
    std::ifstream exe(directory.parent_path()/"EXTREMIS.EXE",std::ios::binary);
    const auto text=[&](unsigned offset,unsigned length) {
        return extremis::resources::readFixedText(exe,offset,length);
    };
    r.question={text(0x21e04,34),text(0x21e27,7),text(0x21e2b,3)};
    constexpr unsigned offsets[]{0x21e4d,0x21f3f,0x22216,0x22407,0x22698,0x22942,0x22c76};
    constexpr unsigned lengths[]{241,726,496,656,681,819,250};
    for(unsigned i=0;i<7;++i) r.pages[i]=text(offsets[i],lengths[i]);
    return r;
}
Presentation::Presentation(Resources resources):resources_(std::move(resources)) {
    for(const auto* a:{&resources_.prompt,&resources_.first,&resources_.second})
        if(a->frames.size()!=1 || a->frames[0].size()!=64000) throw std::runtime_error("Invalid communication canvas");
    if(resources_.font.size()!=76 || resources_.sprites.size()!=78) throw std::runtime_error("Invalid communication sprites");
    for(const auto* bank:{&resources_.font,&resources_.sprites}) for(const auto& s:*bank)
        if(s.width<=0 || s.height<=0 || s.width>320 || s.height>200 ||
           s.indices.size()!=std::size_t(s.width*s.height)) throw std::runtime_error("Invalid communication sprite bounds");
    for(const auto& s:resources_.pages) if(s.empty() || s.size()>1024) throw std::runtime_error("Invalid communication page");
    for(const auto& s:resources_.question) if(s.empty() || s.size()>128) throw std::runtime_error("Invalid communication question");
    screens_={resources_.first.frames[0],resources_.second.frames[0]};
    playback_.start({{Phase::PromptIn,51},
                     {Phase::Question,unsigned(resources_.question[0].size()),vortex::StageGate::interval,9},
                     {Phase::Choice,1,vortex::StageGate::confirm}},Phase::Done);
    render();
}
void Presentation::closePages() {
    playback_.start({{Phase::Closing,4,vortex::StageGate::interval,21},{Phase::ScreenOut,51}},Phase::Done);
}
void Presentation::beginPage(bool escape) {
    for(auto& screen:screens_) clearText(screen);
    if(escape) {characters_=0;closePages();return;}
    playback_.start({{Phase::Typing,unsigned(resources_.pages[page_].size()),vortex::StageGate::interval,5},
                     {Phase::Acknowledge,1,vortex::StageGate::confirm}},Phase::Done);
    animate();
}
void Presentation::animate() {
    constexpr unsigned portraits[]{73,75,76,75,73,75,76,76,75,76,75,73,74,73,74,76};
    for(auto& screen:screens_) {
        // DOS calls each helper once for each separate background.
        constexpr vortex::FrameSequence faces{16,vortex::Playback::loop},sweep{66,vortex::Playback::reflect};
        const auto face=portraits[faces.sample(portrait_/8).frame];
        const int scan=11+4*int(sweep.sample(portrait_++).frame);
        image(screen,resources_.sprites[face],46,53,true);
        vortex::fillIndexed(screen.data(),320,200,320,{11,181,291,11},0);
        image(screen,resources_.sprites[77],scan,181,true);
    }
}
void Presentation::advance(double seconds,Input input) {
    const auto before=phase();
    if(before==Phase::Done || !std::isfinite(seconds) || seconds<0) return;
    const auto [ticks,pulse]=clock_.advance(seconds);
    if(before==Phase::Choice || before==Phase::Typing || before==Phase::Acknowledge) {
        blink_+=unsigned(ticks);
        vortex::consumeSampleInterval(blink_,160);
    }
    if(before==Phase::Choice && input.choice) yes_=input.choice>0;
    const auto change=playback_.advance(unsigned(ticks),pulse,input.action);
    if((before==Phase::Acknowledge && pulse) || (before==Phase::Typing && change.advanced)) animate();
    if(change.entered) {
        clock_.resetPulse();
        if(before==Phase::Question) blink_=0;
        if(before==Phase::Closing) image(screens_[0],resources_.sprites[69],46,53);
    }
    if(change.complete) switch(before) {
    case Phase::Choice:
        if(yes_) playback_.start({{Phase::PromptOut,51},{Phase::ScreenIn,51},
            {Phase::Opening,4,vortex::StageGate::interval,21}},Phase::Done);
        else playback_.start({{Phase::PromptOut,51}},Phase::Done);
        break;
    case Phase::Opening:
        blink_=0;
        beginPage(input.escape);
        break;
    case Phase::Acknowledge:
        if(page_+1==resources_.pages.size()) {
            for(auto& s:screens_) clearText(s);
            closePages();
        } else {++page_;beginPage(input.escape);}
        break;
    default: break;
    }
    if(phase()==Phase::Question || phase()==Phase::Typing) characters_=playback_.frame()+1;
    render();
}
void Presentation::render() {
    const auto current=phase();
    const bool prompt=current<=Phase::PromptOut;
    const bool reading=current==Phase::Typing || current==Phase::Acknowledge;
    auto canvas=prompt?resources_.prompt.frames[0]:screens_[reading && blink_>=80?1:0];
    const vortex::TextCanvas<std::uint8_t> target{canvas.data(),320,200,320};
    if(prompt) {
        const auto language=localization::current();
        const auto localizedQuestion=localization::cinematicById("comm.question",language);
        const auto localizedYes=localization::cinematicById("comm.yes",language);
        const auto localizedNo=localization::cinematicById("comm.no",language);
        const auto promptLabel=[&](std::string_view localized,const std::string& original,int y,unsigned count) {
            if(localized.empty()) {
                const auto run=localization::nativeRun(resources_.font,original,localization::movieGlyph);
                vortex::TextLayout box{run.centered(320),y};
                box.prefix=count;
                target.draw(run,box);
                return;
            }
            const auto run=localization::movieRun(resources_.font,localized,localization::movieGlyph,false);
            localization::drawIndexed(canvas,resources_.font,localized,count,unsigned(original.size()),
                run.centered(320),y,320,y+11,11,localization::movieGlyph);
        };
        if(current!=Phase::PromptIn) promptLabel(localizedQuestion,resources_.question[0],20,current==Phase::Question?characters_:128);
        if(current==Phase::Choice || current==Phase::PromptOut) {
            if(!yes_ || blink_<80) promptLabel(localizedYes,resources_.question[1],30,128);
            if(yes_ || blink_<80) promptLabel(localizedNo,resources_.question[2],40,128);
        }
    } else if(current==Phase::Typing || current==Phase::Acknowledge) {
        clearText(canvas);
        const std::string key="comm.page.0"+std::to_string(page_+1);
        const auto localized=localization::cinematicById(key,localization::current());
        if(!localized.empty()) {
            localization::drawIndexed(canvas,resources_.sprites,localized,characters_,
                unsigned(resources_.pages[page_].size()),96,19,256,151,6,
                localization::movieGlyph);
        } else {
            const auto run=localization::nativeRun(resources_.sprites,resources_.pages[page_],
                                                   localization::movieGlyph,{1,4,4,true});
            vortex::TextLayout box{96,19,6};
            box.prefix=characters_;
            target.draw(run,box);
        }
    } else if(current==Phase::Opening || current==Phase::Closing) {
        const auto frame=current==Phase::Opening?70+playback_.frame():73-playback_.frame();
        canvas=screens_[0];image(canvas,resources_.sprites[frame-1],46,53);
    }
    const auto& palette=prompt?resources_.prompt.palette:resources_.first.palette;
    vortex::IndexedMaterial{canvas.data(),320,200,palette.data()}.writeChannels(
        pixels_.data(),320,vortex::ChannelTransfer::brightness(brightness()));
}
}

namespace communication {
Phase Presentation::phase() const
{
    return playback_.stage();
}

unsigned Presentation::page() const
{
    return page_;
}

unsigned Presentation::characters() const
{
    return characters_;
}

unsigned Presentation::brightness() const
{
    switch (phase()) {
    case Phase::PromptIn: case Phase::ScreenIn: return playback_.frame()*2;
    case Phase::PromptOut: case Phase::ScreenOut: return 100-playback_.frame()*2;
    case Phase::Done: return 0;
    default: return 100;
    }
}

bool Presentation::yes() const
{
    return yes_;
}

const std::vector<std::uint32_t>& Presentation::pixels() const
{
    return pixels_;
}
} // namespace communication
