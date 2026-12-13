#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/frame_sequence.h>
#include "extremis/resources/executable_text.h"
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/indexed_blit.h>
#include <string_view>
#include <cstddef>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include "extremis/world/pit_clock.h"
#include "extremis/cinematics/player_death.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/cinematic_text.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace player {
namespace {
int glyph(unsigned char c)
{
    if(c>='0' && c<='9') return c-'0';
    if(c>='A' && c<='Z') return c-'A'+10;
    if(c>='a' && c<='z') return c-'a'+36;
    const std::string punctuation=":-?!',.";
    const auto p=punctuation.find(c);
    return p==std::string::npos ? -1 : int(p)+62;
}
void blit(std::vector<std::uint8_t>& pixels,const spr_format::Image& image,int x,int y,int top,int bottom)
{
    x-=image.anchorX; y-=image.anchorY;
    vortex::blitIndexed(image.indices.data(),image.width,image.height,image.width,{0,0,image.width,image.height},
                        pixels.data()+320*top,320,bottom-top,320,{x,y-top,image.width,image.height},0);

}

}
DeathResources loadDeathResources(const std::filesystem::path& directory)
{
    DeathResources r;
    r.health=anm_format::loadVga(directory/"MORT0.VGA");
    r.body=spr_format::load(directory/"MORT0.SPR");
    r.oxygen=anm_format::load(directory/"MORT1.ANM");
    r.gameOver=anm_format::loadVga(directory/"GAMEOVER.VGA");
    r.font=spr_format::load(directory/"TYPOOVER.SPR");
    // Keep original localized prose external. Bounded read from the audited EXE.
    std::ifstream exe(directory.parent_path()/"EXTREMIS.EXE",std::ios::binary);
    exe.seekg(0x21b96);
    if(exe.get()!=8) throw std::runtime_error("Unsupported original game-over text table");
    for(unsigned i=0;i<8;++i) {
        r.lines.push_back(extremis::resources::readTerminatedText(exe,100));
    }
    return r;
}
DeathPresentation::DeathPresentation(DeathResources resources):resources_(std::move(resources))
{
    for(const auto* movie:{&resources_.health,&resources_.oxygen,&resources_.gameOver})
        if(movie->frames.empty() || std::any_of(movie->frames.begin(),movie->frames.end(),
            [](const auto& f){return f.size()!=64000;})) throw std::runtime_error("Invalid death framebuffer");
    if(resources_.body.size()!=6 || resources_.font.size()<69 || resources_.lines.size()!=8)
        throw std::runtime_error("Invalid death sprite/text resources");
    for (const auto& line:resources_.lines) textLength_+=unsigned(line.size());
    for(const auto* bank:{&resources_.body,&resources_.font}) for(const auto& s:*bank)
        if(s.width<=0 || s.height<=0 || s.width>320 || s.height>200 ||
           s.indices.size()!=std::size_t(s.width)*s.height) throw std::runtime_error("Invalid death sprite");
}
void DeathPresentation::loadExplosion(const std::filesystem::path& directory)
{
    if(!resources_.explosion.frames.empty()) return;
    auto movie=anm_format::load(directory/"VAIS_EXP.ANM");
    if(movie.frames.size()!=60 || std::any_of(movie.frames.begin(),movie.frames.end(),
        [](const auto& f){return f.size()!=64000;})) throw std::runtime_error("Invalid ship explosion movie");
    resources_.explosion=std::move(movie);
}
void DeathPresentation::reset()
{
    playback_.reset();
    cause_=DeathCause::None;
    soundStart_=soundStop_=false;
    pixels_.clear(); background_.clear();
}
void DeathPresentation::begin(DeathCause cause,const std::vector<std::uint32_t>& background)
{
    if(active() || cause==DeathCause::None) return;
    if(background.size()!=64000) throw std::runtime_error("Death needs the original 320x200 canvas");
    if(cause==DeathCause::SelfDestruction && (resources_.explosion.frames.empty() ||
       std::any_of(resources_.explosion.frames.begin(),resources_.explosion.frames.end(),
           [](const auto& f){return f.size()!=64000;}))) throw std::runtime_error("Missing ship explosion movie");
    reset();
    using Gate=vortex::StageGate;
    std::vector<vortex::StageSequence<Stage>::Clip> clips{{Stage::Tint,26}};
    const bool ship=cause==DeathCause::SelfDestruction;
    if (cause==DeathCause::Health) {
        clips.push_back({Stage::Body,175}); // Unpaced draws y=26 through -148.
    } else {
        const auto& movie=ship?resources_.explosion:resources_.oxygen;
        clips.push_back({Stage::MovieReveal,26});
        // The first wait includes the time spent revealing the movie.
        clips.push_back({Stage::Movie,unsigned(movie.frames.size()),Gate::interval,ship?12.:26.,true});
        clips.push_back({Stage::Hold,1,Gate::interval,161});
    }
    clips.insert(clips.end(),{
        {Stage::Fade,cause==DeathCause::Health?21u:51u},
        {Stage::GameOverReveal,26},
        {Stage::Text,std::max(1u,textLength_),Gate::interval,9},
        {Stage::Wait,1,Gate::releaseFirst,1601},
        {Stage::GameOverFade,101}
    });
    background_=background;
    cause_=cause;
    playback_.start(std::move(clips),Stage::Finished);
    compose();
}
bool DeathPresentation::takeSoundStart() { const bool b=soundStart_; soundStart_=false; return b; }
bool DeathPresentation::takeSoundStop() { const bool b=soundStop_; soundStop_=false; return b; }
void DeathPresentation::advance(double seconds,bool keyPressed,bool keyHeld)
{
    if(!active() || stage()==Stage::Finished || !std::isfinite(seconds) || seconds<0) return;
    const auto change=playback_.advance(seconds*extremis::pit::rate,true,keyPressed,keyHeld);
    if (change.entered) {
        if (stage()==Stage::Body || stage()==Stage::MovieReveal) soundStart_=true;
        if (stage()==(cause_==DeathCause::SelfDestruction?Stage::Fade:Stage::GameOverReveal))
            soundStop_=true;
    }
    compose();
}
unsigned DeathPresentation::tintPercent() const
{
    const unsigned step=stage()==Stage::Movie || stage()==Stage::Text ? 0 : playback_.frame();
    return cause_==DeathCause::Oxygen ? 75+step : step*4;
}
void DeathPresentation::compose()
{
    const auto phase=stage();
    const auto step=playback_.frame();
    if(phase==Stage::Tint) {
        pixels_=background_;
        const unsigned amount=tintPercent();
        const unsigned side=cause_==DeathCause::Health ? 0 : 63;
        const auto tables=vortex::makeChannelTables(vortex::ChannelTransfer::tint(amount,{63,side,side}));
        vortex::applyChannelTables(background_.data(),pixels_.data(),pixels_.size(),tables,true);
        return;
    }
    const bool end=phase>=Stage::GameOverReveal;
    const auto& resource=end?resources_.gameOver:cause_==DeathCause::Health?resources_.health:
        cause_==DeathCause::SelfDestruction?resources_.explosion:resources_.oxygen;
    const auto frame=phase==Stage::Movie ? step :
        !end && cause_!=DeathCause::Health && phase>Stage::Movie ? resource.frames.size()-1 : 0;
    auto indices=resource.frames[frame];
    if(phase==Stage::Body) {
        constexpr int x[]{55,75,95,95,90,55};
        // Native transfer rectangle is x55..264, y26..173. Pixels outside it
        // remain the background even though the sprite clip extends to row199.
        auto work=indices;
        blit(work,resources_.body[step%6],x[step%6],26-int(step),26,200);
        vortex::blitIndexed(work.data(),320,200,320,{55,26,210,148},
                            indices.data(),320,200,320,{55,26,210,148});
    }
    if(end && phase!=Stage::GameOverReveal) {
        const auto language=localization::current();
        const bool localized=language!=localization::Language::English;
        std::array<std::string_view,8> lines;
        for (unsigned i=0;i<lines.size();++i) {
            const auto& line=resources_.lines[i];
            if (localized) {
                const auto id="ending.game_over.line.0"+std::to_string(i+1);
                lines[i]=localization::cinematicById(id,language);
            }
            if (lines[i].empty()) lines[i]=line;
        }
        const vortex::TextReveal reveal{phase==Stage::Text?step+1:textLength_,textLength_};
        reveal.lines(lines,60,10,[&](std::string_view line) {
            return localized ? localization::letters(line).count() : line.size();
        },[&](std::string_view line,int y,std::size_t visible,std::size_t count) {
            if (localized) {
                const auto run=localization::movieRun(resources_.font,line,glyph,false);
                localization::drawIndexed(indices,resources_.font,line,unsigned(visible),
                    std::max(1u,unsigned(count)),run.centered(320),y,320,y+10,10,glyph);
            } else {
                const auto run=localization::nativeRun(resources_.font,line,glyph,{1,4,0,false,false,true});
                vortex::TextLayout box{run.centered(320),y};
                box.prefix=visible;
                vortex::TextCanvas<std::uint8_t>{indices.data(),320,200,320}.draw(run,box);
            }
        });
    }
    pixels_.resize(64000);
    const auto fade=[](unsigned level) {
        return vortex::ChannelTransfer::brightness(level,vortex::ChannelEncoding::nearestSixBits);
    };
    const auto transfer=[&] {
        if(phase==Stage::Body && step<=25) return vortex::ChannelTransfer::tint(100-step*4,{63,0,0});
        if(phase==Stage::MovieReveal) return vortex::ChannelTransfer::tint(100-step*4,{63,63,63});
        if(phase==Stage::Fade) return fade(100-step*(cause_==DeathCause::Health?5:2));
        if(phase==Stage::GameOverReveal) return fade(step*4);
        if(phase==Stage::GameOverFade) return fade(100-step);
        return vortex::ChannelTransfer::brightness(phase==Stage::Finished ? 0u : 100u);
    };
    vortex::IndexedMaterial{indices.data(),320,200,resource.palette.data()}.writeChannels(
        pixels_.data(),320,transfer());
}
}

namespace player {
DeathCause DeathPresentation::cause() const
{
    return cause_;
}

DeathPresentation::Stage DeathPresentation::stage() const
{
    return playback_.stage();
}

bool DeathPresentation::active() const
{
    return stage()!=Stage::Inactive;
}

const std::vector<std::uint32_t>& DeathPresentation::pixels() const
{
    return pixels_;
}
} // namespace player
