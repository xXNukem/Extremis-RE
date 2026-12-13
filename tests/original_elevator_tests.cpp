#include "test_check.h"
#include "test_sdl.h"
#include "extremis/cinematics/original_elevator.h"
#include "extremis/cinematics/original_elevator_player.h"
#include "extremis/audio/game_audio.h"
#include "extremis/audio/audio_mixer.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <utility>
#include <vector>

namespace {
using original_elevator::Phase;
using original_elevator::Presentation;
using original_elevator::Resources;
using original_elevator::loadResources;
using original_elevator::rectangle;
using extremis_test::check;
Resources fixture() {
    Resources r;r.background.palette.fill(0xffffffff);
    r.background.frames.emplace_back(64000,1);
    r.sprite={97,105,0,0,std::vector<std::uint8_t>(97*105,2)};
    r.sprite.indices[0]=0;return r;
}
void movement(int delta,int count,int last,int middle,int sum) {
    Presentation p(fixture(),delta);std::vector<int> positions,in,out;
    unsigned hold=0,starts=0,stops=0,steps=0;bool motor=false;
    while(p.phase()!=Phase::Done && ++steps<1000) {
        const auto before=p.phase();p.step();
        if(before==Phase::Move) positions.push_back(p.q());
        if(before==Phase::FadeIn) in.push_back(p.brightness());
        if(before==Phase::FadeOut) out.push_back(p.brightness());
        if(before==Phase::Hold) ++hold;
        if(p.motor()!=motor) {if(p.motor()) ++starts;else ++stops;motor=p.motor();}
        if(before==Phase::Move || (before==Phase::Hold && hold<30)) check(p.motor(),"Motor stopped before hold ended");
    }
    check(p.phase() == Phase::Done, "Elevator did not finish within the step limit");
    const int total = std::accumulate(positions.begin(), positions.end(), 0);
    check(positions.size()==unsigned(count) && positions.back()==last &&
          positions[positions.size()/2]==middle && total==sum,"Motion differs from recovered golden trajectory");
    check(positions.front()==(delta<0?(delta==-1?260:460):0),"Initial movement q not repeated");
    check(hold==30 && starts==1 && stops==1,"Hold or sound boundary changed");
    check(in.size()==51 && out.size()==51,"Fade length differs");
    for(int i=0;i<51;++i) check(in[i]==2*i && out[i]==100-2*i,"Fade brightness sequence differs");
    check(std::all_of(p.pixels().begin(),p.pixels().end(),[](auto c){return c==255;}),"Final frame not black");
    p.step();check(p.phase()==Phase::Done && !p.motor(),"Completion not stable");
}
void composition() {
    auto a=rectangle(0),b=rectangle(260),c=rectangle(460);
    check(a.x==81 && a.y==146 && a.w==69 && a.h==74,"q0 rectangle");
    check(b.x==105 && b.y==-36 && b.w==105 && b.h==114,"q260 rectangle");
    check(c.x==124 && c.y==-176 && c.w==133 && c.h==145,"q460 rectangle");
    Presentation p(fixture(),1);
    check(p.indices()[146*320+81]==1 && p.indices()[146*320+82]==2,"Transparency/scaling origin");
    for (unsigned step = 0; step < 1000 && p.phase() != Phase::Hold; ++step) p.step();
    check(p.phase() == Phase::Hold, "Elevator never reached the hold phase");
    check(p.indices()[146*320+82]==1,"Old sprite trails were not erased");
    check(p.indices()[105]==2 && p.indices()[104]==1,"Top clipping/source offset");
    auto r = fixture();
    r.sprite.indices.pop_back();
    extremis_test::expectRejection([&] { Presentation bad(std::move(r),1); },
                                   "Malformed asset accepted");
}
void originals(const char* directory) {
    const auto resources = loadResources(directory);
    for (int delta : {1, 3, -1, -3}) {
        Presentation presentation(resources, delta);
        for (int i = 0; i < 1000 && presentation.phase() != Phase::Done; ++i) presentation.step();
        check(presentation.phase() == Phase::Done, "Real resources failed");
    }
    vortex::audio::Mixer mixer(audio::mixerConfig);
    mixer.setSamples(audio::mixerSamples(audio::loadBank(std::filesystem::path(directory)/"BANK.DSS")));
    check(mixer.play(11), "Motor play failed");
    std::vector<float> pcm(20000);
    mixer.render(pcm.data(), pcm.size());
    const auto stats = mixer.statistics(11);
    check(mixer.playing(11) && stats && stats->wraps > 0, "BANK11 must loop natively");
    mixer.clear();
    check(!mixer.playing(11), "Motor failed to stop");
}

void hostEvents(const char* directory)
{
    // Use the window for events and an independent software surface for drawing.
    using extremis_test::checkSdl;
    const extremis_test::SdlSession video(SDL_INIT_VIDEO);
    const extremis_test::Window window(
        SDL_CreateWindow("elevator test", 320, 200, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    checkSdl(bool(window));
    vortex::presentation::Display display;
    checkSdl(display.openSurface(320, 200, SDL_PIXELFORMAT_RGBA8888));
    auto* renderer = display.renderer();
    checkSdl(SDL_SetRenderScale(renderer, 2, 3));
    checkSdl(SDL_SetRenderDrawColor(renderer, 1, 2, 3, 4));
    GameAudio sound;
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.windowID = SDL_GetWindowID(window.get());
    escape.key.scancode = SDL_SCANCODE_ESCAPE;
    checkSdl(SDL_PushEvent(&escape));
    checkSdl(extremis_test::pushQuit());
    check(showOriginalElevator(window.get(), renderer, directory, 1, sound) == StartupCreditsResult::Quit,
          "Escape skipped or close failed");
    float x{}, y{};
    checkSdl(SDL_GetRenderScale(renderer, &x, &y));
    check(x == 2 && y == 3, "Renderer scale not restored");
    Uint8 red{}, green{}, blue{}, alpha{};
    checkSdl(SDL_GetRenderDrawColor(renderer, &red, &green, &blue, &alpha));
    check(red == 1 && green == 2 && blue == 3 && alpha == 4, "Renderer color not restored");
    check(showOriginalElevator(window.get(), renderer, "/missing-elevator-assets", 1, sound) ==
          StartupCreditsResult::Error, "Missing assets committed travel");
}
}
int main(int argc,char** argv) {
    try {
        movement(1, 58, 260, 120, 7134);
        movement(3, 75, 458, 190, 15655);
        movement(-1, 57, 2, 148, 7946);
        movement(-3, 75, 2, 270, 18845);
        composition();
        if (argc == 2) {
            originals(argv[1]);
            hostEvents(argv[1]);
        }
        std::cout<<"Elevator trajectories, fades, hold, audio boundaries and composition passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
