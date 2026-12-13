#include "test_check.h"
#include "test_sdl.h"
#include "credits_timeline.h"
#include "app/startup/startup_credits.h"
#include "extremis/cinematics/original_intro_player.h"
#include "platform/sdl/input/startup_skip.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <exception>
#include <filesystem>
#include <iostream>

namespace {
// The SDL substitutes below have C linkage and share one playback on the main thread.
SDL_WindowID windowId{};
SDL_Scancode key=SDL_SCANCODE_UNKNOWN;
unsigned polls=0,injectAt=0;
Uint64 ticks=0;
using extremis_test::check;
void prepare(SDL_Scancode value,unsigned at=1) {
    key = value;
    polls = 0;
    injectAt = at;
    SDL_FlushEvents(SDL_EVENT_FIRST,SDL_EVENT_LAST);
}
}
// Only the test target's player translation units use these host-clock/event
// substitutes. Controllers, rendering, resource ownership and audio are real.
extern "C" Uint64 SDLCALL startupTestTicks() { return ticks+=100000000; }
extern "C" void SDLCALL startupTestDelay(Uint32) { if(key==SDL_SCANCODE_UNKNOWN) SDL_DelayNS(1000000); }
extern "C" bool SDLCALL startupTestPoll(SDL_Event* event) {
    if(++polls==injectAt && key!=SDL_SCANCODE_UNKNOWN) {
        *event = {};
        event->type = SDL_EVENT_KEY_DOWN;
        event->key.windowID = windowId;
        event->key.scancode=key;
        // A queued repeat must not reach gameplay after the skip.
        SDL_Event repeat = *event;
        repeat.key.repeat = true;
        extremis_test::checkSdl(SDL_PushEvent(&repeat));
        return true;
    }
    if(polls==1 || polls==3) {
        *event = {};
        event->type = SDL_EVENT_WINDOW_FOCUS_GAINED;
        event->window.windowID = windowId;
        return true;
    }
    check(polls<100000,"Playback did not finish");
    return false;
}

namespace {
void titleCues()
{
    // Each effect carries its own data. The final blackout has no
    // displaced copy, even while the title is still visible at 27.6 s.
    const auto last=startup_credits::titleRupture(4.6);
    check(startup_credits::titleRupture(1.5).offset==0 &&
          startup_credits::titleRupture(2.5).offset==13 &&
          startup_credits::titleRupture(3.5).offset==-7 &&
          last.phase==3 && last.strength>0 && !last.offset &&
          startup_credits::titleRupture(5.2).strength == 0.f,"Title cue bindings");
}

void skipKey(SDL_Scancode scan)
{
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.windowID = windowId;
    e.key.scancode = scan;
    check(startupSkipRequested(e,windowId),"Skip key rejected");
    e.key.repeat=true;
    check(!startupSkipRequested(e,windowId),"Repeat accepted");
    e.key.repeat=false;
    check(!startupSkipRequested(e,windowId+1),"Foreign window accepted");
    e.type=SDL_EVENT_KEY_UP;
    check(!startupSkipRequested(e,windowId),"Key up accepted");
}

void creditsAndEntry(SDL_Window* window, SDL_Renderer* renderer)
{
    for (auto scan : {SDL_SCANCODE_SPACE, SDL_SCANCODE_E}) {
        skipKey(scan);
        for(unsigned at:{1u,20u,90u,180u,230u}) {
            prepare(scan,at);
            check(showStartupCredits(window,renderer)==StartupCreditsResult::SkipAll,"Custom credits skip lost");
            check(!SDL_HasEvent(SDL_EVENT_KEY_DOWN),"Skip repeat leaked");
            check(SDL_WasInit(SDL_INIT_AUDIO)==0,"Custom audio leaked");
        }
        prepare(scan);
        check(showOriginalIntro(window,renderer,{})==StartupCreditsResult::SkipAll,"PSEQ entry skip lost");
        check(!SDL_HasEvent(SDL_EVENT_KEY_DOWN),"PSEQ entry input leaked");
    }
    prepare(SDL_SCANCODE_ESCAPE);
    check(showStartupCredits(window,renderer)==StartupCreditsResult::Continue,"Custom Escape changed");
    prepare(SDL_SCANCODE_UNKNOWN);
    check(showStartupCredits(window,renderer)==StartupCreditsResult::Continue,"Normal custom playback failed");
    check(polls>200,"Normal custom playback ended early");
}

void originalPlayback(SDL_Window* window, SDL_Renderer* renderer, const std::filesystem::path& data)
{
    const auto intro=[](SDL_Window* w, SDL_Renderer* r, const std::filesystem::path& directory) {
        return showOriginalIntro(w,r,directory);
    };
    for(auto player:{showOriginalPresentation,+intro}) {
        for(auto scan:{SDL_SCANCODE_SPACE,SDL_SCANCODE_E}) {
            for(unsigned at:{2u,30u,150u,400u}) {
                prepare(scan,at);
                check(player(window,renderer,data)==StartupCreditsResult::SkipAll,"Original player skip lost");
                check(!SDL_HasEvent(SDL_EVENT_KEY_DOWN),"Original player input leaked");
                check(SDL_WasInit(SDL_INIT_AUDIO)==0,"Original audio leaked");
                int w, h;
                SDL_RendererLogicalPresentation mode;
                extremis_test::checkSdl(SDL_GetRenderLogicalPresentation(renderer, &w, &h, &mode));
                check(mode==SDL_LOGICAL_PRESENTATION_DISABLED,"Renderer state leaked");
            }
        }
        prepare(SDL_SCANCODE_UNKNOWN);
        check(player(window,renderer,data)==StartupCreditsResult::Continue,"Normal original playback failed");
    }
}

void playback(const char* directory)
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    const extremis_test::SdlSession video(SDL_INIT_VIDEO);
    vortex::presentation::Display display;
    extremis_test::checkSdl(display.open({"startup test", 320, 200}, extremis_test::defaultRenderer));
    windowId = SDL_GetWindowID(display.window());
    check(windowId != 0, "Startup test needs a window ID");
    creditsAndEntry(display.window(), display.renderer());
    if (directory) originalPlayback(display.window(), display.renderer(), directory);
}
} // namespace

int main(int argc, char** argv)
{
    try {
        titleCues();
        playback(argc > 1 ? argv[1] : nullptr);
        std::cout << "Startup skip/input/cleanup and normal playback passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
