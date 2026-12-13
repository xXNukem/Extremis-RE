#include <vortex/core/math/random.h>
#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>
#include <cstdint>
#include <filesystem>
#include "app/startup/startup_credits.h"
#include "platform/sdl/input/startup_skip.h"
#include "credits_audio.h"
#include "credits_timeline.h"
#include "credits_view.h"

#include <exception>

StartupCreditsResult showStartupCredits(SDL_Window* window, SDL_Renderer* renderer,
                                        const std::filesystem::path& resourceDirectory, float gain)
{
    using namespace startup_credits;

    vortex::presentation::RenderState state(renderer,vortex::presentation::BlendState::Preserve);
    if (!state.valid() || !vortex::presentation::logicalCanvas(renderer,640,400))
        return StartupCreditsResult::Error;

    auto result=StartupCreditsResult::Continue;
    if (!SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND))
        result=StartupCreditsResult::Error;

    CreditsFont originalFont;
    const CreditsFont* font=nullptr;
    if (result==StartupCreditsResult::Continue && !resourceDirectory.empty()) {
        try {
            if (originalFont.load(renderer,resourceDirectory/"CASQUE.SPR")) {
                font=&originalFont;
            } else {
                SDL_Log("Intro: invalid CASQUE.SPR font; using SDL fallback");
            }
        } catch (const std::exception& error) {
            SDL_Log("Intro: cannot read CASQUE.SPR font (%s); using SDL fallback",error.what());
        }
    }

    CreditsAudio audio;
    if (result==StartupCreditsResult::Continue) audio.start(gain);

    const auto windowId=SDL_GetWindowID(window);
    const auto start=SDL_GetTicksNS();
    const std::uint32_t launchSeed=vortex::math::hash32(std::uint32_t(start));
    double elapsed=0;
    vortex::input::WindowClock clock(windowId,(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0,start);
    if (!clock.active()) audio.setFocused(false);
    vortex::input::ModalTiming timing;
    timing.focus=vortex::input::FocusTiming::sampled;
    timing.delayMs=16;
    timing.drain=true;
    timing.drawLast=false;
    const auto status=clock.play(timing,
        [&] {return result!=StartupCreditsResult::Continue || elapsed>=duration;},
        [&](const SDL_Event& event) {
            if (event.type!=SDL_EVENT_KEY_DOWN || event.key.windowID!=windowId || event.key.repeat) return true;
            if (startupSkipRequested(event,windowId)) result=StartupCreditsResult::SkipAll;
            return false;
        },
        [&](double seconds) {elapsed+=seconds;},
        [&] {return drawCredit(renderer,font,elapsed,launchSeed);},
        [&](bool active) {audio.setFocused(active);});
    if (status==vortex::input::PumpStatus::quit) result=StartupCreditsResult::Quit;
    if (status==vortex::input::PumpStatus::failed) result=StartupCreditsResult::Error;

    if (result==StartupCreditsResult::SkipAll) vortex::input::resetKeyboard(vortex::input::Discard::keys);
    else vortex::input::resetKeyboard();
    if (!state.restore())
        result=StartupCreditsResult::Error;
    return result;
}
