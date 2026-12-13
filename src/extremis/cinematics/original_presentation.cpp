#include <vortex/core/graphics/indexed_palette.h>
#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_material.h>
#include <cstddef>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "extremis/cinematics/original_presentation.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/cinematic_text.h"
#include "vortex/core/graphics/color.h"
#include "extremis/resources/texture_bank.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace original_presentation {
Resources loadResources(const std::filesystem::path& directory) {
    Resources r;
    const auto palette=wall_textures::loadPalette(directory/"CONCEPT.PAL");
    r.conceptPalette=vortex::palette::pack(palette);
    auto sprites=spr_format::load(directory/"CONCEPT.SPR");
    if(sprites.empty()) throw std::runtime_error("Missing CONCEPT sprite 1");
    r.conceptSprite=std::move(sprites.front());
    r.concept=anm_format::load(directory/"CONCEPT.ANM");
    r.title=anm_format::load(directory/"TITRE.ANM");
    constexpr const char* names[]{"PRESENTE.VGA","WHO1.VGA","WHO2.VGA","WHO3.VGA","WHO4.VGA"};
    for(unsigned i=0;i<5;++i) r.cards[i]=anm_format::loadVga(directory/names[i]);
    r.creditFont=spr_format::load(directory/"CASQUE.SPR");
    return r;
}
Presentation::Presentation(Resources resources):resources_(std::move(resources)) {
    const auto validate=[](const anm_format::Animation& a,unsigned count) {
        if(a.frames.size()!=count) throw std::runtime_error("Unsupported original presentation frame count");
        for(const auto& f:a.frames)
            if(f.size()!=64000) throw std::runtime_error("Invalid original presentation canvas");
    };
    validate(resources_.concept,24);validate(resources_.title,18);
    for(const auto& a:resources_.cards) validate(a,1);
    if(!resources_.creditFont.empty() && resources_.creditFont.size()!=86) throw std::runtime_error("Invalid credit font");
    const auto& s=resources_.conceptSprite;
    if(s.width<=0 || s.height<=0 || s.width>320 || s.height>200 ||
       s.anchorX<0 || s.anchorX>320 || s.anchorY<0 || s.anchorY>200 ||
       s.indices.size()!=std::size_t(s.width)*s.height)
        throw std::runtime_error("Invalid CONCEPT sprite");
    enter(Screen::LogoIn);
}
const anm_format::Animation& Presentation::movie() const {
    return screen_==Screen::Title?resources_.title:resources_.concept;
}
void Presentation::enter(Screen screen) {
    using Gate=vortex::StageGate;
    screen_=screen;
    switch(screen) {
    case Screen::LogoIn:case Screen::LogoOut:
        playback_.start({{Phase::Scale,1,Gate::intervalOnPulse,160}},Phase::Scale);
        palette_=resources_.conceptPalette;
        logo(screen==Screen::LogoIn?0:160,true);return;
    case Screen::LogoMovie:case Screen::Title:
        if (screen==Screen::Title)
            playback_.start({{Phase::FadeIn,26},
                {Phase::Movie,unsigned(movie().frames.size()),Gate::intervalOnPulse,9,true}},Phase::Movie);
        else playback_.start({{Phase::Movie,unsigned(movie().frames.size()),Gate::intervalOnPulse,7}},Phase::Movie);
        brightness_=screen==Screen::Title?0:100;
        palette_=movie().palette;canvas_=movie().frames[0];break;
    case Screen::LogoHold:
        playback_.start({{Phase::Hold,70}},Phase::Hold);
        logo(160,false);return; // Retain movie palette.
    case Screen::Done:
        canvas_.assign(64000,0);pixels_.assign(64000,255);return;
    default: {
        playback_.start({{Phase::FadeIn,26},{Phase::Hold,1,Gate::confirm,801},{Phase::FadeOut,26}},Phase::FadeOut);
        brightness_=0;
        const unsigned card=screen==Screen::Presente?0:1+unsigned(screen)-unsigned(Screen::Who1);
        palette_=resources_.cards[card].palette;canvas_=resources_.cards[card].frames[0];
        if(localization::current()==localization::Language::Spanish && !resources_.creditFont.empty()) {
            const std::string id=card?"intro.who.0"+std::to_string(card):"intro.presente";
            const auto translated=localization::cinematicById(id,localization::current());
            if(!translated.empty()) {
                const int first=card?77:83,last=card?92:103;
                const auto map=[](unsigned char c)->int {
                    if(c>='a'&&c<='z') c=static_cast<unsigned char>(c-'a'+'A');
                    if(c>='A'&&c<='Z') return 42+c-'A';
                    if(c>='0'&&c<='9') return 68+c-'0';
                    return -1;
                };
                std::array<std::uint8_t,256> removeWhite{};
                std::uint8_t white=1;unsigned brightness=0;
                for(unsigned i=1;i<256;++i) {
                    const auto c=palette_[i],red=c>>24,green=(c>>16)&255,blue=(c>>8)&255;
                    if(red<=180 || green<=180 || blue<=180) removeWhite[i]=std::uint8_t(i);
                    const unsigned value=red+green+blue;
                    if(value>brightness) {brightness=value;white=std::uint8_t(i);}
                }
                vortex::mapIndexed(canvas_.data(),320,200,320,{45,first,230,last-first},removeWhite.data());
                const int w=localization::measureIndexed(resources_.creditFont,translated,map);
                localization::drawIndexed(canvas_,resources_.creditFont,translated,1,1,
                    std::max(0,(320-w)/2),card?79:88,320,card?93:104,11,map,false,white);
            }
        }
        break;
    }
    }
    colors();
}
void Presentation::logo(int t,bool scaled) {
    const auto& s=resources_.conceptSprite;
    const vortex::FrameTween pose{t,160};
    const auto area=scaled?pose.rectangle({-106,-64,532,328},{89,54,133,82}):
        vortex::IndexedRect{89-s.anchorX,54-s.anchorY,s.width,s.height};
    canvas_.assign(64000,0);
    vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                        canvas_.data(),320,200,320,area,0);
    brightness_=scaled?std::clamp(pose.between(0,100),0,100):100;
    colors();
}
void Presentation::colors() {
    vortex::IndexedMaterial{canvas_.data(),320,200,palette_.data()}.writeChannels(
        pixels_.data(),320,vortex::ChannelTransfer::brightness(brightness_,vortex::ChannelEncoding::nearestSixBits));
}
void Presentation::advance(double seconds,bool key) {
    if(screen_==Screen::Done || !std::isfinite(seconds) || seconds<0) return;
    pendingKey_|=key;
    const auto [ticks,retrace]=clock_.advance(seconds);
    const auto change=playback_.advance(std::uint16_t(ticks),retrace,pendingKey_);
    if (change.confirmed) pendingKey_=false; // Only card holds consume a key.
    if (phase()==Phase::Scale && retrace) {
        const int t=change.complete?160:playback_.time();
        logo(screen_==Screen::LogoIn?t:160-t,true);
    }
    if (change.complete) {
        switch(screen_) {
        case Screen::LogoIn: enter(Screen::LogoMovie);break;
        case Screen::LogoMovie: enter(Screen::LogoHold);break;
        case Screen::LogoHold:
            if(pass_==1) {++pass_;enter(Screen::LogoMovie);}
            else enter(Screen::LogoOut);
            break;
        case Screen::LogoOut: enter(Screen::Presente);break;
        case Screen::Presente: pass_=1;enter(Screen::Title);break;
        case Screen::Title:
            if(pass_==1) {++pass_;enter(Screen::Title);}
            else enter(Screen::Who1);
            break;
        default: enter(static_cast<Screen>(unsigned(screen_)+1));break;
        }
    } else if (change.advanced && phase()!=Phase::Scale && phase()!=Phase::Hold) {
        if (phase()==Phase::Movie) canvas_=movie().frames[frame()];
        else brightness_=phase()==Phase::FadeIn?playback_.frame()*4:100-playback_.frame()*4;
        colors();
    }
}
}

namespace original_presentation {
Screen Presentation::screen() const
{
    return screen_;
}

Phase Presentation::phase() const
{
    return playback_.stage();
}

unsigned Presentation::frame() const
{
    return phase()==Phase::Movie?playback_.frame():0;
}

unsigned Presentation::pass() const
{
    return pass_;
}

unsigned Presentation::brightness() const
{
    return brightness_;
}

const std::vector<std::uint8_t>& Presentation::indices() const
{
    return canvas_;
}

const std::vector<std::uint32_t>& Presentation::pixels() const
{
    return pixels_;
}
} // namespace original_presentation
