#include "extremis/cinematics/player_death.h"
#include "extremis/resources/executable_text.h"
#include "extremis/ui/cinematic_text.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/world/pit_clock.h"

#include <vortex/core/frame_sequence.h>
#include <vortex/core/graphics/channel_fade.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/indexed_blit.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace player {
namespace {
using Stage = DeathPresentation::Stage;

const anm_format::Animation& movieFor(const DeathResources& resources, DeathCause cause, Stage stage)
{
    if (stage >= Stage::GameOverReveal) return resources.gameOver;
    if (cause == DeathCause::Health) return resources.health;
    if (cause == DeathCause::SelfDestruction) return resources.explosion;
    return resources.oxygen;
}

void drawBody(std::vector<std::uint8_t>& indices, const std::vector<spr_format::Image>& body, unsigned step)
{
    constexpr std::array<int, 6> positions{55, 75, 95, 95, 90, 55};
    const auto pose = step % positions.size();
    const auto& image = body[pose];
    // Only x55..264, y26..173 of the work page reach the visible page.
    // The 1:1 keyed blit can clip directly to that region using the full pitch.
    constexpr vortex::IndexedRect region{55, 26, 210, 148};
    const int x = positions[pose] - region.x - image.anchorX;
    const int y = -int(step) - image.anchorY;
    auto* out = indices.data() + region.y * 320 + region.x;
    vortex::blitIndexed(image.indices.data(), image.width, image.height, image.width,
                        {0, 0, image.width, image.height}, out, region.width, region.height, 320,
                        {x, y, image.width, image.height}, 0);
}

void drawGameOver(std::vector<std::uint8_t>& indices, const DeathResources& resources,
                  unsigned progress, unsigned length)
{
    const auto language=localization::current();
    const bool localized=language!=localization::Language::English;
    std::array<std::string_view, 8> lines{};
    for (unsigned i=0;i<lines.size();++i) {
        const auto& line=resources.lines[i];
        if (localized) {
            const auto id="ending.game_over.line.0"+std::to_string(i+1);
            lines[i]=localization::cinematicById(id,language);
        }
        if (lines[i].empty()) lines[i]=line;
    }
    const vortex::TextReveal reveal{progress, length};
    reveal.lines(lines,60,10,[&](std::string_view line) {
        return localized ? localization::letters(line).count() : line.size();
    },[&](std::string_view line,int y,std::size_t visible,std::size_t count) {
        if (localized) {
            const auto run=localization::movieRun(resources.font,line,localization::basicGlyph,false);
            localization::drawIndexed(indices,resources.font,line,unsigned(visible),
                std::max(1u,unsigned(count)),run.centered(320),y,320,y+10,10,localization::basicGlyph);
        } else {
            const auto run = localization::nativeRun(resources.font, line, localization::basicGlyph,
                                                      {1, 4, 0, false, false, true});
            vortex::TextLayout box{run.centered(320),y};
            box.prefix=visible;
            vortex::TextCanvas<std::uint8_t>{indices.data(),320,200,320}.draw(run,box);
        }
    });
}

vortex::ChannelTransfer deathTransfer(DeathCause cause, Stage phase, unsigned step)
{
    const auto fade = [](unsigned level) {
        return vortex::ChannelTransfer::brightness(level, vortex::ChannelEncoding::nearestSixBits);
    };
    if (phase == Stage::Body && step <= 25) return vortex::ChannelTransfer::tint(100 - step * 4, {63, 0, 0});
    if (phase == Stage::MovieReveal) return vortex::ChannelTransfer::tint(100 - step * 4, {63, 63, 63});
    if (phase == Stage::Fade) return fade(100 - step * (cause == DeathCause::Health ? 5 : 2));
    if (phase == Stage::GameOverReveal) return fade(step * 4);
    if (phase == Stage::GameOverFade) return fade(100 - step);
    return vortex::ChannelTransfer::brightness(phase == Stage::Finished ? 0u : 100u);
}
} // namespace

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
        if (!movie->hasCompleteFrames()) throw std::runtime_error("Invalid death framebuffer");
    if(resources_.body.size()!=6 || resources_.font.size()<69 || resources_.lines.size()!=8)
        throw std::runtime_error("Invalid death sprite/text resources");
    for (const auto& line:resources_.lines) textLength_+=unsigned(line.size());
    for (const auto* bank : {&resources_.body, &resources_.font}) {
        for (const auto& image : *bank) {
            if (!image.fits(320, 200)) throw std::runtime_error("Invalid death sprite");
        }
    }
}
void DeathPresentation::loadExplosion(const std::filesystem::path& directory)
{
    if(!resources_.explosion.frames.empty()) return;
    auto movie=anm_format::load(directory/"VAIS_EXP.ANM");
    if (movie.frames.size() != 60 || !movie.hasCompleteFrames())
        throw std::runtime_error("Invalid ship explosion movie");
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
    if (cause == DeathCause::SelfDestruction && !resources_.explosion.hasCompleteFrames())
        throw std::runtime_error("Missing ship explosion movie");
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
bool DeathPresentation::takeSoundStart() { return std::exchange(soundStart_, false); }
bool DeathPresentation::takeSoundStop() { return std::exchange(soundStop_, false); }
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
        pixels_.resize(background_.size());
        const unsigned amount=tintPercent();
        const unsigned side=cause_==DeathCause::Health ? 0 : 63;
        const auto tables=vortex::makeChannelTables(vortex::ChannelTransfer::tint(amount,{63,side,side}));
        vortex::applyChannelTables(background_.data(),pixels_.data(),pixels_.size(),tables,true);
        return;
    }
    const auto& resource = movieFor(resources_, cause_, phase);
    const bool holdLast = phase > Stage::Movie && phase < Stage::GameOverReveal && cause_ != DeathCause::Health;
    std::size_t frame = 0;
    if (phase == Stage::Movie) frame = step;
    if (holdLast) frame = resource.frames.size() - 1;
    const auto& page = resource.frames[frame];
    std::vector<std::uint8_t> composed;
    const bool overlay = phase == Stage::Body || phase > Stage::GameOverReveal;
    if (overlay) {
        composed = page;
        if (phase == Stage::Body)
            drawBody(composed, resources_.body, step);
        else
            drawGameOver(composed, resources_, phase == Stage::Text ? step + 1 : textLength_, textLength_);
    }
    const auto& indices = overlay ? composed : page;
    pixels_.resize(indices.size());
    vortex::IndexedMaterial{indices.data(), 320, 200, resource.palette.data()}.writeChannels(
        pixels_.data(), 320, deathTransfer(cause_, phase, step));
}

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
