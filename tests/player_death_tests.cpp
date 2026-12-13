#include "test_check.h"
#include "test_sdl.h"
#include "extremis/cinematics/player_death.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <utility>
#include <vector>

namespace {
using extremis_test::check;
using player::DeathPresentation;
using Stage = DeathPresentation::Stage;
player::DeathResources fixture()
{
    player::DeathResources r;
    for(auto* a:{&r.health,&r.oxygen,&r.gameOver}) {
        a->palette.fill(0x408020ff);
        a->frames.emplace_back(64000,1);
    }
    r.explosion.palette.fill(0x804020ff);
    for(unsigned i=0;i<60;++i) {
        r.explosion.palette[i+1]=((i+1)<<24)|0x000020ff;
        r.explosion.frames.emplace_back(64000,i+1);
    }
    r.oxygen.frames.emplace_back(64000,2); r.oxygen.palette[2]=0x204080ff;
    r.body.assign(6,{1,1,0,0,{2}}); r.health.palette[2]=0x80ff20ff;
    r.font.assign(76,{1,1,0,0,{2}});
    r.lines={"A","B","","","","","",""};
    return r;
}
// Audit the CPU-driven MORT0 loop without assigning an unsupported frame rate.
void healthSequence()
{
    auto r=fixture();
    r.health.palette.fill(255);
    r.health.palette[1]=0x000000ff;
    // Distinct frame colours; 200-row columns make the upper clip observable.
    for(unsigned i=0;i<6;++i) {
        r.health.palette[2+i]=((i+1)*0x20000000u)|0x0000ffff;
        r.body[i]={1,200,0,0,std::vector<std::uint8_t>(200,2+i)};
    }
    DeathPresentation fast(r),slow(r);
    const std::vector<std::uint32_t> scene(64000,0x408020ff);
    for(auto* d:{&fast,&slow}) {
        d->begin(player::DeathCause::Health,scene);
        for(int i=0;i<26;++i) d->advance(0);
        check(d->stage()==Stage::Body && d->takeSoundStart(),"Health entry/audio boundary");
    }
    constexpr int x[]{55,75,95,95,90,55};
    for(unsigned step=0;step<175;++step) {
        check(fast.stage()==Stage::Body && slow.stage()==Stage::Body,"Premature body exit");
        check(fast.pixels()==slow.pixels(),"Elapsed time skipped CPU-driven body iterations");
        if(step==0) check(fast.pixels()[26*320+55]==0xff0000ff,"MORT0 starts fully red");
        if(step>=25) {
            const auto& pixels=fast.pixels();
            const unsigned image=step%6;
            // Pixel colours are converted through the native six-bit palette.
            const unsigned red=(image+1)*32;
            const unsigned dac=(red*63+127)/255;
            const unsigned expectedRed=step==25 ? (dac*255+31)/63 : red;
            const auto expected=(expectedRed<<24)|0x0000ffff;
            check(pixels[26*320+x[image]]==expected,"Six-frame order/x position or red reveal wrong");
            check(pixels[25*320+x[image]]==255,"Body escaped top clip");
            check(pixels[174*320+x[image]]==255,"Body escaped transfer rectangle");
            const int lastRow=std::min(173,225-int(step));
            check(pixels[lastRow*320+x[image]]==expected,"Body failed one-pixel vertical advance");
            if(lastRow<173) check(pixels[(lastRow+1)*320+x[image]]==255,"Stale body pixels after background restore");
            if(step>25 && x[image]!=x[(step-1)%6])
                check(pixels[26*320+x[(step-1)%6]]==255,"Previous sprite was not erased");
        }
        // Reading a completed frame does not advance it; neither does invalid time.
        const auto pixels=fast.pixels();
        fast.advance(-1);
        check(fast.pixels()==pixels,"Invalid time advanced the cinematic");
        fast.advance(0); slow.advance(10);
    }
    check(fast.stage()==Stage::Fade && slow.stage()==Stage::Fade,"Exactly 175 body draws required");
    check(!fast.takeSoundStop(),"Death audio stopped before the health fade");
}
void bodyTransferBounds()
{
    auto resources = fixture();
    auto& pose = resources.body[2]; // Step 26, first untinted frame. Origin (95, 0) before the anchor.
    pose = {320, 200, 50, 5, std::vector<std::uint8_t>(64000, 2)};
    pose.indices[31 * 320 + 11] = 0;
    const auto background = resources.health.palette[1];
    const auto body = resources.health.palette[2];
    DeathPresentation presentation(std::move(resources));
    presentation.begin(player::DeathCause::Health, std::vector<std::uint32_t>(64000, 255));
    for (int i = 0; i < 26 + 26; ++i) presentation.advance(0);

    const auto& pixels = presentation.pixels();
    const auto at = [&](unsigned x, unsigned y) { return pixels.at(y * 320 + x); };
    check(at(55, 26) == body && at(264, 173) == body, "Body omitted a transfer corner");
    check(at(54, 26) == background && at(265, 173) == background, "Body escaped horizontal bounds");
    check(at(55, 25) == background && at(264, 174) == background, "Body escaped vertical bounds");
    check(at(56, 26) == background && at(57, 26) == body, "Body anchor or transparent index");
}

void resourcePreviews(const player::DeathResources& resources)
{
    for (bool oxygen : {false, true}) {
        const auto& movie = oxygen ? resources.oxygen : resources.health;
        const auto& indices = movie.frames.at(oxygen ? movie.frames.size() / 2 : 0);
        std::vector<std::uint32_t> pixels;
        pixels.reserve(indices.size());
        for (auto index : indices) pixels.push_back(movie.palette[index]);
        extremis_test::saveDosFrame(pixels, oxygen ? "/tmp/extremis-oxygen.bmp" : "/tmp/extremis-health.bmp");
    }
}

void run(const player::DeathResources& r, bool save)
{
    if (save) resourcePreviews(r);
    const std::vector<std::uint32_t> scene(64000, 0x408020ff);
    for(auto cause:{player::DeathCause::Health,player::DeathCause::Oxygen,player::DeathCause::SelfDestruction}) {
        DeathPresentation d(r);
        d.begin(cause,scene);
        d.begin(cause,scene);
        check(d.stage()==Stage::Tint && !d.takeSoundStart(),"Death must start once before sound");
        d.advance(std::numeric_limits<double>::quiet_NaN());
        for(int i=0;i<26;++i) d.advance(0);
        check(d.takeSoundStart() && !d.takeSoundStart(),"One-shot audio transition");
        if(cause==player::DeathCause::Health) {
            check(d.stage()==Stage::Body,"Missing health body sequence");
            for(int i=0;i<175;++i) d.advance(0);
            check(d.stage()==Stage::Fade,"Health scroll length");
        } else {
            check(d.stage()==Stage::MovieReveal,"Missing oxygen movie");
            for(int i=0;i<26;++i) d.advance(0);
            check(d.stage()==Stage::Movie,"Movie reveal length");
            const bool explosion=cause==player::DeathCause::SelfDestruction;
            const auto& movie=explosion?r.explosion:r.oxygen;
            const int threshold=explosion?11:25;
            d.advance(threshold*7457.0/1193182.0);
            check(d.pixels()[0]==movie.palette[movie.frames[0][0]],"Movie advanced before strict tick threshold");
            for(unsigned i=0;i<movie.frames.size();++i) {
                check(d.pixels()[0]==movie.palette[movie.frames[i][0]],"Movie skipped/reordered frames");
                d.advance((threshold+1)*7457.0/1193182.0);
            }
            check(d.stage()==Stage::Hold,"Movie frame count");
            d.advance(160*7457.0/1193182.0);
            check(d.stage()==Stage::Hold,"Hold must exceed 160 ticks");
            d.advance(2*7457.0/1193182.0);
            check(d.stage()==Stage::Fade,"Death movie hold failed");
            if(explosion) check(d.takeSoundStop() && !d.takeSoundStop(),"Explosion sound must stop BEFORE fade");
        }
        for(unsigned i=0;i<(cause==player::DeathCause::Health?21:51);++i) d.advance(0);
        check(d.stage()==Stage::GameOverReveal &&
              d.takeSoundStop()==(cause!=player::DeathCause::SelfDestruction) && !d.takeSoundStop(),"Audio stop/game-over transition");
        for(int i=0;i<26;++i) d.advance(0);
        for(int i=0;i<1000 && d.stage()==Stage::Text;++i) d.advance(10*7457.0/1193182.0,false,true);
        check(d.stage()==Stage::Wait,"Text failed to complete");
        if (save) {
            auto pixels = d.pixels();
            extremis_test::saveDosFrame(pixels, "/tmp/extremis-gameover.bmp");
        }
        d.advance(100,true,true);
        check(d.stage()==Stage::Wait,"Held key skipped release gate");
        d.advance(0,false,false);
        if(cause==player::DeathCause::Health) d.advance(0,true,true);
        else {
            d.advance(1600*7457.0/1193182.0);
            check(d.stage()==Stage::Wait,"Game-over timeout must exceed 1600 ticks");
            d.advance(2*7457.0/1193182.0);
        }
        check(d.stage()==Stage::GameOverFade,"Fresh key/timeout failed to dismiss");
        for(int i=0;i<101;++i) d.advance(0);
        check(d.stage()==Stage::Finished && d.pixels()[0]==255,"Final fade failed");
        for(int i=0;i<51;++i) d.advance(0);
        check(d.stage()==Stage::Finished && d.pixels()[0]==255,"Completion must stay terminal until session reset");
        d.reset(); check(!d.active(),"Reset failed");
        d.begin(cause,scene); check(d.stage()==Stage::Tint,"Restart failed");
    }
}

void explosionResources()
{
    auto r = fixture();
    DeathPresentation d(r);
    const std::vector<std::uint32_t> black(64000, 255);
    d.begin(player::DeathCause::SelfDestruction,black);
    check(d.pixels()[0]==255,"Explosion tint must begin at white amount zero");
    for(unsigned i=0;i<25;++i)d.advance(0);
    check(d.pixels()[0]==0xffffffff,"Explosion tint must reach full white");
    auto missing = r;
    missing.explosion = {};
    DeathPresentation invalid(std::move(missing));
    extremis_test::expectRejection([&] { invalid.begin(player::DeathCause::SelfDestruction, black); },
                                   "Missing explosion resources left partial death state");
    check(!invalid.active(), "Missing explosion resources left partial death state");
    invalid.begin(player::DeathCause::Health,black);
    check(invalid.active(),"Missing explosion disabled ordinary health death");
}
} // namespace

int main(int argc, char** argv)
{
    try {
        explosionResources();
        healthSequence();
        bodyTransferBounds();
        run(fixture(),false);
        if(argc>1) {
            auto r=player::loadDeathResources(argv[1]);
            DeathPresentation loading(r);loading.loadExplosion(argv[1]);
            r.explosion=anm_format::load(std::filesystem::path(argv[1])/"VAIS_EXP.ANM");
            check(r.explosion.frames.size()==60,"Original explosion frame count");
            std::cout<<"Original resources: "<<r.body.size()<<" body sprites, "<<r.oxygen.frames.size()<<" oxygen frames, "<<r.font.size()<<" glyphs\n";
            run(r,argc>2);
        }
        std::cout<<"Death sequences, audio events, timing boundaries, release gate and reset passed\n";
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
