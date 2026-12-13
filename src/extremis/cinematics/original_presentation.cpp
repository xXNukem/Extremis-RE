#include "extremis/cinematics/original_presentation.h"

#include "extremis/ui/localization.h"
#include "extremis/ui/cinematic_text.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/resources/texture_bank.h"

#include <vortex/core/graphics/indexed_palette.h>
#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_tween.h>
#include <vortex/core/graphics/indexed_material.h>
#include "vortex/core/graphics/color.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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
        if (!a.hasCompleteFrames()) throw std::runtime_error("Invalid original presentation canvas");
    };
    validate(resources_.concept,24);validate(resources_.title,18);
    for(const auto& a:resources_.cards) validate(a,1);
    if(!resources_.creditFont.empty() && resources_.creditFont.size()!=86) throw std::runtime_error("Invalid credit font");
    const auto& s=resources_.conceptSprite;
    if (!s.fits(320, 200) || !s.anchorWithin(320, 200))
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
        localizeCard(card);
        break;
    }
    }
    colors();
}
void Presentation::localizeCard(unsigned card)
{
    const auto language = localization::current();
    if (language != localization::Language::Spanish || resources_.creditFont.empty()) return;
    const auto id = card ? "intro.who.0" + std::to_string(card) : "intro.presente";
    const auto text = localization::cinematicById(id, language);
    if (text.empty()) return;

    // Erase the original white lettering and reuse the first brightest
    // palette entry as ink. Index zero remains the background.
    std::array<std::uint8_t, 256> removeWhite{};
    std::uint8_t white = 1;
    unsigned brightest = 0;
    for (unsigned i = 1; i < palette_.size(); ++i) {
        const auto color = palette_[i];
        const auto red = color >> 24, green = (color >> 16) & 255, blue = (color >> 8) & 255;
        if (red <= 180 || green <= 180 || blue <= 180) removeWhite[i] = std::uint8_t(i);
        const auto brightness = red + green + blue;
        if (brightness > brightest) {
            brightest = brightness;
            white = std::uint8_t(i);
        }
    }
    const vortex::IndexedRect region = card ? vortex::IndexedRect{45, 77, 230, 15}
                                            : vortex::IndexedRect{45, 83, 230, 20};
    vortex::mapIndexed(canvas_.data(), 320, 200, 320, region, removeWhite.data());
    const auto map = [](unsigned char c) {
        return localization::casqueAlphanumeric(localization::asciiUpper(c));
    };
    const int width = localization::measureIndexed(resources_.creditFont, text, map);
    localization::drawIndexed(canvas_, resources_.creditFont, text, 1, 1, std::max(0, (320 - width) / 2),
                              card ? 79 : 88, 320, card ? 93 : 104, 11, map, false, white);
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
