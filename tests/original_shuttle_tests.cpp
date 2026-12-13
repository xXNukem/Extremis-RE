#include "test_check.h"
#include "test_sdl.h"
#include "extremis/cinematics/original_shuttle.h"
#include "extremis/resources/audio_data.h"
#include "extremis/cinematics/original_shuttle_player.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <array>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using extremis_test::check;
using original_shuttle::Presentation;
using original_shuttle::Resources;
using original_shuttle::Scene;
using original_shuttle::loadResources;
using original_shuttle::stage;

struct ExpectedStage {
    const char* visual;
    const char* sound;
    unsigned frames, interval, samples;
    bool loop;
};

constexpr std::array<ExpectedStage, 10> expected{{
    {"NAV_INTE.VGA", "ALARME4.DSS", 1, 20, 29164, true},
    {"NAV_HANG.VGA", "ALARME3.DSS", 1, 26, 36278, true},
    {"NAV_SEQ3.ANM", "DEPART.DSS", 61, 16, 18278, true},
    {"NAV_SEQ4.ANM", "BARGE2.DSS", 49, 19, 17954, false},
    {"VAIS_EXP.ANM", "EXPLO.DSS", 60, 11, 30509, false},
    {"NAV_INTE.VGA", "CABINE.DSS", 1, 20, 20792, true},
    {"NAV_SEQ7.ANM", "BARGE2.DSS", 60, 21, 17954, false},
    {"NAV_SEQ8.ANM", "BARGE1.DSS", 62, 20, 17986, false},
    {"ARR_BASE.ANM", "BARGE1.DSS", 62, 20, 17986, false},
    {"FSEQ2_1.VGA", "VENT.DSS", 1, 10, 25395, true},
}};

void stageResources()
{
    for (unsigned i = 0; i < expected.size(); ++i) {
        const auto& actual = stage(static_cast<Scene>(i));
        const auto& reference = expected[i];
        check(std::string_view(actual.visual) == reference.visual &&
              std::string_view(actual.sound) == reference.sound &&
              actual.frames == reference.frames && actual.interval == reference.interval,
              "resource/timing contract");
    }
    extremis_test::expectRejection<std::out_of_range>([] { stage(Scene::Done); },
                                                     "Terminal scene must have no resource record");
}

Resources synthetic() {
    Resources r;
    for (unsigned i = 0; i < expected.size(); ++i) {
        r.visuals[i].frames.assign(expected[i].frames,std::vector<std::uint8_t>(64000,0));
        r.visuals[i].palette.fill(0xffffffff);
    }
    constexpr unsigned counts[]{69,89,16,7};
    for(unsigned i=0;i<4;++i) {r.sprites[i].assign(counts[i],{1,1,0,0,{1}});r.text[i]=std::string(20,'A');}
    return r;
}
void journey(Resources r) {
    Presentation p(std::move(r), true);
    std::vector<Scene> scenes;
    std::vector<int> cues;
    const auto collectCues = [&] {
        const auto pending = p.takeCues();
        cues.insert(cues.end(), pending.begin(), pending.end());
    };
    for (unsigned i = 0; i < 20000 && p.scene() != Scene::Done; ++i) {
        if (scenes.empty() || scenes.back() != p.scene()) scenes.push_back(p.scene());
        collectCues();
        p.step(3, true, true);
    }
    collectCues();
    check(p.scene() == Scene::Done, "journey did not terminate");
    check(scenes.size() == expected.size(), "missing scene");
    check(cues.size() == 21 && cues.back() == -1, "VENT stop before fade");
    for (unsigned i = 0; i < expected.size(); ++i) {
        check(scenes[i] == static_cast<Scene>(i), "scene order");
        check(cues[2 * i] == -1 && cues[2 * i + 1] == static_cast<int>(i), "voice restart order");
    }
    check(!p.escapeEnabled(),"normal ANM completion must clear inherited flag");
    for(auto pixel:p.pixels()) check(pixel==255,"final fade must end black");
}

void escapeAndTiming()
{
    for(bool inherited:{false,true}) {
        Presentation p(synthetic(),inherited);
        for(unsigned i=0;i<2000 && p.scene()!=Scene::Nav3;++i) p.step(27,true,true,true);
        check(p.scene()==Scene::Nav3,"procedural scenes ignore Escape");
        p.step(0,true,true);p.step(0,true,true); // black cut then first frame
        p.step(16,true,true);check(p.frame()==0,"strict PIT threshold");
        p.step(0,true,true,true);
        if(inherited) {check(p.scene()==Scene::Nav4 && p.escapeEnabled(),"Escape skips only current ANM");}
        else {
            check(p.scene()==Scene::Nav3,"disabled Escape");p.step(1,true,true);check(p.frame()==1,"frame wait");
            for(unsigned i=1;i<60;++i) p.step(17,true,true);
            check(p.frame()==60 && p.scene()==Scene::Nav3,"last frame displayed");
            p.step(16,true,true);check(p.scene()==Scene::Nav3,"last frame wait");
            p.step(1,true,true);check(p.scene()==Scene::Nav4,"normal completion");
        }
    }
}

void reach(Presentation& p, Scene destination)
{
    for (unsigned step = 0; step < 20000 && p.scene() != destination; ++step)
        p.step(3, true, true);
    check(p.scene() == destination, "Shuttle scene unreachable");
}

void trajectory()
{
    auto r=synthetic();
    for(unsigned i=0;i<16;++i) r.sprites[2][i].indices[0]=i+2;
    for(unsigned i=0;i<7;++i) r.sprites[3][i].indices[0]=i+20;
    Presentation p(std::move(r));
    reach(p, Scene::Hangar);
    p.step(0,true,true); // black cut
    unsigned strip=0;
    for(unsigned step=0;step<36;++step) {
        p.step(0,true,true);
        check(p.indices()[145*320+91]==strip+2,"hangar lower strip cycle");
        if(step>=12 && step<24) check(p.indices()[21*320+16]==step%12+6,"hangar middle phase");
        if(step>=24) check(p.indices()[21*320+16]==17,"hangar background must persist");
        p.step(26,true,true);check(p.scene()==Scene::Hangar,"hangar strict threshold");
        p.step(1,true,true);if(++strip==4) strip=2;
    }
    check(p.scene()==Scene::Nav3,"three phases of twelve steps");
    reach(p, Scene::Base);
    p.step(0,true,true);p.step(0,true,true);
    int y=150,pose=1,direction=1;unsigned step=0;
    const int dy[]{-1,-3,-2,-1,0,0,-2,-2,-1,-1,-1,-1};
    while(y>100) {
        check(p.indices()[y*320+154]==pose+19,"base sprite trajectory");
        p.step(10,true,true);check(p.indices()[y*320+154]==pose+19,"base strict wait");
        p.step(1,true,true);y+=dy[step++%12];pose+=direction;
        if (pose == 7) direction = -1;
        if (pose == 1) direction = 1;
    }
    for(unsigned i=0;i<51;++i) p.step(0,true,false);
    check(p.scene()==Scene::Done,"51 final fade retraces");
}

void hostEvents(const std::filesystem::path& directory)
{
    using extremis_test::checkSdl;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    const extremis_test::SdlSession video(SDL_INIT_VIDEO);
    vortex::presentation::Display display;
    checkSdl(display.open({"test", 320, 200, 0}));
    checkSdl(SDL_SetRenderScale(display.renderer(), 2, 3));
    checkSdl(extremis_test::pushQuit());
    check(showOriginalShuttle(display.window(), display.renderer(), directory) == StartupCreditsResult::Quit,
          "host quit");
    float x{}, y{};
    checkSdl(SDL_GetRenderScale(display.renderer(), &x, &y));
    check(x == 2 && y == 3, "renderer restoration");
    check(showOriginalShuttle(display.window(), display.renderer(), "/missing/shuttle") ==
          StartupCreditsResult::Error, "missing resources");
}

void samples(const std::filesystem::path& directory)
{
    for (const auto& reference : expected) {
        const auto sample = audio::loadSample(directory / reference.sound);
        check(sample.rate == 5000 && sample.pcm.size() == reference.samples, "original sample identity");
        check(bool(sample.loopFlag) == reference.loop, "native sample loop");
    }
}
} // namespace

int main(int argc, char** argv)
{
    try {
        stageResources();
        journey(synthetic());
        escapeAndTiming();
        trajectory();
        if (argc > 1) {
            journey(loadResources(argv[1]));
            hostEvents(argv[1]);
            samples(argv[1]);
        }
        std::cout<<"Shuttle tests passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
